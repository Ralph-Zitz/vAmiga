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
#include <cstring>
#include <type_traits>

namespace vamiga {

/* Video memory of a graphics card
 *
 * The class keeps track of the pages that have been written to. The display
 * utilizes this information to transfer only those parts of the picture that
 * have changed, which keeps the costs independent of the resolution. Cloning
 * the memory and taking snapshots benefit in the same way.
 */
class VideoMemory {

public:

    static constexpr int PAGE_SHIFT = 12;
    static constexpr isize PAGE_SIZE = isize(1) << PAGE_SHIFT;

    // Page flags
    static constexpr u8 SHOW = 1;       // Modified since the display took over the page
    static constexpr u8 SYNC = 2;       // Modified since the memory has been cloned
    static constexpr u8 USED = 4;       // Modified since the memory has been erased

    Buffer<u8> data;

private:

    // One set of flags for each page
    mutable std::vector<u8> flags;

public:

    void init(isize bytes)
    {
        data.init(bytes, u8(0));
        flags.assign(usize(bytes >> PAGE_SHIFT), SHOW | SYNC);
    }

    VideoMemory &operator=(const VideoMemory &other)
    {
        bool fresh = size() != other.size();
        if (fresh) init(other.size());

        for (isize i = 0; i < pages(); i++) {

            if (fresh ? (other.flags[i] & USED) : ((flags[i] | other.flags[i]) & SYNC)) {
                std::memcpy(page(i), other.page(i), PAGE_SIZE);
            }
            other.flags[i] &= u8(~SYNC);
            flags[i] = SHOW | (other.flags[i] & USED);
        }
        return *this;
    }

    isize size() const { return data.size; }
    isize pages() const { return isize(flags.size()); }
    u8 *ptr() { return data.ptr; }
    const u8 *ptr() const { return data.ptr; }
    u8 *page(isize nr) { return data.ptr + (nr << PAGE_SHIFT); }
    const u8 *page(isize nr) const { return data.ptr + (nr << PAGE_SHIFT); }


    //
    // Tracking changes
    //

    void touch(u32 addr) { flags[addr >> PAGE_SHIFT] = SHOW | SYNC | USED; }

    void touch(u32 addr, isize bytes)
    {
        if (bytes <= 0) return;

        auto first = isize(addr >> PAGE_SHIFT);
        auto last = std::min((isize(addr) + bytes - 1) >> PAGE_SHIFT, pages() - 1);
        for (isize i = first; i <= last; i++) flags[i] = SHOW | SYNC | USED;
    }

    void touchAll() { for (auto &it : flags) it |= SHOW | SYNC; }

    // Checks whether the display has to take over a page and resets the flag
    bool fetch(isize nr)
    {
        if (!(flags[nr] & SHOW)) return false;
        flags[nr] &= u8(~SHOW);
        return true;
    }


    //
    // Serializing
    //

    template <class T>
    void serialize(T& worker)
    {
        constexpr bool loading = std::is_same_v<T, SerReader>;

        // Only store the pages that have been written to
        i64 bytes = size();
        Buffer<u8> used, packed;

        if constexpr (!loading) {

            used.init(pages(), u8(0));
            isize count = 0;
            for (isize i = 0; i < pages(); i++) { used[i] = (flags[i] & USED) != 0; count += used[i]; }

            packed.init(count << PAGE_SHIFT, u8(0));
            auto *to = packed.ptr;
            for (isize i = 0; i < pages(); i++) {
                if (used[i]) { std::memcpy(to, page(i), PAGE_SIZE); to += PAGE_SIZE; }
            }
        }

        worker << bytes << used << packed;

        if constexpr (loading) {

            init(isize(bytes));
            auto *from = packed.ptr;
            for (isize i = 0; i < std::min(pages(), used.size); i++) {

                if (!used[i] || from + PAGE_SIZE > packed.ptr + packed.size) continue;
                std::memcpy(page(i), from, PAGE_SIZE);
                flags[i] |= USED;
                from += PAGE_SIZE;
            }
        }
    }
};

}
