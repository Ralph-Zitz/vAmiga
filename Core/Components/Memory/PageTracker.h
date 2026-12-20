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
#include <algorithm>
#include <cstring>
#include <vector>

namespace vamiga {

/* Keeps track of the memory pages that have been written to
 *
 * In run-ahead mode, the run-ahead instance is recreated after each user input,
 * which can be once per frame while the mouse is moving. Expansion RAM can be
 * as large as 256 MB, which is far too much to be copied that often. With the
 * help of this class, only those pages are copied that differ.
 *
 * Each of the two instances records its own modifications. A page is identical
 * in both instances if neither of them has modified it since the last sync.
 */
class PageTracker {

    static constexpr int PAGE_SHIFT = 12;
    static constexpr isize PAGE_SIZE = isize(1) << PAGE_SHIFT;

    // One flag for each page, plus one for accesses crossing the upper end
    mutable std::vector<u8> dirty;

public:

    // Adapts to a new memory size and marks everything as modified
    void init(isize bytes)
    {
        dirty.assign(usize((bytes + PAGE_SIZE - 1) >> PAGE_SHIFT) + 1, 1);
    }

    // Marks all pages as modified
    void markAll() { std::fill(dirty.begin(), dirty.end(), u8(1)); }

    // Marks the pages touched by a write access (which may be misaligned)
    template <int bytes> void mark(u32 offset)
    {
        dirty[offset >> PAGE_SHIFT] = 1;
        if constexpr (bytes > 1) dirty[(offset + bytes - 1) >> PAGE_SHIFT] = 1;
    }

    // Copies all modified pages. Both memories must have the same size
    void sync(u8 *dst, const PageTracker &other, const u8 *src, isize bytes)
    {
        for (isize i = 0, offset = 0; offset < bytes; i++, offset += PAGE_SIZE) {

            if (!(dirty[i] | other.dirty[i])) continue;

            std::memcpy(dst + offset, src + offset, usize(std::min(PAGE_SIZE, bytes - offset)));
            dirty[i] = other.dirty[i] = 0;
        }
    }
};

}
