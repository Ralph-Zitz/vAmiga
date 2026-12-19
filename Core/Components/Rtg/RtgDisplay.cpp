// -----------------------------------------------------------------------------
// This file is part of vAmiga
//
// Copyright (C) Dirk W. Hoffmann. www.dirkwhoffmann.de
// Licensed under the Mozilla Public License v2
//
// See https://mozilla.org/MPL/2.0 for license information
// -----------------------------------------------------------------------------

#include "vaconfig.h"
#include "RtgDisplay.h"

namespace vamiga {

template <class F> void
RtgDisplay::forAreas(const RtgMode &mode, isize limit, F &&func)
{
    auto rowBytes = rtgBytes(mode.format, mode.width);

    auto area = [&](isize start, isize rows) {

        if (rows > 0 && start < limit) {
            func(start, std::min(limit, start + (rows - 1) * mode.pitch + rowBytes));
        }
    };

    auto split = std::min(mode.split, mode.height);
    area(mode.start, (split + mode.repeat - 1) / mode.repeat);
    area(0, (mode.height - split + mode.repeat - 1) / mode.repeat);
}

bool
RtgDisplay::publish(VideoMemory &vram, const RtgMode &newMode,
                    const std::array<u32, 256> &newPalette, const RtgCursor &newCursor)
{
    constexpr auto shift = VideoMemory::PAGE_SHIFT;

    std::unique_lock lock(mutex, std::try_to_lock);
    if (!lock || (storage && storage->busy())) return false;

    auto next = serial + 1;
    bool changed = false;

    if (size != vram.size()) {

        // Return to the buffer until the GUI has provided a storage of the new size
        storage = nullptr;
        buffer.init(vram.size(), u8(0));
        memory = buffer.ptr;
        size = buffer.size;
        stamps.assign(usize(vram.pages()), next);
        vram.touchAll();
        reset = next;
        changed = true;
    }

    // Transfer all visible pages that have been modified
    forAreas(newMode, vram.size(), [&](isize from, isize to) {

        for (isize i = from >> shift; i <= (to - 1) >> shift; i++) {

            if (!vram.fetch(i)) continue;

            std::memcpy(memory + (i << shift), vram.ptr() + (i << shift), 1 << shift);
            stamps[i] = next;
            changed = true;
        }
    });

    if (mode != newMode) { mode = newMode; changed = true; }
    if (palette != newPalette) { palette = newPalette; changed = true; }
    if (cursor != newCursor) { cursor = newCursor; changed = true; }

    if (changed) serial = next;
    return true;
}

bool
RtgDisplay::setStorage(RtgStorage *newStorage)
{
    std::lock_guard lock(mutex);

    if (newStorage == storage) return true;

    if (newStorage) {

        if (!size || newStorage->size != size) return false;
        std::memcpy(newStorage->ptr, memory, size);
        buffer.dealloc();
        memory = newStorage->ptr;

    } else {

        buffer.init(size, u8(0));
        std::memcpy(buffer.ptr, memory, size);
        memory = buffer.ptr;
    }
    storage = newStorage;
    return true;
}

bool
RtgDisplay::fetch(RtgFrame &frame)
{
    constexpr auto shift = VideoMemory::PAGE_SHIFT;

    std::lock_guard lock(mutex);

    frame.changes.clear();
    if (frame.nr == serial || (storage && storage->busy())) return false;

    auto rows = mode.rows();
    auto rowBytes = rtgBytes(mode.format, mode.width);
    bool all = frame.nr < reset || frame.nr > serial || frame.mode != mode;

    // The pixels are missing if the previous picture was located in a storage
    if (!storage && frame.direct) all = true;

    if (all) {

        frame.rowBytes = rowBytes;
        frame.data.assign(storage ? 0 : usize(rows * rowBytes), 0);
    }

    for (i32 row = 0; row < rows; row++) {

        auto line = isize(row) * mode.repeat;
        auto addr = line < mode.split ?
        isize(mode.start) + row * isize(mode.pitch) :
        (line - mode.split) / mode.repeat * isize(mode.pitch);

        // Skip rows that are unchanged or located outside the video memory
        if (addr + rowBytes > size) continue;
        if (!all) {

            bool modified = false;
            for (isize i = addr >> shift; i <= (addr + rowBytes - 1) >> shift; i++) {
                modified |= stamps[i] > frame.nr;
            }
            if (!modified) continue;
        }

        if (!storage) std::memcpy(frame.data.data() + row * rowBytes, memory + addr, rowBytes);

        // Merge adjacent rows
        if (!frame.changes.empty()) {

            auto &last = frame.changes.back();
            if (last.first + last.count == row && last.addr + last.count * isize(mode.pitch) == addr) {
                last.count++;
                continue;
            }
        }
        frame.changes.push_back({ row, 1, addr });
    }

    // In a new picture, all rows count as modified
    if (all && !storage) frame.changes.assign(1, { 0, rows });

    // Lock the memory until the GUI has read it
    if (storage && !frame.changes.empty()) storage->claim();

    frame.fresh = all;
    frame.direct = storage != nullptr;
    frame.vramSize = size;
    frame.nr = serial;
    frame.mode = mode;
    frame.palette = palette;
    frame.cursor = cursor;

    return true;
}

}
