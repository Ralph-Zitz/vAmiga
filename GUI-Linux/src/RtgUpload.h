// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <memory>
#include <rhi/qrhi.h>
#include "VAmiga.h"

/* Lets the GPU fetch the picture of the graphics card on its own (Vulkan only)
 *
 * Qt copies all pixels twice before the GPU gets to see them. To avoid this, the
 * emulator writes the video memory into a buffer that the GPU has access to. The
 * CPU doesn't touch the pixels again.
 *
 * The GPU reads the buffer a little later than the command is recorded. Meanwhile,
 * the emulator must not modify it. Hence, the GPU signals an event when it is done.
 */
class RtgUpload : public vamiga::RtgStorage {

public:

    // Returns a null pointer if the renderer or the driver isn't suitable
    static std::unique_ptr<RtgUpload> create(QRhi *rhi, vamiga::isize size);

    // Makes the GPU transfer the modified rows. Must be called outside of a render pass.
    virtual void record(QRhiCommandBuffer *cb, QRhiTexture *texture, int bytesPerTexel,
                        const vamiga::RtgFrame &frame) = 0;

    // Gives the memory back to the emulator if there is nothing to transfer
    virtual void release() = 0;
};
