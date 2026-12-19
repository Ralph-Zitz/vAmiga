// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "EffectChain.h"
#include <QFile>
#include <QImage>
#include <algorithm>
#include <cmath>
#include <cstring>
#include "VAmiga.h"

using namespace vamiga;

// Size of the workgroups in all compute shaders
static constexpr int localSize = 8;

Effects
Effects::read(const VAmiga &emu)
{
    const auto flag = [&](Opt opt) { return emu.get(opt) != 0; };
    const auto map = [&](Opt opt, float min, float max) {
        return min + (max - min) * std::clamp(float(emu.get(opt)) / 1000.0f, 0.0f, 1.0f);
    };

    Effects e;
    e.enhancer = int(emu.get(Opt::MON_ENHANCER));
    e.upscaler = int(emu.get(Opt::MON_UPSCALER));
    e.blur = flag(Opt::MON_BLUR);
    e.blurRadius = map(Opt::MON_BLUR_RADIUS, 0, 5);
    e.bloom = flag(Opt::MON_BLOOM);
    e.bloomRadius = map(Opt::MON_BLOOM_RADIUS, 0, 5);
    e.bloomBrightness = map(Opt::MON_BLOOM_BRIGHTNESS, 0, 2);
    e.bloomWeight = map(Opt::MON_BLOOM_WEIGHT, 0, 3);
    e.flickerFixer = flag(Opt::MON_FLICKER_FIXER);
    e.flickerJitter = map(Opt::MON_FLICKER_JITTER, 0, 1);
    e.dotMask = int(emu.get(Opt::MON_DOTMASK));
    e.dotMaskBrightness = map(Opt::MON_DOTMASK_BRIGHTNESS, 0, 1);
    e.scanlines = int(emu.get(Opt::MON_SCANLINES));
    e.scanlineBrightness = map(Opt::MON_SCANLINE_BRIGHTNESS, 0, 1);
    e.scanlineWeight = map(Opt::MON_SCANLINE_WEIGHT, 0, 1);
    if (flag(Opt::MON_DISALIGNMENT)) {
        e.disalignmentH = map(Opt::MON_DISALIGNMENT_H, -0.004f, 0.004f);
        e.disalignmentV = map(Opt::MON_DISALIGNMENT_V, -0.004f, 0.004f);
    }

    // The weights mirror PixelEngine::mergeXray in the emulator core
    e.xray = emu.get(Opt::XRAY_COMPOSITOR) == i64(XRayCompositor::GPU)
        && flag(Opt::XRAY_OVERLAY) && emu.get(Opt::XRAY_MODE) != i64(XRayMode::NONE);
    if (e.xray) {
        const float opacity = float(emu.get(Opt::XRAY_OVERLAY_OPACITY)) / 255.0f;
        const auto style = DmaDisplayMode(emu.get(Opt::XRAY_OVERLAY_STYLE));
        e.xrayFgWeight = style == DmaDisplayMode::BG_LAYER ? 0 : 1.0f - opacity;
        e.xrayBgWeight = style == DmaDisplayMode::FG_LAYER ? 0
            : style == DmaDisplayMode::BG_LAYER ? 1.0f - opacity : opacity;
    }
    return e;
}

QShader
EffectChain::shader(const QString &name)
{
    QFile file(":/shaders/" + name + ".qsb");
    if (!file.open(QIODevice::ReadOnly)) qFatal("Missing shader: %s", qPrintable(name));
    return QShader::fromSerialized(file.readAll());
}

QRhiTexture *
EffectChain::newTexture()
{
    textures.emplace_back(rhi->newTexture(QRhiTexture::RGBA8, size, 1,
                                          QRhiTexture::UsedWithLoadStore | QRhiTexture::UsedAsTransferSource));
    if (!textures.back()->create()) qFatal("Failed to allocate a texture");
    return textures.back().get();
}

EffectChain::Pass &
EffectChain::add(const QString &name, QRhiTexture *source, QRhiTexture *target, int blockSize, const QByteArray &data)
{
    using Binding = QRhiShaderResourceBinding;

    Pass pass;
    pass.data = data;
    pass.uniforms.reset(rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, quint32(data.size())));
    pass.uniforms->create();
    pass.bindings.reset(rhi->newShaderResourceBindings());
    pass.bindings->setBindings({
        Binding::sampledTexture(0, Binding::ComputeStage, source, linear.get()),
        Binding::imageStore(1, Binding::ComputeStage, target, 0),
        Binding::uniformBuffer(2, Binding::ComputeStage, pass.uniforms.get())
    });
    pass.bindings->create();
    pass.pipeline.reset(rhi->newComputePipeline());
    pass.pipeline->setShaderResourceBindings(pass.bindings.get());
    pass.pipeline->setShaderStage({ QRhiShaderStage::Compute, shader(name) });
    if (!pass.pipeline->create()) qFatal("Failed to create a compute pipeline");

    const int area = blockSize * localSize;
    pass.groups = QSize((size.width() + area - 1) / area, (size.height() + area - 1) / area);
    passes.push_back(std::move(pass));
    return passes.back();
}

void
EffectChain::build(QRhi *r, const Fields &fields, const Effects &e)
{
    using Binding = QRhiShaderResourceBinding;

    rhi = r;
    effects = e;
    passes.clear();
    textures.clear();
    size = QSize(fields.frames[0]->pixelSize().width(), 4 * fields.frames[0]->pixelSize().height());
    if (!linear) {
        linear.reset(rhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::None,
                                     QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
        linear->create();
    }

    // Merging the two fields takes more textures than the other steps
    mergedPicture = newTexture();
    {
        Pass pass;
        pass.data = QByteArray(sizeof(Merge), 0);
        pass.uniforms.reset(rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(Merge)));
        pass.uniforms->create();
        pass.bindings.reset(rhi->newShaderResourceBindings());
        pass.bindings->setBindings({
            Binding::sampledTexture(0, Binding::ComputeStage, fields.frames[0], linear.get()),
            Binding::sampledTexture(1, Binding::ComputeStage, fields.frames[1], linear.get()),
            Binding::imageStore(2, Binding::ComputeStage, mergedPicture, 0),
            Binding::uniformBuffer(3, Binding::ComputeStage, pass.uniforms.get()),
            Binding::sampledTexture(4, Binding::ComputeStage, fields.xray[0], linear.get()),
            Binding::sampledTexture(5, Binding::ComputeStage, fields.xray[1], linear.get())
        });
        pass.bindings->create();
        pass.pipeline.reset(rhi->newComputePipeline());
        pass.pipeline->setShaderResourceBindings(pass.bindings.get());
        pass.pipeline->setShaderStage({ QRhiShaderStage::Compute, shader("merge.comp") });
        if (!pass.pipeline->create()) qFatal("Failed to create a compute pipeline");
        pass.groups = QSize((size.width() + localSize - 1) / localSize, (size.height() + localSize - 1) / localSize);
        passes.push_back(std::move(pass));
    }
    finalPicture = mergedPicture;

    if (effects.enhancer) finalPicture = scale(finalPicture, effects.enhancer, true);

    /* The macOS app blurs the three color channels in separate textures and adds
     * them up in the end. Blurring all of them at once gives the same result.
     */
    bloomPicture = effects.bloom ? blur(mergedPicture, effects.bloomRadius) : nullptr;

    if (effects.upscaler) finalPicture = scale(finalPicture, effects.upscaler, false);
    if (effects.blur) finalPicture = blur(finalPicture, effects.blurRadius);
    upscaledPicture = finalPicture;

    if (effects.scanlines == 1) {
        const float data[4] = { effects.scanlineBrightness };
        auto *target = newTexture();
        add("scanlines.comp", finalPicture, target, 1, QByteArray(reinterpret_cast<const char *>(data), sizeof(data)));
        finalPicture = target;
    }
}

QRhiTexture *
EffectChain::scale(QRhiTexture *source, int kind, bool loresOnly)
{
    // Lores pixels are four texels wide
    const qint32 block = loresOnly ? 4 : 2;
    const qint32 data[4] = { block, loresOnly };
    auto *target = newTexture();
    add(kind == 1 ? "epx.comp" : "xbr.comp", source, target, block,
        QByteArray(reinterpret_cast<const char *>(data), sizeof(data)));
    return target;
}

QRhiTexture *
EffectChain::blur(QRhiTexture *source, float radius)
{
    // Nothing is going to change if the neighbors contribute less than a color step
    if (radius < 0.28f) return source;

    struct { float direction[2]; qint32 count; float center; float taps[8][4]; } data = {};

    // Compute the weights of all texels up to three standard deviations away
    const int range = std::clamp(int(std::ceil(3 * radius)), 1, 16);
    float weights[18] = {};
    float sum = 0;
    for (int i = 0; i <= range; i++) {
        weights[i] = std::exp(-0.5f * float(i * i) / (radius * radius));
        sum += i ? 2 * weights[i] : weights[i];
    }
    data.center = weights[0] / sum;

    // Combine them in pairs. The filter hardware computes the weighted average
    for (int i = 1; i <= range; i += 2) {
        const float weight = weights[i] + weights[i + 1];
        data.taps[data.count][0] = (float(i) * weights[i] + float(i + 1) * weights[i + 1]) / weight;
        data.taps[data.count][1] = weight / sum;
        data.count++;
    }

    for (int i = 0; i < 2; i++) {
        data.direction[0] = i ? 0 : 1.0f / float(size.width());
        data.direction[1] = i ? 1.0f / float(size.height()) : 0;
        auto *target = newTexture();
        add("blur.comp", source, target, 1, QByteArray(reinterpret_cast<const char *>(&data), sizeof(data)));
        source = target;
    }
    return source;
}

void
EffectChain::run(QRhiCommandBuffer *cb, const Merge &merge)
{
    const QByteArray data(reinterpret_cast<const char *>(&merge), sizeof(merge));
    if (passes[0].data != data) {
        passes[0].data = data;
        passes[0].dirty = true;
    }
    for (auto &pass : passes) {

        QRhiResourceUpdateBatch *updates = nullptr;
        if (pass.dirty) {
            updates = rhi->nextResourceUpdateBatch();
            updates->updateDynamicBuffer(pass.uniforms.get(), 0, quint32(pass.data.size()), pass.data.constData());
            pass.dirty = false;
        }
        cb->beginComputePass(updates);
        cb->setComputePipeline(pass.pipeline.get());
        cb->setShaderResources();
        cb->dispatch(pass.groups.width(), pass.groups.height(), 1);
        cb->endComputePass();
    }
}

QImage
EffectChain::dotMask(int nr, float brightness)
{
    const int max = int(85 + brightness * 170);
    const int base = int((1 - brightness) * 85);
    const int none = int(30 + (1 - brightness) * 55);

    static const struct { int width; const char *data; } masks[] = {
        { 1, "W" },
        { 3, "MGN" },
        { 4, "RGBN" },
        { 3, "MGNMGNNNNNMGNMGNNNGNMGNMNNN" },
        { 4, "RGBNRGBNRGBNNNNNBNRGBNRGBNRGNNNN" }
    };
    const auto &mask = masks[std::clamp(nr, 0, 4)];
    const int height = int(strlen(mask.data)) / mask.width;

    QImage result(mask.width, height, QImage::Format_RGBA8888);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < mask.width; x++) {

            const char c = mask.data[y * mask.width + x];
            result.setPixelColor(x, y, c == 'N' ? QColor(none, none, none) :
                QColor(c == 'R' || c == 'M' || c == 'W' ? max : base,
                       c == 'G' || c == 'W' ? max : base,
                       c == 'B' || c == 'M' || c == 'W' ? max : base));
        }
    }
    return result;
}
