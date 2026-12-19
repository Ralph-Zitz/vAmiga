// -----------------------------------------------------------------------------
// This file is part of vAmiga
//
// Copyright (C) Dirk W. Hoffmann. www.dirkwhoffmann.de
// Licensed under the Mozilla Public License v2
//
// See https://mozilla.org/MPL/2.0 for license information
// -----------------------------------------------------------------------------

#include "vaconfig.h"
#include "VirtualGfx.h"
#include "Emulator.h"
#include "CPU.h"
#include "Memory.h"
#include <cmath>

namespace vamiga {

//
// Interface of Picasso96
//

namespace {

// Offsets in struct BoardInfo
constexpr u32 BI_FLAGS = 0xBA, BI_CLUT = 0x242, BI_MOUSE_X = 0x566;

// Flags in struct BoardInfo
constexpr u32 BIF_HIRESSPRITE = 1 << 16, BIF_BIGSPRITE = 1 << 17;

// Draw modes
constexpr u8 JAM2 = 1, COMPLEMENT = 2, INVERSVID = 4;

struct PixelFormat { RtgFormat format; isize bpp; };

// Translates RGBFTYPE
PixelFormat pixelFormat(u32 rgbFormat)
{
    static constexpr PixelFormat formats[] = {

        { RtgFormat::NONE, 0 },     { RtgFormat::CLUT8, 1 },    { RtgFormat::RGB24, 3 },
        { RtgFormat::BGR24, 3 },    { RtgFormat::RGB16_LE, 2 }, { RtgFormat::RGB15_LE, 2 },
        { RtgFormat::ARGB32, 4 },   { RtgFormat::NONE, 4 },     { RtgFormat::NONE, 4 },
        { RtgFormat::BGRA32, 4 },   { RtgFormat::RGB16_BE, 2 }, { RtgFormat::RGB15_BE, 2 },
        { RtgFormat::NONE, 2 },     { RtgFormat::NONE, 2 }
    };
    return rgbFormat < std::size(formats) ? formats[rgbFormat] : formats[0];
}

/* Available resolutions
 *
 * The position of a resolution determines its display ID, which programs store
 * in their settings. Hence, new resolutions have to be added at the end.
 */
constexpr struct { u16 width, height; } resolutions[] = {

    {  320,  200 }, {  320,  240 }, {  320,  256 }, {  400,  300 }, {  512,  384 },
    {  640,  400 }, {  640,  480 }, {  640,  512 }, {  720,  480 }, {  720,  576 },
    {  800,  600 }, {  960,  540 }, { 1024,  600 }, { 1024,  768 }, { 1152,  864 },
    { 1280,  720 }, { 1280,  768 }, { 1280,  800 }, { 1280,  960 }, { 1280, 1024 },
    { 1366,  768 }, { 1440,  900 }, { 1600,  900 }, { 1600, 1200 }, { 1680, 1050 },
    { 1920, 1080 }, { 1920, 1200 }, { 2048, 1152 }, { 2048, 1536 }, { 2560, 1080 },
    { 2560, 1440 }, { 2560, 1600 }, { 2880, 1800 }, { 3200, 1800 }, { 3440, 1440 },
    { 3840, 1080 }, { 3840, 1600 }, { 3840, 2160 }, { 3840, 2400 }, { 5120, 1440 },
    { 5120, 2160 }, { 5120, 2880 }
};

// Entry of the mode list (see VirtualCardRom.s)
constexpr isize MODE_ENTRY = 48;

// Combines two bytes like the blitter of the Amiga (bit n belongs to minterm n)
inline u8 combine(u8 op, u8 s, u8 d)
{
    return u8(((op & 8) ? (s & d) : 0) | ((op & 4) ? (s & ~d) : 0) |
              ((op & 2) ? (~s & d) : 0) | ((op & 1) ? (~s & ~d) : 0));
}

// Writes a row of pixels with the same color
void fillRow(u8 *p, const u8 *pen, isize bpp, isize count)
{
    if (bpp == 1) { std::memset(p, pen[0], usize(count)); return; }

    // Double the number of finished pixels in each step
    std::memcpy(p, pen, usize(bpp));
    for (isize done = 1; done < count; done *= 2) {
        std::memcpy(p + done * bpp, p, usize(std::min(done, count - done) * bpp));
    }
}

// Expands a row of single bit pixels
void expandRow(u8 *p, const u8 *bits, isize skip, isize count, isize bpp,
               const u8 *fg, const u8 *bg, u8 drawMode, u8 mask)
{
    u8 inversion = (drawMode & INVERSVID) ? 0xFF : 0x00;

    for (isize i = skip; i < skip + count; i++, p += bpp) {

        bool set = ((bits[i >> 3] ^ inversion) >> (7 - (i & 7))) & 1;

        if (drawMode & COMPLEMENT) {

            if (set) for (isize j = 0; j < bpp; j++) p[j] ^= bpp == 1 ? mask : 0xFF;
            continue;
        }
        if (!set && !(drawMode & JAM2)) continue;

        auto *pen = set ? fg : bg;

        switch (bpp) {

            case 1:  p[0] = u8((pen[0] & mask) | (p[0] & ~mask)); break;
            case 2:  std::memcpy(p, pen, 2); break;
            case 3:  std::memcpy(p, pen, 3); break;
            default: std::memcpy(p, pen, 4); break;
        }
    }
}

// Splits up a pen. The first byte is the one at the lowest address
struct Pen {

    u8 bytes[4];

    Pen(u32 value, isize bpp)
    {
        for (isize i = 0; i < 4; i++) bytes[i] = i < bpp ? u8(value >> 8 * (bpp - 1 - i)) : 0;
    }
};

}


//
// Initializing
//

VirtualGfx &
VirtualGfx::operator=(const VirtualGfx &other)
{
    CLONE(width)
    CLONE(height)
    CLONE(vtotal)
    CLONE(pitch)
    CLONE(start)
    CLONE(format)
    CLONE(refresh)
    CLONE(xOffset)
    CLONE(yOffset)
    CLONE_ARRAY(palette)
    CLONE(cursor)

    return *this;
}

void
VirtualGfx::reset()
{
    width = height = vtotal = pitch = 0;
    start = format = 0;
    refresh = 60.0;
    xOffset = yOffset = 0;
    std::fill(std::begin(palette), std::end(palette), 0xFF000000);
    cursor = {};
}


//
// Querying the picture
//

RtgMode
VirtualGfx::getMode() const
{
    RtgMode result;

    auto [type, bpp] = pixelFormat(format);

    // Reject incomplete setups
    if (width <= 0 || height <= 0 || pitch < width * bpp || type == RtgFormat::NONE) return result;
    if (isize(height) * width * bpp > vram.size()) return result;

    result.width = width;
    result.height = height;
    result.pitch = pitch;
    result.start = start;
    result.format = type;
    result.refresh = refresh;

    return result;
}

std::array<u32, 256>
VirtualGfx::getPalette() const
{
    std::array<u32, 256> result;
    std::copy(std::begin(palette), std::end(palette), result.begin());
    return result;
}

u8
VirtualGfx::peekModes(u32 offset, isize vramSize)
{
    isize index = isize(offset) / MODE_ENTRY;

    // Skip all resolutions that don't fit into the video memory
    isize nr = 0, count = isize(std::size(resolutions));
    for (; nr < count; nr++) {
        if (isize(resolutions[nr].width) * resolutions[nr].height <= vramSize && index-- == 0) break;
    }
    if (nr == count) return 0;

    auto width = isize(resolutions[nr].width);
    auto height = isize(resolutions[nr].height);

    // Choose a timing with about 60 Hz. The pixel clock is a multiple of 1 MHz
    isize vtotal = height + height / 32 + 10;
    isize clock = ((width + 160) * vtotal * 60 + 999999) / 1000000;
    isize htotal = (clock * 1000000 + vtotal * 30) / (vtotal * 60);

    u16 formats = 0;
    for (isize bpp = 1; bpp <= 4; bpp++) if (width * height * bpp <= vramSize) formats |= u16(1 << bpp);

    u8 entry[MODE_ENTRY] = {};
    W16BE(entry + 0, u16(width));
    W16BE(entry + 2, u16(height));
    W32BE(entry + 4, u32(0x50001000 + nr * 0x10000));
    W32BE(entry + 8, u32(clock * 1000000));
    W16BE(entry + 12, u16(htotal));
    W16BE(entry + 14, u16(vtotal));
    W16BE(entry + 16, formats);
    std::memcpy(entry + 18, "P96-0:", 6);
    std::snprintf((char *)entry + 24, 22, "vAmiga:%dx%d", int(width), int(height));

    return entry[offset % MODE_ENTRY];
}


//
// Running commands
//

u32
VirtualGfx::execute(u32 command, u32 base)
{
    auto a = [&](int n) { return cpu.getA(n); };
    auto d = [&](int n) { return cpu.getD(n); };

    switch (command) {

        case SET_COLORS:

            setColors(a(0), u16(d(0)), u16(d(1)));
            return 1;

        case SET_DAC:

            format = d(7);
            return 1;

        case SET_GC:

            setMode(a(1));
            return 1;

        case SET_PANNING:
        {
            auto bpp = pixelFormat(d(7)).bpp;

            format = d(7);
            pitch = i32((u16(d(0)) * bpp + 3) & ~3);
            xOffset = i16(d(1));
            yOffset = i16(d(2));
            start = u32(isize(a(1) - base) + yOffset * isize(pitch) + xOffset * bpp);
            return 1;
        }
        case BYTES_PER_ROW:

            return u32((u16(d(0)) * pixelFormat(d(7)).bpp + 3) & ~3);

        case SET_DISPLAY:

            return !u16(d(0));

        case SET_SPRITE:

            cursor.visible = u16(d(0)) != 0;
            if (cursor.visible) setSpriteImage(a(0));
            return 1;

        case SPRITE_POS:

            cursor.x = i16(mem.spypeek16 <Accessor::CPU> (a(0) + BI_MOUSE_X)) - xOffset;
            cursor.y = i16(mem.spypeek16 <Accessor::CPU> (a(0) + BI_MOUSE_X + 2)) - yOffset;
            return 1;

        case SPRITE_IMAGE:

            setSpriteImage(a(0));
            return 1;

        case SPRITE_COLOR:

            if (u8(d(0)) < 3) {
                cursor.color[u8(d(0))] = 0xFF000000 | u32(u8(d(3))) << 16 | u32(u8(d(2))) << 8 | u8(d(1));
            }
            return 1;

        case FILL_RECT:             return !fillRect(base);
        case INVERT_RECT:           return !invertRect(base);
        case BLIT_RECT:             return !blitRect(base, false);
        case BLIT_RECT_COMPLETE:    return !blitRect(base, true);
        case BLIT_TEMPLATE:         return !blitTemplate(base);
        case BLIT_PATTERN:          return !blitPattern(base);
        case PLANAR_TO_CHUNKY:      return !blitPlanar(base, false);
        case PLANAR_TO_DIRECT:      return !blitPlanar(base, true);

        default:
            return 0;
    }
}

void
VirtualGfx::setColors(u32 bi, u32 first, u32 count)
{
    for (u32 i = first; i < std::min(first + count, u32(256)); i++) {

        auto addr = bi + BI_CLUT + 3 * i;
        auto r = mem.spypeek8 <Accessor::CPU> (addr);
        auto g = mem.spypeek8 <Accessor::CPU> (addr + 1);
        auto b = mem.spypeek8 <Accessor::CPU> (addr + 2);
        palette[i] = 0xFF000000 | u32(b) << 16 | u32(g) << 8 | r;
    }
}

void
VirtualGfx::setMode(u32 modeInfo)
{
    width = mem.spypeek16 <Accessor::CPU> (modeInfo + 18);
    height = mem.spypeek16 <Accessor::CPU> (modeInfo + 20);
    vtotal = mem.spypeek16 <Accessor::CPU> (modeInfo + 34);

    auto htotal = mem.spypeek16 <Accessor::CPU> (modeInfo + 24);
    auto clock = mem.spypeek32 <Accessor::CPU> (modeInfo + 44);

    // Modes created by the user may lack a reasonable timing
    refresh = htotal && vtotal ? double(clock) / (double(htotal) * vtotal) : 0.0;
    if (!(refresh >= 20.0 && refresh <= 400.0)) refresh = 60.0;

    // Compensate for the granularity of the pixel clock
    if (auto rounded = std::round(refresh); std::abs(refresh - rounded) < 0.01 * rounded) refresh = rounded;
}

void
VirtualGfx::setSpriteImage(u32 bi)
{
    auto flags = mem.spypeek32 <Accessor::CPU> (bi + BI_FLAGS);
    auto w = isize(mem.spypeek8 <Accessor::CPU> (bi + BI_MOUSE_X + 4));
    auto h = isize(mem.spypeek8 <Accessor::CPU> (bi + BI_MOUSE_X + 5));
    auto image = mem.spypeek32 <Accessor::CPU> (bi + BI_MOUSE_X + 8);

    // Each row consists of two bitplanes with 16 or 32 pixels
    isize words = (flags & BIF_HIRESSPRITE) ? 2 : 1;
    isize zoom = (flags & BIF_BIGSPRITE) ? 2 : 1;

    cursor.size = 64;
    cursor.pixels.fill(0);
    if (!image) return;

    for (isize y = 0; y < std::min(h, isize(64)); y++) {

        auto row = image + u32((1 + y / zoom) * 4 * words);

        for (isize x = 0; x < std::min({ w, 16 * words * zoom, isize(64) }); x++) {

            auto column = x / zoom;
            auto addr = row + u32(column / 16 * 2);
            auto bit = 15 - column % 16;
            auto lo = mem.spypeek16 <Accessor::CPU> (addr) >> bit & 1;
            auto hi = mem.spypeek16 <Accessor::CPU> (addr + u32(2 * words)) >> bit & 1;
            cursor.pixels[usize(y * 64 + x)] = u8(hi << 1 | lo);
        }
    }
}


//
// Drawing
//

bool
VirtualGfx::locate(u32 renderInfo, u32 base, u32 rgbFormat, i16 x, i16 y, i16 w, i16 h, Area &result)
{
    auto addr = isize(mem.spypeek32 <Accessor::CPU> (renderInfo)) - isize(base);
    auto bytesPerRow = isize(i16(mem.spypeek16 <Accessor::CPU> (renderInfo + 4)));
    auto bpp = pixelFormat(rgbFormat).bpp;

    // Leave everything unusual to Picasso96
    if (!bpp || addr < 0 || bytesPerRow <= 0 || x < 0 || y < 0 || w <= 0 || h <= 0) return false;

    auto first = addr + y * bytesPerRow + x * bpp;
    if (first + (h - 1) * bytesPerRow + w * bpp > vram.size()) return false;

    result = { vram.ptr() + first, bytesPerRow, bpp, w, h };
    return true;
}

void
VirtualGfx::touch(const Area &area)
{
    auto offset = area.ptr - vram.ptr();
    auto bytes = area.width * area.bpp;

    if (area.pitch < VideoMemory::PAGE_SIZE) {

        vram.touch(u32(offset), (area.height - 1) * area.pitch + bytes);

    } else {

        for (isize y = 0; y < area.height; y++) vram.touch(u32(offset + y * area.pitch), bytes);
    }
}

bool
VirtualGfx::fillRect(u32 base)
{
    Area dst;
    if (!locate(cpu.getA(1), base, cpu.getD(7), i16(cpu.getD(0)), i16(cpu.getD(1)),
                i16(cpu.getD(2)), i16(cpu.getD(3)), dst)) return false;

    Pen pen(cpu.getD(4), dst.bpp);
    auto mask = u8(cpu.getD(5));

    for (isize y = 0; y < dst.height; y++) {

        auto *p = dst.ptr + y * dst.pitch;

        if (dst.bpp > 1 || mask == 0xFF) {
            fillRow(p, pen.bytes, dst.bpp, dst.width);
        } else {
            for (isize x = 0; x < dst.width; x++) p[x] = u8((pen.bytes[0] & mask) | (p[x] & ~mask));
        }
    }
    touch(dst);
    return true;
}

bool
VirtualGfx::invertRect(u32 base)
{
    Area dst;
    if (!locate(cpu.getA(1), base, cpu.getD(7), i16(cpu.getD(0)), i16(cpu.getD(1)),
                i16(cpu.getD(2)), i16(cpu.getD(3)), dst)) return false;

    auto mask = dst.bpp > 1 ? u8(0xFF) : u8(cpu.getD(4));

    for (isize y = 0; y < dst.height; y++) {

        auto *p = dst.ptr + y * dst.pitch;
        for (isize x = 0; x < dst.width * dst.bpp; x++) p[x] ^= mask;
    }
    touch(dst);
    return true;
}

bool
VirtualGfx::blitRect(u32 base, bool complete)
{
    auto w = i16(cpu.getD(4)), h = i16(cpu.getD(5));
    auto format = cpu.getD(7);

    // Argument D6 is either a logic operation or a mask
    auto op = complete ? u8(cpu.getD(6) & 15) : u8(12);
    auto mask = complete ? u8(0xFF) : u8(cpu.getD(6));

    Area src, dst;
    if (!locate(cpu.getA(1), base, format, i16(cpu.getD(0)), i16(cpu.getD(1)), w, h, src)) return false;
    if (!locate(cpu.getA(complete ? 2 : 1), base, format, i16(cpu.getD(2)), i16(cpu.getD(3)), w, h, dst)) return false;

    if (dst.bpp > 1) mask = 0xFF;
    auto bytes = dst.width * dst.bpp;
    std::vector<u8> row;

    for (isize i = 0; i < dst.height; i++) {

        // Take care of overlapping areas
        auto y = dst.ptr > src.ptr ? dst.height - 1 - i : i;
        auto *to = dst.ptr + y * dst.pitch;
        auto *from = src.ptr + y * src.pitch;

        if (op == 12 && mask == 0xFF) { std::memmove(to, from, usize(bytes)); continue; }

        row.assign(from, from + bytes);
        for (isize x = 0; x < bytes; x++) {
            to[x] = u8((combine(op, row[usize(x)], to[x]) & mask) | (to[x] & ~mask));
        }
    }
    touch(dst);
    return true;
}

bool
VirtualGfx::blitTemplate(u32 base)
{
    Area dst;
    if (!locate(cpu.getA(1), base, cpu.getD(7), i16(cpu.getD(0)), i16(cpu.getD(1)),
                i16(cpu.getD(2)), i16(cpu.getD(3)), dst)) return false;

    auto info = cpu.getA(2);
    auto addr = mem.spypeek32 <Accessor::CPU> (info);
    auto bytesPerRow = i16(mem.spypeek16 <Accessor::CPU> (info + 4));
    auto skip = isize(mem.spypeek8 <Accessor::CPU> (info + 6));
    auto drawMode = mem.spypeek8 <Accessor::CPU> (info + 7);
    Pen fg(mem.spypeek32 <Accessor::CPU> (info + 8), dst.bpp);
    Pen bg(mem.spypeek32 <Accessor::CPU> (info + 12), dst.bpp);

    addr += u32(skip / 8);
    skip %= 8;

    std::vector<u8> bits(usize((skip + dst.width + 7) / 8));

    for (isize y = 0; y < dst.height; y++, addr += u32(bytesPerRow)) {

        for (usize i = 0; i < bits.size(); i++) bits[i] = mem.spypeek8 <Accessor::CPU> (addr + u32(i));
        expandRow(dst.ptr + y * dst.pitch, bits.data(), skip, dst.width, dst.bpp,
                  fg.bytes, bg.bytes, drawMode, u8(cpu.getD(4)));
    }
    touch(dst);
    return true;
}

bool
VirtualGfx::blitPattern(u32 base)
{
    Area dst;
    if (!locate(cpu.getA(1), base, cpu.getD(7), i16(cpu.getD(0)), i16(cpu.getD(1)),
                i16(cpu.getD(2)), i16(cpu.getD(3)), dst)) return false;

    // The pattern is 16 pixels wide. The number of rows is a power of two
    auto info = cpu.getA(2);
    auto addr = mem.spypeek32 <Accessor::CPU> (info);
    auto xShift = isize(mem.spypeek16 <Accessor::CPU> (info + 4) & 15);
    auto yShift = u32(mem.spypeek16 <Accessor::CPU> (info + 6));
    Pen fg(mem.spypeek32 <Accessor::CPU> (info + 8), dst.bpp);
    Pen bg(mem.spypeek32 <Accessor::CPU> (info + 12), dst.bpp);
    auto size = mem.spypeek8 <Accessor::CPU> (info + 16);
    auto drawMode = mem.spypeek8 <Accessor::CPU> (info + 17);
    if (size > 16) return false;

    std::vector<u8> bits(usize((xShift + dst.width + 15) / 16 * 2));

    for (isize y = 0; y < dst.height; y++) {

        auto word = mem.spypeek16 <Accessor::CPU> (addr + 2 * ((u32(y) + yShift) & ((1u << size) - 1)));
        for (usize i = 0; i < bits.size(); i += 2) { bits[i] = HI_BYTE(word); bits[i + 1] = LO_BYTE(word); }
        expandRow(dst.ptr + y * dst.pitch, bits.data(), xShift, dst.width, dst.bpp,
                  fg.bytes, bg.bytes, drawMode, u8(cpu.getD(4)));
    }
    touch(dst);
    return true;
}

bool
VirtualGfx::blitPlanar(u32 base, bool direct)
{
    auto bitmap = cpu.getA(1);
    auto renderInfo = cpu.getA(2);
    auto format = mem.spypeek32 <Accessor::CPU> (renderInfo + 8);
    auto srcX = i16(cpu.getD(0)), srcY = i16(cpu.getD(1));
    auto op = u8(cpu.getD(6)), mask = u8(cpu.getD(7));

    Area dst;
    if (srcX < 0 || srcY < 0 || op > 15 || direct != (pixelFormat(format).bpp > 1)) return false;
    if (!locate(renderInfo, base, format, i16(cpu.getD(2)), i16(cpu.getD(3)),
                i16(cpu.getD(4)), i16(cpu.getD(5)), dst)) return false;

    auto bytesPerRow = mem.spypeek16 <Accessor::CPU> (bitmap);
    auto depth = std::min(isize(mem.spypeek8 <Accessor::CPU> (bitmap + 5)), isize(8));
    auto planes = u8((1 << depth) - 1);

    // Operations that involve the target are only defined for chunky pixels
    if (direct && op != 0 && op != 3 && op != 12 && op != 15) return false;

    // Get the colors
    std::vector<Pen> pens;
    if (direct) {

        auto table = cpu.getA(3) + 4;
        for (u32 i = 0; i <= planes; i++) pens.emplace_back(mem.spypeek32 <Accessor::CPU> (table + 4 * i), dst.bpp);
    }

    std::vector<u8> row(usize(dst.width));

    for (isize y = 0; y < dst.height; y++) {

        std::fill(row.begin(), row.end(), u8(0));

        // Collect the pixels
        for (isize i = 0; i < depth; i++) {

            auto plane = mem.spypeek32 <Accessor::CPU> (bitmap + 8 + 4 * u32(i));

            // There are two special values for empty and solid planes
            if (plane == 0) continue;
            if (plane == 0xFFFFFFFF) { for (auto &it : row) it |= u8(1 << i); continue; }

            auto addr = plane + u32((srcY + y) * bytesPerRow + srcX / 8);
            isize bit = 7 - srcX % 8;
            auto byte = mem.spypeek8 <Accessor::CPU> (addr);

            for (auto &it : row) {

                if (bit < 0) { byte = mem.spypeek8 <Accessor::CPU> (++addr); bit = 7; }
                it |= u8(((byte >> bit--) & 1) << i);
            }
        }

        auto *p = dst.ptr + y * dst.pitch;

        if (direct) {

            for (isize x = 0; x < dst.width; x++) {

                auto index = op == 0 ? u8(0) : op == 15 ? planes :
                u8((op == 3 ? row[usize(x)] ^ 0xFF : row[usize(x)]) & mask & planes);
                std::memcpy(p + x * dst.bpp, pens[index].bytes, usize(dst.bpp));
            }

        } else {

            for (isize x = 0; x < dst.width; x++) {
                p[x] = u8((combine(op, row[usize(x)], p[x]) & mask) | (p[x] & ~mask));
            }
        }
    }
    touch(dst);
    return true;
}

}
