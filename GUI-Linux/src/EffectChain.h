// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QImage>
#include <QSize>
#include <memory>
#include <rhi/qrhi.h>
#include <vector>

namespace vamiga { class VAmiga; }

// The monitor options in the units used by the shaders
struct Effects {

    int enhancer = 0, upscaler = 0;         // 0 = none, 1 = EPX, 2 = xBR
    bool blur = false;
    float blurRadius = 0;                   // Standard deviation in texels
    bool bloom = false;
    float bloomRadius = 0, bloomBrightness = 0, bloomWeight = 0;
    bool flickerFixer = false;
    float flickerJitter = 0;
    int dotMask = 0;
    float dotMaskBrightness = 0;
    int scanlines = 0;                      // 0 = none, 1 = embedded, 2 = superimposed
    float scanlineBrightness = 0, scanlineWeight = 0;
    float disalignmentH = 0, disalignmentV = 0;

    // X-ray overlay (if the GPU is in charge of it)
    bool xray = false;
    float xrayFgWeight = 0, xrayBgWeight = 0;

    static Effects read(const vamiga::VAmiga &emu);
    bool operator==(const Effects &) const = default;
};

/* Runs the compute shaders that turn the frames of the Amiga into the picture to
 * be drawn. This is the counterpart of Canvas.makeCommandBuffer in the macOS app:
 *
 *     merge -> enhancer -> upscaler -> blur -> scanlines
 *          \-> bloom
 *
 * Textures and pipelines are only created for those effects that are switched on.
 * All others cost nothing.
 */
class EffectChain {

public:

    struct Fields { QRhiTexture *frames[2], *xray[2]; };
    struct Merge {
        qint32 weave = 0;                   // 1 = interlace, 0 = use one field only
        qint32 current = 0;                 // The field to use: 0 = long, 1 = short
        float longScale = 1.0f, shortScale = 1.0f;
        qint32 xray = 0;
        float xrayFgWeight = 0, xrayBgWeight = 0;
        float padding = 0;
    };

private:

    struct Pass {
        std::unique_ptr<QRhiBuffer> uniforms;
        std::unique_ptr<QRhiShaderResourceBindings> bindings;
        std::unique_ptr<QRhiComputePipeline> pipeline;
        QSize groups;
        QByteArray data;                    // Contents of the uniform buffer
        bool dirty = true;
    };

    QRhi *rhi = nullptr;
    QSize size;
    Effects effects;
    std::vector<std::unique_ptr<QRhiTexture>> textures;
    std::vector<Pass> passes;
    std::unique_ptr<QRhiSampler> linear;
    QRhiTexture *mergedPicture = nullptr, *bloomPicture = nullptr, *upscaledPicture = nullptr, *finalPicture = nullptr;

public:

    // Creates all resources
    void build(QRhi *rhi, const Fields &fields, const Effects &effects);

    // Computes the picture
    void run(QRhiCommandBuffer *cb, const Merge &merge);

    QRhiTexture *merged() const { return mergedPicture; }
    QRhiTexture *bloom() const { return bloomPicture; }
    QRhiTexture *upscaled() const { return upscaledPicture; }
    QRhiTexture *output() const { return finalPicture; }
    qsizetype passCount() const { return qsizetype(passes.size()); }

    static QShader shader(const QString &name);

    // Creates the pattern of a dot mask
    static QImage dotMask(int nr, float brightness);

private:

    QRhiTexture *newTexture();
    Pass &add(const QString &shader, QRhiTexture *source, QRhiTexture *target, int blockSize, const QByteArray &data);
    QRhiTexture *scale(QRhiTexture *source, int kind, bool loresOnly);
    QRhiTexture *blur(QRhiTexture *source, float radius);
};
