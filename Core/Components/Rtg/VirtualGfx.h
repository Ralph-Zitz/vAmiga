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

namespace vamiga {

/* Graphics chip of the virtual card
 *
 * The virtual card has no counterpart in the real world. It is controlled by a
 * Picasso96 driver which is located in the Rom of the card. The driver forwards
 * all requests to this class. As the emulator carries out all drawing
 * operations, the resolution is only limited by the size of the video memory.
 *
 * All commands follow the calling conventions of Picasso96: Arguments are
 * passed in the registers of the CPU, the result is returned in D0.
 */
class VirtualGfx {

public:

    // Layout of the register board (keep in sync with VirtualCardRom.s)
    static constexpr u32 CMD = 0x4000;
    static constexpr u32 INFO = 0x4100;
    static constexpr u32 MODES = 0x4200;

    // Commands
    enum Command : u32 {

        SET_SWITCH, SET_COLORS, SET_DAC, SET_GC, SET_PANNING, BYTES_PER_ROW, SET_DISPLAY,
        SET_SPRITE, SPRITE_POS, SPRITE_IMAGE, SPRITE_COLOR,
        FILL_RECT, INVERT_RECT, BLIT_RECT, BLIT_RECT_COMPLETE, BLIT_TEMPLATE, BLIT_PATTERN,
        PLANAR_TO_CHUNKY, PLANAR_TO_DIRECT,
        COMMANDS
    };

private:

    class Memory &mem;
    class CPU &cpu;
    VideoMemory &vram;

    // Screen mode
    i32 width = 0;
    i32 height = 0;
    i32 vtotal = 0;
    i32 pitch = 0;
    u32 start = 0;
    u32 format = 0;
    double refresh = 60.0;

    // Offset of the visible area in an oversized screen
    i32 xOffset = 0;
    i32 yOffset = 0;

    // Palette and mouse pointer
    u32 palette[256] {};
    RtgCursor cursor;


    //
    // Initializing
    //

public:

    VirtualGfx(class Memory &mem, class CPU &cpu, VideoMemory &vram) : mem(mem), cpu(cpu), vram(vram) { }
    VirtualGfx &operator=(const VirtualGfx &other);

    void reset();

    template <class T>
    void serialize(T& worker)
    {
        worker

        << width << height << vtotal << pitch << start << format << refresh
        << xOffset << yOffset << palette
        << cursor.visible << cursor.x << cursor.y << cursor.size
        << cursor.color[0] << cursor.color[1] << cursor.color[2] << cursor.invert
        << *reinterpret_cast<u8 (*)[64 * 64]>(cursor.pixels.data());
    }


    //
    // Querying the picture
    //

public:

    RtgMode getMode() const;
    std::array<u32, 256> getPalette() const;
    const RtgCursor &getCursor() const { return cursor; }
    double refreshRate() const { return refresh; }

    // Returns the start of the vertical blank in relation to the entire frame
    double vblankStart() const { return vtotal > height ? double(height) / vtotal : 1.0; }


    //
    // Running commands
    //

public:

    /* Executes a command. Argument 'base' is the address of the video memory.
     * Drawing commands return 0 if the operation has been carried out.
     */
    u32 execute(u32 command, u32 base);

    // Reads the list of screen modes the driver offers to Picasso96
    static u8 peekModes(u32 offset, isize vramSize);

private:

    // A rectangle in video memory
    struct Area { u8 *ptr; isize pitch; isize bpp; isize width; isize height; };

    // Translates the arguments of a command into a rectangle in video memory
    bool locate(u32 renderInfo, u32 base, u32 format, i16 x, i16 y, i16 w, i16 h, Area &result);

    // Marks an area as modified
    void touch(const Area &area);

    void setColors(u32 bi, u32 first, u32 count);
    void setMode(u32 modeInfo);
    void setSpriteImage(u32 bi);

    bool fillRect(u32 base);
    bool invertRect(u32 base);
    bool blitRect(u32 base, bool complete);
    bool blitTemplate(u32 base);
    bool blitPattern(u32 base);
    bool blitPlanar(u32 base, bool direct);
};

}
