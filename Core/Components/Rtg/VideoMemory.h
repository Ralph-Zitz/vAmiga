// -----------------------------------------------------------------------------
// This file is part of vAmiga
//
// Copyright (C) Dirk W. Hoffmann. www.dirkwhoffmann.de
// Licensed under the Mozilla Public License v2
//
// See https://mozilla.org/MPL/2.0 for license information
// -----------------------------------------------------------------------------

#pragma once

#include "BasicTypes.h"
#include "Infrastructure/Serializable.h"
#include "utl/storage.h"

namespace vamiga {

/* Video memory of a graphics card
 *
 * The class keeps track of the pages that have been written to. The display
 * utilizes this information to transfer only those parts of the picture that
 * have changed, which keeps the costs independent of the resolution.
 */
class VideoMemory {

public:

    static constexpr int PAGE_SHIFT = 12;

    Buffer<u8> data;

    // One flag for each page
    std::vector<u8> dirty;

    void init(isize bytes)
    {
        data.init(bytes, u8(0));
        dirty.assign(usize(bytes >> PAGE_SHIFT), 1);
    }

    VideoMemory &operator=(const VideoMemory &other)
    {
        data = other.data;
        dirty.assign(other.dirty.size(), 1);
        return *this;
    }

    isize size() const { return data.size; }
    u8 *ptr() { return data.ptr; }
    const u8 *ptr() const { return data.ptr; }

    void touch(u32 addr) { dirty[addr >> PAGE_SHIFT] = 1; }
    void touchAll() { dirty.assign(usize(data.size >> PAGE_SHIFT), 1); }

    void touch(u32 addr, isize bytes)
    {
        if (bytes <= 0) return;

        auto first = isize(addr >> PAGE_SHIFT);
        auto last = std::min((isize(addr) + bytes - 1) >> PAGE_SHIFT, isize(dirty.size()) - 1);
        for (isize i = first; i <= last; i++) dirty[i] = 1;
    }
};

}
