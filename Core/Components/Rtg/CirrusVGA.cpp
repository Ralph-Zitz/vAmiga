// -----------------------------------------------------------------------------
// Cirrus Logic GD542x emulation for vAmiga
//
// Derived from the QEMU Cirrus CLGD 54xx VGA emulator and the QEMU VGA emulator
// with modifications by Toni Wilen (WinUAE).
//
// Copyright (c) 2003-2004 Fabrice Bellard
// Copyright (c) 2004 Makoto Suzuki (suzu)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
// THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
// -----------------------------------------------------------------------------

#include "vaconfig.h"
#include "CirrusVGA.h"
#include <cmath>

namespace vamiga {

// Blitter modes (GR30)
static constexpr u8 BLTMODE_BACKWARDS       = 0x01;
static constexpr u8 BLTMODE_TO_CPU          = 0x02;
static constexpr u8 BLTMODE_FROM_CPU        = 0x04;
static constexpr u8 BLTMODE_TRANSPARENT     = 0x08;
static constexpr u8 BLTMODE_PATTERN         = 0x40;
static constexpr u8 BLTMODE_EXPAND          = 0x80;

// Extended blitter modes (GR33)
static constexpr u8 BLTEXT_DWORD            = 0x01;
static constexpr u8 BLTEXT_INVERT           = 0x02;
static constexpr u8 BLTEXT_SOLIDFILL        = 0x04;

// Blitter status (GR31)
static constexpr u8 BLT_BUSY                = 0x01;
static constexpr u8 BLT_START               = 0x02;
static constexpr u8 BLT_RESET               = 0x04;
static constexpr u8 BLT_STATUS              = 0x08;
static constexpr u8 BLT_FIFOUSED            = 0x10;
static constexpr u8 BLT_AUTOSTART           = 0x80;

static constexpr u8 srMask[5] = { 0x03, 0x3D, 0x0F, 0x3F, 0x0E };
static constexpr u8 grMask[9] = { 0x0F, 0x0F, 0x0F, 0x1F, 0x03, 0x7F, 0x0F, 0x0F, 0xFF };

// Expands a 4 bit mask into a 32 bit mask with one byte for each plane
static constexpr u32 planes(u8 value)
{
    return
    (value & 1 ? 0x000000FF : 0) | (value & 2 ? 0x0000FF00 : 0) |
    (value & 4 ? 0x00FF0000 : 0) | (value & 8 ? 0xFF000000 : 0);
}

// Reads or writes a pixel consisting of B bytes (little endian)
template <int B> static inline u32 load(const u8 *p)
{
    u32 result = p[0];
    if constexpr (B > 1) result |= u32(p[1]) << 8;
    if constexpr (B > 2) result |= u32(p[2]) << 16;
    if constexpr (B > 3) result |= u32(p[3]) << 24;
    return result;
}

template <int B> static inline void store(u8 *p, u32 value)
{
    p[0] = u8(value);
    if constexpr (B > 1) p[1] = u8(value >> 8);
    if constexpr (B > 2) p[2] = u8(value >> 16);
    if constexpr (B > 3) p[3] = u8(value >> 24);
}

CirrusVGA &
CirrusVGA::operator=(const CirrusVGA &other)
{
    CLONE_ARRAY(sr)
    CLONE_ARRAY(gr)
    CLONE_ARRAY(cr)
    CLONE_ARRAY(ar)
    CLONE(srIndex)
    CLONE(grIndex)
    CLONE(crIndex)
    CLONE(arIndex)
    CLONE(arFlipFlop)
    CLONE(shadowGr0)
    CLONE(shadowGr1)
    CLONE(msr)
    CLONE(fcr)
    CLONE(latch)
    CLONE_ARRAY(palette)
    CLONE_ARRAY(cursorPalette)
    CLONE_ARRAY(dacCache)
    CLONE(dacState)
    CLONE(dacSubIndex)
    CLONE(dacReadIndex)
    CLONE(dacWriteIndex)
    CLONE(hiddenDac)
    CLONE(hiddenDacLock)
    CLONE(cursorX)
    CLONE(cursorY)
    CLONE(vrefToggle)
    CLONE(bltKind)
    CLONE(bltRop)
    CLONE(bltMode)
    CLONE(bltModeExt)
    CLONE(bltBpp)
    CLONE(bltWidth)
    CLONE(bltHeight)
    CLONE(bltDstPitch)
    CLONE(bltSrcPitch)
    CLONE(bltDst)
    CLONE(bltSrc)
    CLONE(bltFg)
    CLONE(bltBg)
    CLONE_ARRAY(bltBuf)
    CLONE(bltBufPos)
    CLONE(bltBufEnd)
    CLONE(bltRowsLeft)
    CLONE(linear)

    updateBanks();
    return *this;
}

void
CirrusVGA::reset()
{
    std::fill(std::begin(sr), std::end(sr), u8(0));
    std::fill(std::begin(gr), std::end(gr), u8(0));
    std::fill(std::begin(cr), std::end(cr), u8(0));
    std::fill(std::begin(ar), std::end(ar), u8(0));
    std::fill(std::begin(palette), std::end(palette), u8(0));
    std::fill(std::begin(cursorPalette), std::end(cursorPalette), u8(0));
    srIndex = grIndex = crIndex = arIndex = 0;
    arFlipFlop = false;
    shadowGr0 = shadowGr1 = 0;
    msr = fcr = 0;
    latch = 0;
    dacState = dacSubIndex = dacReadIndex = dacWriteIndex = 0;
    cursorX = cursorY = 0;
    vrefToggle = 0;
    bltKind = BLT_NONE;
    bltBufPos = bltBufEnd = bltRowsLeft = 0;

    sr[0x06] = 0x0F;        // Extensions are locked
    sr[0x0F] = 0x18;        // 2 MB of memory
    sr[0x15] = 0x03;        // Memory size (scratch register)
    sr[0x17] = 0x38;        // ISA bus
    sr[0x1F] = 0x22;        // Memory clock
    cr[0x27] = deviceId;
    hiddenDacLock = 5;
    hiddenDac = 0;

    update();
}

void
CirrusVGA::updateBanks()
{
    mask = u32(vram.size() - 1);

    updateBank(0);
    updateBank(1);
}

void
CirrusVGA::update()
{
    updateBanks();

    bool bltActive = bltBufEnd != 0;
    bool svga = sr[0x07] & 0x01;
    bool mmio = (sr[0x17] & 0x44) == 0x44;
    bool scaled = (gr[0x0B] & 0x14) == 0x14 || (gr[0x0B] & 0x02);
    bool extended = (gr[0x0B] & 0x04) && ((gr[0x05] & 7) == 4 || (gr[0x05] & 7) == 5);

    linear = vram.size() && svga && !bltActive && !mmio && !scaled && !extended && validMemoryConfig();
}


//
// I/O ports
//

bool
CirrusVGA::invalidPort(u32 port) const
{
    // The location of some ports depends on the display type (color or mono)
    return msr & 1 ? port >= 0x3B0 && port <= 0x3BF : port >= 0x3D0 && port <= 0x3DF;
}

u8
CirrusVGA::spyPort(u32 port) const
{
    if (invalidPort(port)) return 0xFF;

    switch (port) {

        case 0x3C0: return arFlipFlop ? 0 : arIndex;
        case 0x3C1: return (arIndex & 0x1F) < 21 ? ar[arIndex & 0x1F] : 0;
        case 0x3C4: return srIndex;
        case 0x3C5: return readSR();
        case 0x3C6: return 0xFF;
        case 0x3C7: return dacState;
        case 0x3C8: return dacWriteIndex;
        case 0x3CA: return fcr;
        case 0x3CC: return msr;
        case 0x3CE: return grIndex;
        case 0x3CF: return

            grIndex == 0 ? shadowGr0 :
            grIndex == 1 ? shadowGr1 :
            grIndex < 0x3A ? gr[grIndex] : 0xFF;

        case 0x3B4:
        case 0x3D4: return crIndex;
        case 0x3B5:
        case 0x3D5: return cr[crIndex];

        default:
            return 0;
    }
}

u8
CirrusVGA::readPort(u32 port, double beam, bool irq)
{
    if (invalidPort(port)) return 0xFF;

    switch (port) {

        case 0x3C2:

            // Input status 0 (DAC sensing and pending interrupt)
            return u8(0x10 | (irq ? 0x80 : 0));

        case 0x3C6:

            // The hidden DAC register shows up in the fifth access
            if (++hiddenDacLock == 5) {

                hiddenDacLock = 0;
                return hiddenDac;
            }
            return 0xFF;

        case 0x3C8:

            hiddenDacLock = 0;
            return dacWriteIndex;

        case 0x3C9:

            return readPalette();

        case 0x3B5:
        case 0x3D5:

            return readCR();

        case 0x3BA:
        case 0x3DA:
        {
            // Input status 1 (bit 3: vertical retrace, bit 0: display is off)
            arFlipFlop = false;

            auto line = beam * totalLines();
            auto scale = cr[0x17] & 4 ? 2 : 1;
            auto start = (cr[0x10] | (cr[0x07] & 0x04) << 6 | (cr[0x07] & 0x80) << 2) * scale;
            auto length = std::max(1, (cr[0x11] - cr[0x10]) & 0x0F) * scale;
            auto column = line - std::floor(line);

            bool vsync = line >= start && line < start + length;
            bool hblank = column * (cr[0x00] + 5) >= cr[0x01] + 1;
            bool vblank = line >= displayedLines();

            return u8((vsync ? 0x08 : 0) | (vblank || hblank ? 0x01 : 0));
        }
        default:

            return spyPort(port);
    }
}

void
CirrusVGA::writePort(u32 port, u8 value)
{
    if (invalidPort(port)) return;

    switch (port) {

        case 0x3C0: writeAR(value); break;
        case 0x3C2: msr = value & ~0x10; break;
        case 0x3C4: srIndex = value; break;
        case 0x3C5: writeSR(value); break;
        case 0x3C6: if (hiddenDacLock == 4) hiddenDac = value; hiddenDacLock = 0; break;
        case 0x3C7: dacReadIndex = value; dacSubIndex = 0; dacState = 3; break;
        case 0x3C8: dacWriteIndex = value; dacSubIndex = 0; dacState = 0; break;
        case 0x3C9: writePalette(value); break;
        case 0x3CE: grIndex = value; break;
        case 0x3CF: writeGR(grIndex, value); break;
        case 0x3B4:
        case 0x3D4: crIndex = value; break;
        case 0x3B5:
        case 0x3D5: writeCR(value); break;
        case 0x3BA:
        case 0x3DA: fcr = value & 0x10; break;

        default:
            break;
    }
}

u8
CirrusVGA::readSR() const
{
    // The upper bits of the cursor registers are part of the index
    if ((srIndex & 0x1F) == 0x10) return sr[0x10];
    if ((srIndex & 0x1F) == 0x11) return sr[0x11];

    return srIndex < 0x20 ? sr[srIndex] : 0xFF;
}

void
CirrusVGA::writeSR(u8 value)
{
    if ((srIndex & 0x1F) == 0x10) {

        sr[0x10] = value;
        cursorX = value << 3 | srIndex >> 5;
        return;
    }
    if ((srIndex & 0x1F) == 0x11) {

        sr[0x11] = value;
        cursorY = value << 3 | srIndex >> 5;

        /* The GD542x data book states that multiplying the vertical registers
         * by two doesn't work with the hardware cursor. CyberGraphX does it
         * nevertheless.
         */
        if (cr[0x17] & 0x04) cursorY <<= 1;
        return;
    }
    if (srIndex >= 0x20) return;

    switch (srIndex) {

        case 0x00: case 0x01: case 0x02: case 0x03: case 0x04:

            sr[srIndex] = value & srMask[srIndex];
            break;

        case 0x05:

            break;

        case 0x06:

            // Locks or unlocks the Cirrus extensions
            sr[0x06] = (value & 0x17) == 0x12 ? 0x12 : 0x0F;
            break;

        case 0x17:

            sr[0x17] = u8((sr[0x17] & 0x38) | (value & 0xC7));
            update();
            break;

        case 0x07:

            sr[srIndex] = value;
            update();
            break;

        case 0x0F:

            /* Don't update the memory mapping. A changed memory configuration
             * takes effect when the mapping is altered the next time.
             */
            sr[srIndex] = value;
            break;

        default:

            sr[srIndex] = value;
            break;
    }
}

void
CirrusVGA::writeGR(u8 reg, u8 value)
{
    switch (reg) {

        case 0x00: gr[0x00] = value & 0x0F; shadowGr0 = value; break;
        case 0x01: gr[0x01] = value & 0x0F; shadowGr1 = value; break;

        case 0x02: case 0x03: case 0x04: case 0x06: case 0x07: case 0x08:

            gr[reg] = value & grMask[reg];
            break;

        case 0x05: gr[reg] = value & grMask[reg]; update(); break;
        case 0x09:
        case 0x0A:
        case 0x0B: gr[reg] = value; update(); break;

        // The blitter of the GD543x supports larger areas and more colors
        case 0x21: gr[reg] = value & (is543x() ? 0x1F : 0x07); break;
        case 0x23: gr[reg] = value & (is543x() ? 0x1F : 0x03); break;
        case 0x25:
        case 0x27: gr[reg] = value & (is543x() ? 0x1F : 0x0F); break;
        case 0x2E: gr[reg] = value & (is543x() ? 0x3F : 0x1F); break;
        case 0x30: gr[reg] = value & (is543x() ? 0xFF : 0xDF); break;

        case 0x2A:

            gr[reg] = value & (is543x() ? 0x3F : 0x1F);
            if (gr[0x31] & BLT_AUTOSTART) startBlitter();
            break;

        case 0x31:

            writeBlitterStatus(value);
            break;

        case 0x0C: case 0x0D:
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x17:
        case 0x20: case 0x22: case 0x24: case 0x26: case 0x28: case 0x29:
        case 0x2C: case 0x2D: case 0x2F:
        case 0x32: case 0x33: case 0x34: case 0x35: case 0x38: case 0x39:

            gr[reg] = value;
            break;

        default:
            break;
    }
}

u8
CirrusVGA::readCR()
{
    switch (crIndex) {

        case 0x24: return arFlipFlop ? 0x80 : 0x00;
        case 0x26: return arIndex & 0x3F;
        case 0x3F: return vrefToggle ^= 0x80;

        default:
            return cr[crIndex];
    }
}

void
CirrusVGA::writeCR(u8 value)
{
    switch (crIndex) {

        // Read-only registers
        case 0x22: case 0x24: case 0x26: case 0x27:

            return;

        default:
            break;
    }

    // CR0 - CR7 can be write-protected, except for bit 4 in CR7
    if (crIndex <= 7 && (cr[0x11] & 0x80)) {

        if (crIndex == 7) cr[7] = u8((cr[7] & ~0x10) | (value & 0x10));
        return;
    }

    cr[crIndex] = value;
}

void
CirrusVGA::writeAR(u8 value)
{
    if (!arFlipFlop) {

        arIndex = value & 0x3F;

    } else {

        auto index = arIndex & 0x1F;

        if (index <= 0x0F) ar[index] = value & 0x3F;
        else if (index == 0x10) ar[index] = value & ~0x10;
        else if (index == 0x11) ar[index] = value;
        else if (index == 0x12) ar[index] = value & 0x3F;
        else if (index <= 0x14) ar[index] = value & 0x0F;
    }
    arFlipFlop = !arFlipFlop;
}

u8
CirrusVGA::readPalette()
{
    auto result = sr[0x12] & 0x02 ?
    cursorPalette[(dacReadIndex & 0x0F) * 3 + dacSubIndex] :
    palette[dacReadIndex * 3 + dacSubIndex];

    if (++dacSubIndex == 3) { dacSubIndex = 0; dacReadIndex++; }
    return result;
}

void
CirrusVGA::writePalette(u8 value)
{
    dacCache[dacSubIndex] = value;

    if (++dacSubIndex == 3) {

        auto *entry = sr[0x12] & 0x02 ?
        cursorPalette + (dacWriteIndex & 0x0F) * 3 :
        palette + dacWriteIndex * 3;

        std::copy(dacCache, dacCache + 3, entry);
        dacSubIndex = 0;
        dacWriteIndex++;
    }
}

// Maps the memory-mapped blitter registers to the graphics controller registers
static constexpr u8 mmioReg(u32 addr)
{
    constexpr u8 map[0x24] = {

        0x00, 0x10, 0x12, 0x14, 0x01, 0x11, 0x13, 0x15,
        0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27,
        0x28, 0x29, 0x2A, 0xFF, 0x2C, 0x2D, 0x2E, 0x2F,
        0x30, 0xFF, 0x32, 0x33, 0x34, 0x35, 0xFF, 0xFF,
        0x38, 0x39, 0xFF, 0xFF
    };
    return addr == 0x40 ? 0x31 : addr < 0x24 ? map[addr] : 0xFF;
}

u8
CirrusVGA::readMMIO(u32 addr) const
{
    auto reg = mmioReg(addr);
    return reg == 0xFF ? 0xFF : reg == 0 ? shadowGr0 : reg == 1 ? shadowGr1 : gr[reg];
}

void
CirrusVGA::writeMMIO(u32 addr, u8 value)
{
    if (auto reg = mmioReg(addr); reg != 0xFF) writeGR(reg, value);
}


//
// Video memory
//

bool
CirrusVGA::validMemoryConfig() const
{
    /* The chip needs both memory banks to address the maximum amount of memory.
     * CyberGraphX utilizes this feature to determine the memory size.
     */
    return vram.size() != (is543x() ? MB(4) : MB(2)) || (sr[0x0F] & 0x80);
}

void
CirrusVGA::updateBank(isize nr)
{
    bool dual = gr[0x0B] & 0x01;

    u32 offset = u32(dual ? gr[0x09 + nr] : gr[0x09]) << (gr[0x0B] & 0x20 ? 14 : 12);
    if (!dual && nr) offset += 0x8000;

    bankBase[nr] = offset < u32(vram.size()) ? offset : 0;
}

u8
CirrusVGA::peekSlow(u32 addr)
{
    addr &= mask;

    if (!validMemoryConfig()) return 0xFF;
    if (!(sr[0x07] & 0x01)) return peekPlanar(addr);

    // Memory-mapped I/O
    if ((sr[0x17] & 0x44) == 0x44 && (addr | 0xFF) == mask) return readMMIO(addr & 0xFF);

    if ((gr[0x0B] & 0x14) == 0x14) addr <<= 4;
    else if (gr[0x0B] & 0x02) addr <<= 3;

    return vram.data.ptr[addr & mask];
}

void
CirrusVGA::pokeSlow(u32 addr, u8 value)
{
    addr &= mask;

    if (!validMemoryConfig()) return;
    if (!(sr[0x07] & 0x01)) { pokePlanar(addr, value); return; }

    // Memory-mapped I/O
    if ((sr[0x17] & 0x44) == 0x44 && (addr | 0xFF) == mask) { writeMMIO(addr & 0xFF, value); return; }

    // CPU to screen blits
    if (bltBufEnd) { feedBlitter(value); return; }

    if ((gr[0x0B] & 0x14) == 0x14) addr <<= 4;
    else if (gr[0x0B] & 0x02) addr <<= 3;
    addr &= mask;

    if ((gr[0x0B] & 0x04) && ((gr[0x05] & 7) == 4 || (gr[0x05] & 7) == 5)) {

        pokeExtended(addr, value);

    } else {

        vram.data.ptr[addr] = value;
        vram.touch(addr);
    }
}

void
CirrusVGA::pokeExtended(u32 addr, u8 value)
{
    /* Extended write modes: Each bit of the written value determines the color
     * of a pixel. Pixels with a cleared bit are skipped in mode 4.
     */
    auto *data = vram.data.ptr;
    bool opaque = (gr[0x05] & 7) == 5;
    bool hicolor = (gr[0x0B] & 0x14) == 0x14;

    for (u32 i = 0; i < 8; i++, value = u8(value << 1)) {

        bool bit = value & 0x80;
        if (!bit && !opaque) continue;

        if (hicolor) {

            auto offset = (addr + 2 * i) & mask & ~1u;
            data[offset] = bit ? shadowGr1 : shadowGr0;
            data[offset + 1] = bit ? gr[0x11] : gr[0x10];
            vram.touch(offset);

        } else {

            auto offset = (addr + i) & mask;
            data[offset] = bit ? shadowGr1 : shadowGr0;
            vram.touch(offset);
        }
    }
}

u8
CirrusVGA::peekPlanar(u32 addr)
{
    auto *data = vram.data.ptr;
    auto size = u32(vram.size());

    addr &= size / 4 - 1;
    switch ((gr[0x06] >> 2) & 3) {

        case 2: addr -= 0x10000; break;
        case 3: addr -= 0x18000; break;
        default: break;
    }
    if (addr >= size / 4) return 0xFF;

    // Chain 4 mode
    if (sr[0x04] & 0x08) return data[addr];

    // Odd/even mode
    if (gr[0x05] & 0x10) return data[(addr & ~1u) << 1 | (gr[0x04] & 2) | (addr & 1)];

    // Latched access
    latch = load<4>(data + 4 * addr);

    // Read mode 0
    if (!(gr[0x05] & 0x08)) return u8(latch >> (8 * (gr[0x04] & 3)));

    // Read mode 1
    u32 diff = (latch ^ planes(gr[0x02])) & planes(gr[0x07]);
    return u8(~(diff | diff >> 8 | diff >> 16 | diff >> 24));
}

void
CirrusVGA::pokePlanar(u32 addr, u8 value)
{
    auto *data = vram.data.ptr;
    auto size = u32(vram.size());

    addr &= size / 4 - 1;
    switch ((gr[0x06] >> 2) & 3) {

        case 2: addr -= 0x10000; break;
        case 3: addr -= 0x18000; break;
        default: break;
    }
    if (addr >= size / 4) return;

    // Chain 4 mode
    if (sr[0x04] & 0x08) {

        if (sr[0x02] & (1 << (addr & 3))) { data[addr] = value; vram.touch(addr); }
        return;
    }

    // Odd/even mode
    if (gr[0x05] & 0x10) {

        auto plane = (gr[0x04] & 2) | (addr & 1);
        if (sr[0x02] & (1 << plane)) {

            addr = (addr & ~1u) << 1 | plane;
            data[addr] = value;
            vram.touch(addr);
        }
        return;
    }

    // Latched access
    auto replicate = [](u8 byte) { return u32(byte) * 0x01010101; };
    auto rotated = u8(value >> (gr[0x03] & 7) | value << (8 - (gr[0x03] & 7)));

    u32 result = latch;
    u32 bits = replicate(gr[0x08]);

    switch (gr[0x05] & 3) {

        case 0:
        {
            auto enable = planes(gr[0x01]);
            result = (replicate(rotated) & ~enable) | (planes(gr[0x00]) & enable);
            break;
        }
        case 1:

            break;

        case 2:

            result = planes(value & 0x0F);
            break;

        case 3:

            result = planes(gr[0x00]);
            bits &= replicate(rotated);
            break;
    }

    if ((gr[0x05] & 3) != 1) {

        switch ((gr[0x03] >> 3) & 3) {

            case 1: result &= latch; break;
            case 2: result |= latch; break;
            case 3: result ^= latch; break;
            default: break;
        }
        result = (result & bits) | (latch & ~bits);
    }

    auto enabled = planes(sr[0x02]);
    auto *cell = data + 4 * addr;
    store<4>(cell, (load<4>(cell) & ~enabled) | (result & enabled));
    vram.touch(4 * addr);
}


//
// Blitter
//

// Calls a function with the raster operation that is selected by GR32
template <class F> static void withRop(u8 code, F &&func)
{
    switch (code) {

        case 0x00: func([](u32, u32) { return u32(0); }); break;
        case 0x05: func([](u32 d, u32 s) { return s & d; }); break;
        case 0x09: func([](u32 d, u32 s) { return s & ~d; }); break;
        case 0x0B: func([](u32 d, u32) { return ~d; }); break;
        case 0x0D: func([](u32, u32 s) { return s; }); break;
        case 0x0E: func([](u32, u32) { return ~u32(0); }); break;
        case 0x50: func([](u32 d, u32 s) { return ~s & d; }); break;
        case 0x59: func([](u32 d, u32 s) { return s ^ d; }); break;
        case 0x6D: func([](u32 d, u32 s) { return s | d; }); break;
        case 0x90: func([](u32 d, u32 s) { return ~s | ~d; }); break;
        case 0x95: func([](u32 d, u32 s) { return ~(s ^ d); }); break;
        case 0xAD: func([](u32 d, u32 s) { return s | ~d; }); break;
        case 0xD0: func([](u32, u32 s) { return ~s; }); break;
        case 0xD6: func([](u32 d, u32 s) { return ~s | d; }); break;
        case 0xDA: func([](u32 d, u32 s) { return ~s & ~d; }); break;

        default:
            break;
    }
}

// Calls a function with the number of bytes per pixel
template <class F> static void withDepth(i32 bytes, F &&func)
{
    switch (bytes) {

        case 1: func(std::integral_constant<int, 1>()); break;
        case 2: func(std::integral_constant<int, 2>()); break;
        case 3: func(std::integral_constant<int, 3>()); break;
        case 4: func(std::integral_constant<int, 4>()); break;

        default:
            break;
    }
}

i32
CirrusVGA::clip(i64 addr, u32 mask, i32 pitch, i32 width, i32 height, bool backwards)
{
    // Blits fed by the CPU don't read from video memory
    if (mask == 0 || height <= 0 || width <= 0) return height;

    i64 size = i64(mask) + 1;
    i64 lo = backwards ? addr - width + 1 : addr;
    i64 hi = backwards ? addr : addr + width - 1;

    if (lo < 0 || hi >= size) return 0;
    if (pitch > 0) return i32(std::min(i64(height), (size - 1 - hi) / pitch + 1));
    if (pitch < 0) return i32(std::min(i64(height), lo / -i64(pitch) + 1));
    return height;
}

template <int B, class R> void
CirrusVGA::blitFill(i32 height, R rop)
{
    auto addr = bltDst & mask;
    auto width = (bltWidth + B - 1) / B * B;

    height = clip(addr, mask, bltDstPitch, width, height);

    for (i32 y = 0; y < height; y++, addr += bltDstPitch) {

        auto *d = vram.data.ptr + addr;
        for (i32 x = 0; x < width; x += B) store<B>(d + x, rop(load<B>(d + x), bltFg));
        vram.touch(addr, width);
    }
}

template <class R> void
CirrusVGA::blitCopy(const u8 *src, u32 srcAddr, u32 srcMask, i32 srcPitch, i32 height, R rop)
{
    bool back = (bltMode & BLTMODE_BACKWARDS) && srcMask;
    i64 d = bltDst & mask;
    i64 s = srcAddr & srcMask;

    height = clip(d, mask, bltDstPitch, bltWidth, height, back);
    height = clip(s, srcMask, srcPitch, bltWidth, height, back);

    // Backward blits provide the address of the last byte
    if (back) { d -= bltWidth - 1; s -= bltWidth - 1; }

    for (i32 y = 0; y < height; y++, d += bltDstPitch, s += srcPitch) {

        auto *to = vram.data.ptr + d;
        auto *from = src + s;

        /* If both areas overlap in the wrong direction, pixels are copied
         * multiple times. Some programs utilize this effect to fill areas.
         */
        bool safe = !srcMask || std::abs(d - s) >= bltWidth || (back ? d >= s : d <= s);

        if (bltRop == 0x0D && safe) {

            std::memmove(to, from, bltWidth);

        } else if (back) {

            i32 x = bltWidth;
            for (; x >= 4; x -= 4) store<4>(to + x - 4, rop(load<4>(to + x - 4), load<4>(from + x - 4)));
            for (; x > 0; x--) store<1>(to + x - 1, rop(load<1>(to + x - 1), load<1>(from + x - 1)));

        } else {

            i32 x = 0;
            for (; x + 4 <= bltWidth; x += 4) store<4>(to + x, rop(load<4>(to + x), load<4>(from + x)));
            for (; x < bltWidth; x++) store<1>(to + x, rop(load<1>(to + x), load<1>(from + x)));
        }
        vram.touch(u32(d), bltWidth);
    }
}

template <int B, class R> void
CirrusVGA::blitCopyTransp(const u8 *src, u32 srcAddr, u32 srcMask, i32 srcPitch, i32 height, R rop)
{
    bool back = (bltMode & BLTMODE_BACKWARDS) && srcMask;
    auto width = (bltWidth + B - 1) / B * B;
    i64 d = bltDst & mask;
    i64 s = srcAddr & srcMask;
    auto key = B == 1 ? u32(gr[0x34]) : u32(gr[0x34] | gr[0x35] << 8);
    constexpr u32 bits = B == 1 ? 0xFF : 0xFFFF;

    height = clip(d, mask, bltDstPitch, width, height, back);
    height = clip(s, srcMask, srcPitch, width, height, back);

    if (back) { d -= width - 1; s -= width - 1; }

    for (i32 y = 0; y < height; y++, d += bltDstPitch, s += srcPitch) {

        auto *to = vram.data.ptr + d;
        auto *from = src + s;

        for (i32 i = 0; i < width; i += B) {

            auto x = back ? width - B - i : i;
            auto pixel = rop(load<B>(to + x), load<B>(from + x)) & bits;
            if (pixel != key) store<B>(to + x, pixel);
        }
        vram.touch(u32(d), width);
    }
}

template <int B, class R> void
CirrusVGA::blitPattern(const u8 *src, i32 height, R rop)
{
    // The pattern consists of 8 x 8 pixels (24 bit patterns are padded)
    constexpr i32 patternPitch = B == 3 ? 32 : 8 * B;

    auto skip = B == 3 ? gr[0x2F] & 0x1F : (gr[0x2F] & 7) * B;
    auto width = (bltWidth - skip + B - 1) / B * B;
    auto addr = (bltDst & mask) + skip;
    auto row = bltSrc & 7;

    if (width <= 0) return;
    height = clip(addr, mask, bltDstPitch, width, height);

    for (i32 y = 0; y < height; y++, addr += bltDstPitch, row = (row + 1) & 7) {

        auto *d = vram.data.ptr + addr;
        auto *pattern = src + row * patternPitch;
        auto col = (skip / B) & 7;

        for (i32 x = 0; x < width; x += B, col = (col + 1) & 7) {
            store<B>(d + x, rop(load<B>(d + x), load<B>(pattern + col * B)));
        }
        vram.touch(addr, width);
    }
}

template <int B, class R> void
CirrusVGA::blitExpand(const u8 *src, u32 srcAddr, u32 srcMask, i32 height, bool transp, R rop)
{
    // In 24 bit modes, GR2F counts bytes if transparency is enabled
    auto skip = B == 3 && transp ? gr[0x2F] & 0x1F : (gr[0x2F] & 7) * B;
    auto skipPixels = skip / B;
    auto width = (bltWidth - skip + B - 1) / B * B;
    auto invert = transp && (bltModeExt & BLTEXT_INVERT) ? 0xFF : 0x00;
    auto addr = (bltDst & mask) + skip;

    // Number of source bytes per row
    auto srcBytes = width <= 0 ? skipPixels / 8 + 1 : (skipPixels + width / B - 1) / 8 + 1;

    src += srcAddr & srcMask;
    height = clip(addr, mask, bltDstPitch, width, height);
    height = clip(srcAddr & srcMask, srcMask, srcBytes, srcBytes, height);

    for (i32 y = 0; y < height; y++, addr += bltDstPitch, src += srcBytes) {

        auto *d = vram.data.ptr + addr;

        auto *from = src + skipPixels / 8;
        auto bits = (*from++ ^ invert) << (skipPixels & 7);

        for (i32 x = 0, pos = skipPixels & 7; x < width; x += B, pos++, bits <<= 1) {

            if (pos == 8) { bits = *from++ ^ invert; pos = 0; }
            bool bit = bits & 0x80;
            if (bit || !transp) store<B>(d + x, rop(load<B>(d + x), bit ? bltFg : bltBg));
        }
        vram.touch(addr, width);
    }
}

template <int B, class R> void
CirrusVGA::blitExpandPattern(const u8 *src, i32 height, bool transp, R rop)
{
    auto skip = B == 3 && transp ? gr[0x2F] & 0x1F : (gr[0x2F] & 7) * B;
    auto width = (bltWidth - skip + B - 1) / B * B;
    auto invert = transp && (bltModeExt & BLTEXT_INVERT) ? 0xFF : 0x00;
    auto addr = (bltDst & mask) + skip;
    auto row = bltSrc & 7;

    if (width <= 0) return;
    height = clip(addr, mask, bltDstPitch, width, height);

    for (i32 y = 0; y < height; y++, addr += bltDstPitch, row = (row + 1) & 7) {

        auto *d = vram.data.ptr + addr;
        auto bits = src[row] ^ invert;

        for (i32 x = 0, pos = skip / B; x < width; x += B, pos++) {

            bool bit = (bits << (pos & 7)) & 0x80;
            if (bit || !transp) store<B>(d + x, rop(load<B>(d + x), bit ? bltFg : bltBg));
        }
        vram.touch(addr, width);
    }
}

void
CirrusVGA::blit(const u8 *src, u32 srcAddr, u32 srcMask, i32 srcPitch, i32 height)
{
    withRop(bltRop, [&](auto rop) {

        if (bltKind == BLT_COPY) {

            blitCopy(src, srcAddr, srcMask, srcPitch, height, rop);
            return;
        }

        withDepth(bltBpp, [&](auto depth) {

            constexpr int B = decltype(depth)::value;

            switch (bltKind) {

                case BLT_FILL:                  blitFill<B>(height, rop); break;
                case BLT_PATTERN:               blitPattern<B>(src, height, rop); break;
                case BLT_EXPAND:                blitExpand<B>(src, srcAddr, srcMask, height, false, rop); break;
                case BLT_EXPAND_TRANSP:         blitExpand<B>(src, srcAddr, srcMask, height, true, rop); break;
                case BLT_EXPAND_PATTERN:        blitExpandPattern<B>(src, height, false, rop); break;
                case BLT_EXPAND_PATTERN_TRANSP: blitExpandPattern<B>(src, height, true, rop); break;
                case BLT_COPY_TRANSP:

                    if constexpr (B <= 2) blitCopyTransp<B>(src, srcAddr, srcMask, srcPitch, height, rop);
                    break;

                default:
                    break;
            }
        });
    });
}

void
CirrusVGA::startBlitter()
{
    gr[0x31] |= BLT_BUSY | BLT_STATUS;

    bltWidth = (gr[0x20] | gr[0x21] << 8) + 1;
    bltHeight = (gr[0x22] | gr[0x23] << 8) + 1;
    bltDstPitch = gr[0x24] | gr[0x25] << 8;
    bltSrcPitch = gr[0x26] | gr[0x27] << 8;
    bltDst = u32(gr[0x28] | gr[0x29] << 8 | gr[0x2A] << 16);
    bltSrc = u32(gr[0x2C] | gr[0x2D] << 8 | gr[0x2E] << 16);
    bltBpp = ((gr[0x30] >> 4) & 3) + 1;
    bltMode = gr[0x30] & ~0x30;
    bltModeExt = gr[0x33];
    bltRop = gr[0x32];
    bltFg = u32(shadowGr1) | u32(gr[0x11]) << 8 | u32(gr[0x13]) << 16 | u32(gr[0x15]) << 24;
    bltBg = u32(shadowGr0) | u32(gr[0x10]) << 8 | u32(gr[0x12]) << 16 | u32(gr[0x14]) << 24;

    bool transp = bltMode & BLTMODE_TRANSPARENT;
    bool pattern = bltMode & BLTMODE_PATTERN;
    bool expand = bltMode & BLTMODE_EXPAND;
    bool fromCpu = bltMode & BLTMODE_FROM_CPU;

    // Transferring data to the CPU is not supported
    if (bltMode & BLTMODE_TO_CPU) { resetBlitter(); return; }

    // Determine the operation
    if (pattern && expand && !transp && (bltModeExt & BLTEXT_SOLIDFILL)) {
        bltKind = BLT_FILL;
    } else if (pattern && expand) {
        bltKind = transp ? BLT_EXPAND_PATTERN_TRANSP : BLT_EXPAND_PATTERN;
    } else if (pattern) {
        bltKind = BLT_PATTERN;
    } else if (expand) {
        bltKind = transp ? BLT_EXPAND_TRANSP : BLT_EXPAND;
    } else {
        bltKind = transp ? BLT_COPY_TRANSP : BLT_COPY;
    }

    if ((bltKind == BLT_COPY || bltKind == BLT_COPY_TRANSP) && (bltMode & BLTMODE_BACKWARDS)) {

        bltDstPitch = -bltDstPitch;
        bltSrcPitch = -bltSrcPitch;
    }

    if (bltKind == BLT_FILL) {

        blit(nullptr, 0, 0, 0, bltHeight);
        resetBlitter();
        return;
    }

    if (fromCpu) {

        // Determine the number of bytes making up a row
        if (pattern) {

            bltSrcPitch = expand ? 8 : bltBpp == 3 ? 256 : 64 * bltBpp;
            bltRowsLeft = 1;

        } else {

            auto pixels = bltWidth / bltBpp;

            bltSrcPitch =
            !expand ? (bltWidth + 3) & ~3 :
            bltModeExt & BLTEXT_DWORD ? (pixels + 31) / 32 * 4 : (pixels + 7) / 8;
            bltRowsLeft = bltHeight;

            // Forward blits start at the first byte
            if (bltDstPitch < 0) bltDstPitch = -bltDstPitch;
        }
        bltBufPos = 0;
        bltBufEnd = std::max(1, bltSrcPitch);
        update();
        return;
    }

    if (pattern) {

        // Make sure that the entire pattern resides inside the video memory
        auto addr = bltSrc & ~7u & mask;
        auto size = expand ? 8u : bltBpp == 3 ? 256u : 64u * bltBpp;
        if (addr + size <= mask + 1) blit(vram.data.ptr + addr, 0, 0, 0, bltHeight);

    } else {

        blit(vram.data.ptr, bltSrc, mask, bltSrcPitch, bltHeight);
    }
    resetBlitter();
}

void
CirrusVGA::feedBlitter(u8 value)
{
    bltBuf[bltBufPos++] = value;
    if (bltBufPos < bltBufEnd) return;

    // A row (or the pattern) is complete
    bltBufPos = 0;

    if (bltMode & BLTMODE_PATTERN) {

        blit(bltBuf, 0, 0, 0, bltHeight);
        resetBlitter();

    } else {

        blit(bltBuf, 0, 0, 0, 1);
        bltDst += bltDstPitch;
        if (--bltRowsLeft <= 0) resetBlitter();
    }
}

void
CirrusVGA::resetBlitter()
{
    gr[0x31] &= ~(BLT_START | BLT_BUSY | BLT_FIFOUSED | BLT_STATUS);

    bool active = bltBufEnd != 0;
    bltBufPos = bltBufEnd = bltRowsLeft = 0;
    if (active) update();
}

void
CirrusVGA::writeBlitterStatus(u8 value)
{
    auto old = gr[0x31];
    gr[0x31] = value;

    if (!(old & BLT_RESET) && (value & BLT_RESET)) resetBlitter();
    if (!(old & BLT_START) && (value & (BLT_START | BLT_RESET)) == BLT_START) startBlitter();
}


//
// Display
//

i32
CirrusVGA::bitsPerPixel() const
{
    switch (sr[0x07] & 0x0E) {

        case 0x02:
        case 0x06: return !(hiddenDac & 0x80) ? 8 : (hiddenDac & 0x0F) == 1 ? 16 : 15;
        case 0x04: return 24;
        case 0x08: return 32;

        default:
            return 8;
    }
}

i32
CirrusVGA::displayedLines() const
{
    i32 result = (cr[0x12] | (cr[0x07] & 0x02) << 7 | (cr[0x07] & 0x40) << 3) + 1;

    if (cr[0x1A] & 0x01) result *= 2;       // Interlace
    if (cr[0x17] & 0x04) result *= 2;       // Vertical registers are multiplied by 2

    return result;
}

i32
CirrusVGA::totalLines() const
{
    i32 result = (cr[0x06] | (cr[0x07] & 0x01) << 8 | (cr[0x07] & 0x20) << 4) + 2;

    if (cr[0x1A] & 0x01) result *= 2;
    if (cr[0x17] & 0x04) result *= 2;

    return std::max(result, displayedLines() + 1);
}

RtgMode
CirrusVGA::getMode() const
{
    RtgMode result;

    bool svga = sr[0x07] & 0x01;

    // Don't show anything if the screen is off or a text mode is active
    if ((sr[0x01] & 0x20) || (!svga && !(gr[0x06] & 0x01))) return result;

    result.width = (cr[0x01] + 1) * 8;
    result.height = displayedLines();
    result.repeat = ((cr[0x09] & 0x1F) + 1) << (cr[0x09] >> 7);
    result.refresh = refreshRate();
    result.pitch = (cr[0x13] | (cr[0x1B] & 0x10) << 4) << 3;

    result.start = 4 * u32(cr[0x0C] << 8 | cr[0x0D] | (cr[0x1B] & 0x01) << 16 |
                           (cr[0x1B] & 0x0C) << 15 | (cr[0x1D] & 0x80) << 12);

    // The display starts over at the beginning of the video memory
    i32 split = cr[0x18] | (cr[0x07] & 0x10) << 4 | (cr[0x09] & 0x40) << 3;
    if (cr[0x1A] & 0x01) split *= 2;
    if (cr[0x17] & 0x04) split *= 2;
    if (split + 1 < result.height) result.split = split + 1;

    if (svga) {

        switch (bitsPerPixel()) {

            case 15: result.format = RtgFormat::RGB15_LE; break;
            case 16: result.format = RtgFormat::RGB16_LE; break;
            case 24: result.format = RtgFormat::BGR24; break;
            case 32: result.format = RtgFormat::BGRA32; result.pitch *= 2; break;

            default:

                // The palette is in use if the DAC isn't switched to a hicolor mode
                result.format = RtgFormat::CLUT8;
                if (auto bpp = sr[0x07] & 0x0E; bpp == 0x02 || bpp == 0x06) result.width *= 2;
                break;
        }

    } else {

        switch ((gr[0x05] >> 5) & 3) {

            case 0:  result.format = RtgFormat::PLANAR4; break;
            case 1:  return RtgMode();
            default: result.format = RtgFormat::CLUT8; result.width /= 2; break;
        }
    }

    // Reject incomplete setups
    if (result.width < 64 || result.height < 64 || result.pitch == 0) return RtgMode();

    return result;
}

static u32
dacColor(const u8 *rgb)
{
    auto expand = [](u8 value) { value &= 0x3F; return u32(value << 2 | (value & 1) * 3); };
    return 0xFF000000 | expand(rgb[2]) << 16 | expand(rgb[1]) << 8 | expand(rgb[0]);
}

std::array<u32, 256>
CirrusVGA::getPalette() const
{
    std::array<u32, 256> result;

    if (!(sr[0x07] & 0x01) && ((gr[0x05] >> 5) & 3) == 0) {

        // Planar modes utilize the palette of the attribute controller, too
        for (isize i = 0; i < 256; i++) {

            auto index = ar[i & 0x0F];
            index = ar[0x10] & 0x80 ?
            u8((ar[0x14] & 0x0F) << 4 | (index & 0x0F)) :
            u8((ar[0x14] & 0x0C) << 4 | (index & 0x3F));
            result[i] = dacColor(palette + 3 * index);
        }

    } else {

        for (isize i = 0; i < 256; i++) result[i] = dacColor(palette + 3 * i);
    }
    return result;
}

RtgCursor
CirrusVGA::getCursor() const
{
    RtgCursor result;

    if (!(sr[0x12] & 0x01)) return result;

    bool large = sr[0x12] & 0x04;

    result.visible = true;
    result.x = cursorX;
    result.y = cursorY;
    result.size = large ? 64 : 32;
    result.invert = true;
    result.color[1] = dacColor(cursorPalette);
    result.color[2] = dacColor(cursorPalette + 3 * 0x0F);

    // The image is stored at the end of the video memory
    auto *image = vram.ptr() + vram.size() - KB(16) + (sr[0x13] & (large ? 0x3C : 0x3F)) * 256;

    for (i32 y = 0; y < result.size; y++) {

        auto *plane0 = image + (large ? 16 * y : 4 * y);
        auto *plane1 = plane0 + (large ? 8 : 128);

        for (i32 x = 0; x < result.size; x++) {

            auto bit = 7 - (x & 7);
            result.pixels[64 * y + x] = u8(((plane0[x >> 3] >> bit) & 1) | ((plane1[x >> 3] >> bit) & 1) << 1);
        }
    }
    return result;
}

double
CirrusVGA::refreshRate() const
{
    constexpr double fallback = 60.0;

    // Determine the frequency of the selected clock
    auto clock = (msr >> 2) & 3;
    auto num = sr[0x0B + clock] & 0x7F;
    auto den = (sr[0x1B + clock] >> 1) & 0x1F;
    if (num == 0 || den == 0) return fallback;

    auto vclk = 14318180.0 * num / den / (sr[0x1B + clock] & 1 ? 2 : 1);

    // In some modes, multiple clock cycles make up a pixel
    if ((sr[0x07] & 0x0E) == 0x02) vclk /= 2;
    if ((sr[0x07] & 0x0E) == 0x04) vclk /= 3;

    auto result = vclk / (8.0 * (cr[0x00] + 5) * totalLines());
    if (cr[0x1A] & 0x01) result *= 2;

    // Don't trust the result if no monitor could display it
    return result >= 40.0 && result <= 200.0 ? result : fallback;
}

double
CirrusVGA::vblankStart() const
{
    return std::min(1.0, double(displayedLines()) / totalLines());
}

bool
CirrusVGA::irqEnabled() const
{
    // CR11: bit 5 disables the interrupt, bit 4 clears it. GR17: bit 2 disables the pin
    return !(cr[0x11] & 0x20) && (cr[0x11] & 0x10) && !(gr[0x17] & 0x04);
}

}
