// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QRect>
#include <QSize>
#include <optional>
#include <memory>
#include <rhi/qrhi.h>
#include "RtgUpload.h"
#include "VAmiga.h"

/* Draws the picture of the emulated graphics card. Runs on the render thread.
 *
 * The raw content of the video memory is uploaded and converted by the GPU. Only
 * the rows that the Amiga has drawn since the last call are transferred, so the
 * costs do not depend on the resolution. Likewise, only the modified areas are
 * converted. Moving the mouse pointer or changing the
 * palette does not transfer any pixels at all. With Vulkan, the GPU fetches the
 * rows by itself (see RtgUpload).
 */
class RtgPicture {

    QRhi *rhi = nullptr;
    vamiga::RtgFrame frame;

    // Where the emulator puts the pixels. Must be detached before it is deleted.
    std::shared_ptr<vamiga::VAmiga> emu;
    std::unique_ptr<RtgUpload> storage;
    vamiga::isize refused = 0;              // Size that couldn't be allocated

    std::unique_ptr<QRhiTexture> pixels, palette, cursor, picture;
    std::unique_ptr<QRhiSampler> nearest, linear;
    std::unique_ptr<QRhiBuffer> decodeUniforms, areaUniforms, vertexUniforms, scaleUniforms;
    std::unique_ptr<QRhiShaderResourceBindings> decodeBindings, scaleBindings;
    std::unique_ptr<QRhiComputePipeline> decodePipeline;
    std::unique_ptr<QRhiGraphicsPipeline> scalePipeline;

    bool staticsValid = false;              // The palette and the pointer are on the GPU
    std::array<vamiga::u32, 256> lastPalette {};
    std::array<vamiga::u8, 64 * 64> lastPointer {};

    // What the converted picture shows. Empty if it has to be converted completely
    std::optional<vamiga::RtgMode> lastMode;
    vamiga::RtgCursor lastCursor;
    QList<QRect> areas;

public:

    RtgPicture() = default;
    RtgPicture &operator=(RtgPicture &&) = default;
    ~RtgPicture() { detach(); }

    // Creates all resources that do not depend on the screen mode
    void build(QRhi *rhi, QRhiRenderTarget *target);

    /* Fetches the current picture and converts it. Returns false if it is the same
     * as before.
     */
    bool update(QRhiCommandBuffer *cb, const std::shared_ptr<vamiga::VAmiga> &emu);

    // Does the same with a picture from elsewhere
    void convert(QRhiCommandBuffer *cb, vamiga::RtgFrame picture);

    // The areas converted by the latest call
    const QList<QRect> &convertedAreas() const { return areas; }

    // Draws the picture into the render target
    void draw(QRhiCommandBuffer *cb, QRhiRenderTarget *target, bool dimmed);

    // Size of the picture. Empty if the card shows nothing
    QSize size() const;

    // Size of the picture if all pixels were squares
    QSize squareSize() const;

    // The converted picture
    QRhiTexture *texture() const { return size().isEmpty() ? nullptr : picture.get(); }

private:

    void attach();
    void detach();
    void release();
    void resize();
    void convert(QRhiCommandBuffer *cb);
    void upload(QRhiResourceUpdateBatch *batch);
    QList<QRect> modifiedAreas() const;
};
