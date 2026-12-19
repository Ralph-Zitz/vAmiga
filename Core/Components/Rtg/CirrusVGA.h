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

#pragma once

#include "RtgTypes.h"
#include "VideoMemory.h"

namespace vamiga {

/* Cirrus Logic GD542x graphics chip
 *
 * The class emulates the VGA core, the extended registers, the blitter, and
 * the hardware cursor. It doesn't know anything about the board it is mounted
 * on. The board forwards accesses to the I/O ports and the video memory.
 */
class CirrusVGA {

public:

    // Chip revision (as reported in CR27)
    static constexpr u8 GD5426 = 0x90;
    static constexpr u8 GD5428 = 0x98;
    static constexpr u8 GD5434 = 0xA8;
    static constexpr u8 GD5446 = 0xB8;

private:

    // Size of the buffer receiving the data of a CPU to screen blit
    static constexpr isize BLTBUF_SIZE = 8192;

    // Operations carried out by the blitter
    enum Kind : u8 {

        BLT_NONE, BLT_FILL, BLT_COPY, BLT_COPY_TRANSP, BLT_PATTERN,
        BLT_EXPAND, BLT_EXPAND_TRANSP, BLT_EXPAND_PATTERN, BLT_EXPAND_PATTERN_TRANSP
    };

    const u8 deviceId;

    // Attached video memory
    VideoMemory &vram;
    u32 mask = 0;


    //
    // Registers
    //

    u8 sr[256] {};                  // Sequencer
    u8 gr[256] {};                  // Graphics controller
    u8 cr[256] {};                  // CRT controller
    u8 ar[32] {};                   // Attribute controller
    u8 srIndex = 0;
    u8 grIndex = 0;
    u8 crIndex = 0;
    u8 arIndex = 0;
    bool arFlipFlop = false;

    // GR0 and GR1 are wider when used as blitter registers
    u8 shadowGr0 = 0;
    u8 shadowGr1 = 0;

    u8 msr = 0;
    u8 fcr = 0;
    u32 latch = 0;

    // Palette
    u8 palette[768] {};
    u8 cursorPalette[48] {};
    u8 dacCache[3] {};
    u8 dacState = 0;
    u8 dacSubIndex = 0;
    u8 dacReadIndex = 0;
    u8 dacWriteIndex = 0;
    u8 hiddenDac = 0;
    u8 hiddenDacLock = 0;

    // Hardware cursor
    i32 cursorX = 0;
    i32 cursorY = 0;

    // Toggles on each read access to CR3F
    u8 vrefToggle = 0;


    //
    // Blitter
    //

    u8 bltKind = BLT_NONE;
    u8 bltRop = 0;
    u8 bltMode = 0;
    u8 bltModeExt = 0;
    i32 bltBpp = 1;
    i32 bltWidth = 0;
    i32 bltHeight = 0;
    i32 bltDstPitch = 0;
    i32 bltSrcPitch = 0;
    u32 bltDst = 0;
    u32 bltSrc = 0;
    u32 bltFg = 0;
    u32 bltBg = 0;

    // CPU to screen blits
    u8 bltBuf[BLTBUF_SIZE + 64] {};
    i32 bltBufPos = 0;
    i32 bltBufEnd = 0;
    i32 bltRowsLeft = 0;


    //
    // Derived state
    //

    u32 bankBase[2] = { 0, 0x8000 };

    // Indicates if the CPU accesses the video memory without any side effects
    bool linear = false;


    //
    // Initializing
    //

public:

    CirrusVGA(u8 deviceId, VideoMemory &vram) : deviceId(deviceId), vram(vram) { }
    CirrusVGA &operator=(const CirrusVGA &other);

    void reset();

    // To be called if the state has been replaced
    void updateBanks();

    template <class T>
    void serialize(T& worker)
    {
        worker

        << sr << gr << cr << ar << srIndex << grIndex << crIndex << arIndex << arFlipFlop
        << shadowGr0 << shadowGr1 << msr << fcr << latch
        << palette << cursorPalette << dacCache << dacState << dacSubIndex
        << dacReadIndex << dacWriteIndex << hiddenDac << hiddenDacLock
        << cursorX << cursorY << vrefToggle
        << bltKind << bltRop << bltMode << bltModeExt << bltBpp << bltWidth << bltHeight
        << bltDstPitch << bltSrcPitch << bltDst << bltSrc << bltFg << bltBg
        << bltBuf << bltBufPos << bltBufEnd << bltRowsLeft << linear;
    }


    //
    // Accessing I/O ports (0x3B0 - 0x3DF)
    //

public:

    /* Reads a port. Argument 'beam' is the position of the electron beam in
     * the current frame and ranges from 0 to 1. It is only evaluated if one of
     * the status registers is read. Argument 'irq' is the state of the
     * interrupt flip-flop.
     */
    static bool needsBeam(u32 port) { return port == 0x3BA || port == 0x3DA; }
    u8 readPort(u32 port, double beam, bool irq);
    u8 spyPort(u32 port) const;
    void writePort(u32 port, u8 value);

private:

    bool invalidPort(u32 port) const;

    bool is543x() const { return deviceId >= GD5434; }

    u8 readSR() const;
    u8 readCR();
    void writeSR(u8 value);
    void writeGR(u8 reg, u8 value);
    void writeCR(u8 value);
    void writeAR(u8 value);
    u8 readPalette();
    void writePalette(u8 value);
    u8 readMMIO(u32 addr) const;
    void writeMMIO(u32 addr, u8 value);


    //
    // Accessing video memory
    //

public:

    u8 peek8(u32 addr)
    {
        return linear ? vram.data.ptr[translate(addr)] : peekSlow(addr);
    }
    u16 peek16(u32 addr)
    {
        if (linear && !(addr & 1)) {

            auto *p = vram.data.ptr + translate(addr);
            return u16(p[0] << 8 | p[1]);
        }
        auto hi = peek8(addr);
        return u16(hi << 8 | peek8(addr + 1));
    }
    u8 spypeek8(u32 addr) const { return vram.data.ptr[translate(addr)]; }

    void poke8(u32 addr, u8 value)
    {
        if (linear) {

            auto offset = translate(addr);
            vram.data.ptr[offset] = value;
            vram.touch(offset);

        } else {
            pokeSlow(addr, value);
        }
    }
    void poke16(u32 addr, u16 value)
    {
        if (linear && !(addr & 1)) {

            auto offset = translate(addr);
            vram.data.ptr[offset] = u8(value >> 8);
            vram.data.ptr[offset + 1] = u8(value);
            vram.touch(offset);

        } else {

            poke8(addr, u8(value >> 8));
            poke8(addr + 1, u8(value));
        }
    }

private:

    u32 translate(u32 addr) const
    {
        addr &= mask;
        return (bankBase[(addr >> 15) & 1] + (addr & ~0x8000u)) & mask;
    }

    // Determines how the CPU accesses the video memory
    void update();

    bool validMemoryConfig() const;
    void updateBank(isize nr);

    u8 peekSlow(u32 addr);
    void pokeSlow(u32 addr, u8 value);
    u8 peekPlanar(u32 addr);
    void pokePlanar(u32 addr, u8 value);
    void pokeExtended(u32 addr, u8 value);


    //
    // Running the blitter
    //

private:

    void startBlitter();
    void resetBlitter();
    void writeBlitterStatus(u8 value);
    void feedBlitter(u8 value);

    void blit(const u8 *src, u32 srcAddr, u32 srcMask, i32 srcPitch, i32 height);
    template <int B, class R> void blitFill(i32 height, R rop);
    template <class R> void blitCopy(const u8 *src, u32 srcAddr, u32 srcMask, i32 srcPitch, i32 height, R rop);
    template <int B, class R> void blitCopyTransp(const u8 *src, u32 srcAddr, u32 srcMask, i32 srcPitch, i32 height, R rop);
    template <int B, class R> void blitPattern(const u8 *src, i32 height, R rop);
    template <int B, class R> void blitExpand(const u8 *src, u32 srcAddr, u32 srcMask, i32 height, bool transp, R rop);
    template <int B, class R> void blitExpandPattern(const u8 *src, i32 height, bool transp, R rop);

    // Limits the height of a blit to the rows residing inside the video memory
    static i32 clip(i64 addr, u32 mask, i32 pitch, i32 width, i32 height, bool backwards = false);


    //
    // Driving the display
    //

public:

    // Returns the current screen mode
    RtgMode getMode() const;

    // Returns the translated palette
    std::array<u32, 256> getPalette() const;

    // Returns the hardware cursor
    RtgCursor getCursor() const;

    // Returns the refresh rate
    double refreshRate() const;

    // Returns the position of the vertical blank (0 = top, 1 = end of frame)
    double vblankStart() const;

    // Checks if the chip requests an interrupt in the vertical blank
    bool irqEnabled() const;

private:

    i32 displayedLines() const;
    i32 totalLines() const;
    i32 bitsPerPixel() const;
};

}
