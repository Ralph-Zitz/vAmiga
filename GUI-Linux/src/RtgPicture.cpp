// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "RtgPicture.h"
#include "EffectChain.h"
#include <QMatrix4x4>
#include <algorithm>

using namespace vamiga;
using Binding = QRhiShaderResourceBinding;

// Size of a work group in rtg.comp
static constexpr int localSize = 8;

// Areas that can be converted separately
static constexpr int maxAreas = 16;

struct DecodeUniforms {
    qint32 format, repeat;
    qint32 cursor[2];
    qint32 cursorSize, invert, padding[2];
    float color[3][4];
};
struct AreaUniforms {
    qint32 first[2], last[2];
};
struct VertexUniforms {
    float correction[16];
    float rect[4];
};
struct ScaleUniforms {
    float size[2], target[2];
    float dimming, padding[3];
};

// The raw pixels are passed on in the largest unit that divides a pixel
static std::pair<QRhiTexture::Format, int>
rawFormat(RtgFormat format)
{
    switch (format) {
        case RtgFormat::RGB15_LE: case RtgFormat::RGB16_LE:
        case RtgFormat::RGB15_BE: case RtgFormat::RGB16_BE: return { QRhiTexture::RG8, 2 };
        case RtgFormat::BGRA32: case RtgFormat::ARGB32:     return { QRhiTexture::RGBA8, 4 };
        default:                                            return { QRhiTexture::R8, 1 };
    }
}

void
RtgPicture::build(QRhi *r, QRhiRenderTarget *target)
{
    // Start over, because the old resources may belong to another device
    detach();
    *this = RtgPicture();
    rhi = r;

    const auto newTexture = [&](QRhiTexture::Format format, QSize size) {
        auto *result = rhi->newTexture(format, size);
        if (!result->create()) qFatal("Failed to allocate a texture");
        return result;
    };
    palette.reset(newTexture(QRhiTexture::RGBA8, { 256, 1 }));
    cursor.reset(newTexture(QRhiTexture::R8, { 64, 64 }));

    const auto sampler = [&](QRhiSampler::Filter filter) {
        auto *result = rhi->newSampler(filter, filter, QRhiSampler::None,
                                       QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge);
        result->create();
        return result;
    };
    nearest.reset(sampler(QRhiSampler::Nearest));
    linear.reset(sampler(QRhiSampler::Linear));

    const auto uniformBuffer = [&](quint32 size) {
        auto *result = rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, size);
        result->create();
        return result;
    };
    decodeUniforms.reset(uniformBuffer(sizeof(DecodeUniforms)));
    areaUniforms.reset(uniformBuffer(quint32(maxAreas * rhi->ubufAligned(sizeof(AreaUniforms)))));
    vertexUniforms.reset(uniformBuffer(sizeof(VertexUniforms)));
    scaleUniforms.reset(uniformBuffer(sizeof(ScaleUniforms)));

    resize();

    // The pipelines remain valid, because the layout of the bindings never changes
    decodePipeline.reset(rhi->newComputePipeline());
    decodePipeline->setShaderResourceBindings(decodeBindings.get());
    decodePipeline->setShaderStage({ QRhiShaderStage::Compute, EffectChain::shader("rtg.comp") });
    if (!decodePipeline->create()) qFatal("Failed to create a compute pipeline");

    scalePipeline.reset(rhi->newGraphicsPipeline());
    scalePipeline->setTopology(QRhiGraphicsPipeline::TriangleStrip);
    scalePipeline->setShaderStages({
        { QRhiShaderStage::Vertex, EffectChain::shader("screen.vert") },
        { QRhiShaderStage::Fragment, EffectChain::shader("rtg.frag") }
    });
    scalePipeline->setVertexInputLayout({});
    scalePipeline->setSampleCount(target->sampleCount());
    scalePipeline->setShaderResourceBindings(scaleBindings.get());
    scalePipeline->setRenderPassDescriptor(target->renderPassDescriptor());
    if (!scalePipeline->create()) qFatal("Failed to create the render pipeline");
}

QSize
RtgPicture::size() const
{
    const auto &mode = frame.mode;
    if (!rhi || mode.format == RtgFormat::NONE) return {};

    // Show nothing if the GPU cannot cope with the picture
    const int limit = rhi->resourceLimit(QRhi::TextureSizeMax);
    const bool tooLarge = frame.rowBytes / rawFormat(mode.format).second > limit
        || mode.width > limit || mode.height > limit;
    return tooLarge ? QSize() : QSize(mode.width, mode.height);
}

QSize
RtgPicture::squareSize() const
{
    const QSize s = size();
    return { s.width() * frame.mode.repeat, s.height() };
}

// Adapts the textures to the screen mode
void
RtgPicture::resize()
{
    const QSize current = size();
    const auto [format, bytes] = rawFormat(frame.mode.format);
    const QSize rawSize = current.isEmpty() ? QSize(1, 1) : QSize(int(frame.rowBytes) / bytes, frame.mode.rows());
    const QSize newSize = current.isEmpty() ? QSize(1, 1) : current;

    const bool sameRaw = pixels && pixels->pixelSize() == rawSize && pixels->format() == format;
    if (sameRaw && picture->pixelSize() == newSize) return;

    lastMode.reset();
    pixels.reset(rhi->newTexture(format, rawSize));
    picture.reset(rhi->newTexture(QRhiTexture::RGBA8, newSize, 1,
                                  QRhiTexture::UsedWithLoadStore | QRhiTexture::UsedAsTransferSource));
    if (!pixels->create() || !picture->create()) qFatal("Failed to allocate a texture");

    decodeBindings.reset(rhi->newShaderResourceBindings());
    decodeBindings->setBindings({
        Binding::sampledTexture(0, Binding::ComputeStage, pixels.get(), nearest.get()),
        Binding::sampledTexture(1, Binding::ComputeStage, palette.get(), nearest.get()),
        Binding::sampledTexture(2, Binding::ComputeStage, cursor.get(), nearest.get()),
        Binding::imageStore(3, Binding::ComputeStage, picture.get(), 0),
        Binding::uniformBuffer(4, Binding::ComputeStage, decodeUniforms.get()),
        Binding::uniformBufferWithDynamicOffset(5, Binding::ComputeStage, areaUniforms.get(), sizeof(AreaUniforms))
    });
    decodeBindings->create();

    scaleBindings.reset(rhi->newShaderResourceBindings());
    scaleBindings->setBindings({
        Binding::uniformBuffer(0, Binding::VertexStage, vertexUniforms.get()),
        Binding::sampledTexture(1, Binding::FragmentStage, picture.get(), linear.get()),
        Binding::uniformBuffer(2, Binding::FragmentStage, scaleUniforms.get())
    });
    scaleBindings->create();
}

// Determines what has changed. Must be called before the palette is uploaded
QList<QRect>
RtgPicture::modifiedAreas() const
{
    const QRect all({ 0, 0 }, size());
    const auto &mode = frame.mode;
    const bool indexed = mode.format == RtgFormat::PLANAR4 || mode.format == RtgFormat::CLUT8;
    if (frame.fresh || !staticsValid || lastMode != mode || (indexed && lastPalette != frame.palette)) return { all };

    // Combine rows that are close to each other, until there is room for the mouse pointer
    QList<QRect> result;
    for (int gap = 16; ; gap *= 2) {

        result.clear();
        for (const auto &[first, count, addr] : frame.changes) {
            const QRect rows = QRect(0, first * mode.repeat, all.width(), count * mode.repeat) & all;
            if (rows.isEmpty()) continue;
            if (!result.isEmpty() && rows.top() >= result.last().top() && rows.top() <= result.last().bottom() + gap) {
                result.last() |= rows;
            } else {
                result.append(rows);
            }
        }
        if (result.size() <= maxAreas - 2) break;
    }

    // The pointer disappears from the old position and shows up at the new one
    if (lastCursor != frame.cursor) {
        for (const auto *pointer : { &lastCursor, &frame.cursor }) {
            const QRect rect = QRect(pointer->x, pointer->y, pointer->size, pointer->size) & all;
            if (pointer->visible && !rect.isEmpty()) result.append(rect);
        }
    }
    return result;
}

void
RtgPicture::upload(QRhiResourceUpdateBatch *batch)
{
    // The pixels are not copied into the batch, because 'frame' outlives it
    const auto raw = [](const void *data, qsizetype size) {
        return QByteArray::fromRawData(static_cast<const char *>(data), size);
    };

    QList<QRhiTextureUploadEntry> entries;
    entries.reserve(qsizetype(frame.changes.size()));
    if (!frame.direct) for (const auto &[first, count, addr] : frame.changes) {
        QRhiTextureSubresourceUploadDescription rows(
            raw(frame.data.data() + first * frame.rowBytes, count * frame.rowBytes));
        rows.setDataStride(quint32(frame.rowBytes));
        rows.setSourceSize({ pixels->pixelSize().width(), count });
        rows.setDestinationTopLeft({ 0, first });
        entries.append(QRhiTextureUploadEntry(0, 0, rows));
    }
    if (!entries.isEmpty()) {
        QRhiTextureUploadDescription description;
        description.setEntries(entries.cbegin(), entries.cend());
        batch->uploadTexture(pixels.get(), description);
    }

    const auto &pointer = frame.cursor;
    if (!staticsValid || lastPalette != frame.palette) {
        lastPalette = frame.palette;
        batch->uploadTexture(palette.get(), QRhiTextureUploadEntry(0, 0,
            QRhiTextureSubresourceUploadDescription(raw(lastPalette.data(), sizeof(lastPalette)))));
    }
    if (!staticsValid || (pointer.visible && lastPointer != pointer.pixels)) {
        lastPointer = pointer.pixels;
        QRhiTextureSubresourceUploadDescription image(raw(lastPointer.data(), sizeof(lastPointer)));
        image.setDataStride(64);
        batch->uploadTexture(cursor.get(), QRhiTextureUploadEntry(0, 0, image));
    }
    staticsValid = true;

    DecodeUniforms uniforms = {};
    uniforms.format = qint32(frame.mode.format);
    uniforms.repeat = frame.mode.repeat;
    uniforms.cursor[0] = pointer.x;
    uniforms.cursor[1] = pointer.y;
    uniforms.cursorSize = pointer.visible ? pointer.size : 0;
    uniforms.invert = pointer.invert;
    for (size_t i = 0; i < 3; i++) {
        for (int c = 0; c < 3; c++) uniforms.color[i][c] = float(pointer.color[i] >> (8 * c) & 0xFF) / 255.0f;
    }
    batch->updateDynamicBuffer(decodeUniforms.get(), 0, sizeof(uniforms), &uniforms);
}

// Makes the emulator write the pixels into memory the GPU has access to
void
RtgPicture::attach()
{
    const auto size = frame.vramSize;
    if (frame.direct || size == 0 || size == refused) return;

    detach();
    storage = RtgUpload::create(rhi, size);
    if (!storage) refused = size;
    else if (!emu->rtgCard.setStorage(storage.get())) storage.reset();

    // The memory belongs to the device and has to be gone before Qt deletes it
    if (storage) rhi->addCleanupCallback(this, [this](QRhi *) { release(); });
}

void
RtgPicture::detach()
{
    if (!storage) return;
    rhi->removeCleanupCallback(this);
    release();
}

void
RtgPicture::release()
{
    if (storage) emu->rtgCard.setStorage(nullptr);
    storage.reset();
}

bool
RtgPicture::update(QRhiCommandBuffer *cb, const std::shared_ptr<VAmiga> &core)
{
    if (emu != core) { detach(); emu = core; }

    if (!emu->rtgCard.getFrame(frame)) return false;
    convert(cb);
    attach();
    return true;
}

void
RtgPicture::convert(QRhiCommandBuffer *cb, RtgFrame picture)
{
    frame = std::move(picture);
    convert(cb);
}

void
RtgPicture::convert(QRhiCommandBuffer *cb)
{
    resize();
    const QSize area = size();
    const bool direct = frame.direct && !frame.changes.empty();
    if (area.isEmpty()) {
        lastMode.reset();
        areas.clear();
        if (direct) storage->release();
        return;
    }
    if (direct) storage->record(cb, pixels.get(), rawFormat(frame.mode.format).second, frame);

    areas = modifiedAreas();
    lastMode = frame.mode;
    lastCursor = frame.cursor;

    auto *batch = rhi->nextResourceUpdateBatch();
    upload(batch);

    const auto stride = quint32(rhi->ubufAligned(sizeof(AreaUniforms)));
    for (int i = 0; i < areas.size(); i++) {
        const QRect &rect = areas[i];
        const AreaUniforms uniforms = {
            { rect.x(), rect.y() }, { rect.x() + rect.width(), rect.y() + rect.height() }
        };
        batch->updateDynamicBuffer(areaUniforms.get(), quint32(i) * stride, sizeof(uniforms), &uniforms);
    }
    if (areas.isEmpty()) { cb->resourceUpdate(batch); return; }

    cb->beginComputePass(batch);
    cb->setComputePipeline(decodePipeline.get());
    for (int i = 0; i < areas.size(); i++) {
        const QRhiCommandBuffer::DynamicOffset offset(5, quint32(i) * stride);
        cb->setShaderResources(decodeBindings.get(), 1, &offset);
        cb->dispatch((areas[i].width() + localSize - 1) / localSize, (areas[i].height() + localSize - 1) / localSize, 1);
    }
    cb->endComputePass();
}

void
RtgPicture::draw(QRhiCommandBuffer *cb, QRhiRenderTarget *target, bool dimmed)
{
    const QSize output = target->pixelSize(), input = size();

    auto *batch = rhi->nextResourceUpdateBatch();
    VertexUniforms vertex = {};
    const QMatrix4x4 correction = rhi->clipSpaceCorrMatrix();
    std::copy_n(correction.constData(), 16, vertex.correction);
    vertex.rect[2] = vertex.rect[3] = 1.0f;
    batch->updateDynamicBuffer(vertexUniforms.get(), 0, sizeof(vertex), &vertex);

    const ScaleUniforms scale = {
        { float(input.width()), float(input.height()) }, { float(output.width()), float(output.height()) },
        dimmed ? 0.5f : 1.0f, {}
    };
    batch->updateDynamicBuffer(scaleUniforms.get(), 0, sizeof(scale), &scale);

    cb->beginPass(target, Qt::black, { 1.0f, 0 }, batch);
    if (!input.isEmpty()) {
        cb->setGraphicsPipeline(scalePipeline.get());
        cb->setViewport({ 0, 0, float(output.width()), float(output.height()) });
        cb->setShaderResources(scaleBindings.get());
        cb->draw(4);
    }
    cb->endPass();
}
