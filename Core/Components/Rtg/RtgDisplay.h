// -----------------------------------------------------------------------------
// This file is part of vAmiga
//
// Copyright (C) Dirk W. Hoffmann. www.dirkwhoffmann.de
// Licensed under the Mozilla Public License v2
//
// See https://mozilla.org/MPL/2.0 for license information
// -----------------------------------------------------------------------------

#pragma once

#include "RtgTypes.h"
#include "VideoMemory.h"
#include <atomic>
#include <mutex>

namespace vamiga {

/* Hands the picture of a graphics card over to the GUI
 *
 * The emulator thread calls publish() whenever the card has finished a frame.
 * The function copies all visible pages that have been written to since the
 * previous frame. The GUI thread calls fetch() to obtain the rows it doesn't
 * know yet. Hence, the costs are determined by the amount of data the Amiga
 * has drawn and not by the resolution.
 *
 * The emulator thread never waits. If the GUI is reading, publish() does nothing
 * and returns false. The card tries again a little later then.
 *
 * The GUI can provide the memory for the copy. If the GPU has access to it, the
 * pages copied by publish() are the only ones the CPU has to move.
 */
class RtgDisplay {

    std::mutex mutex;

    // Copy of the video memory, as seen by the GUI
    u8 *memory = nullptr;
    isize size = 0;

    // Where the copy is located. Without a storage, the buffer is utilized
    Buffer<u8> buffer;
    RtgStorage *storage = nullptr;

    // Number of the frame that has modified a page most recently
    std::vector<u64> stamps;

    // Number of the most recent frame
    u64 serial = 0;

    // Frame in which the video memory has been replaced
    u64 reset = 0;

    RtgMode mode;
    std::array<u32, 256> palette {};
    RtgCursor cursor;

    // Indicates whether the card drives the monitor
    std::atomic<bool> active = false;

public:

    // Called by the emulator thread
    void setActive(bool value) { active = value; }
    bool publish(VideoMemory &vram, const RtgMode &mode,
                 const std::array<u32, 256> &palette, const RtgCursor &cursor);

    // Called by the GUI
    bool isActive() const { return active; }
    bool fetch(RtgFrame &frame);
    bool setStorage(RtgStorage *storage);

private:

    // Calls a function for each visible memory area (two if the screen is split)
    template <class F> static void forAreas(const RtgMode &mode, isize limit, F &&func);
};

}
