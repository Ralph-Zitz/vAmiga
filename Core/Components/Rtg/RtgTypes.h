// -----------------------------------------------------------------------------
// This file is part of vAmiga
//
// Copyright (C) Dirk W. Hoffmann. www.dirkwhoffmann.de
// Licensed under the Mozilla Public License v2
//
// See https://mozilla.org/MPL/2.0 for license information
// -----------------------------------------------------------------------------
/// @file

#pragma once

#include "Infrastructure/OptionTypes.h"
#include <array>
#include <vector>

namespace vamiga {

//
// Enumerations
//

/// Graphics card model.
enum class RtgCardModel : long
{
    NONE,           ///< No graphics card
    PICASSO2P,      ///< Village Tronic Picasso II+
    VIRTUAL         ///< Virtual card for high resolutions
};

struct RtgCardModelEnum : utl::Reflectable<RtgCardModelEnum, RtgCardModel>
{
    static constexpr long minVal = 0;
    static constexpr long maxVal = long(RtgCardModel::VIRTUAL);

    static const char *_key(RtgCardModel value)
    {
        switch (value) {

            case RtgCardModel::NONE:        return "NONE";
            case RtgCardModel::PICASSO2P:   return "PICASSO2P";
            case RtgCardModel::VIRTUAL:     return "VIRTUAL";
        }
        return "???";
    }
    static const char *help(RtgCardModel value)
    {
        switch (value) {

            case RtgCardModel::NONE:        return "No graphics card";
            case RtgCardModel::PICASSO2P:   return "Picasso II+ (Zorro II, 2 MB)";
            case RtgCardModel::VIRTUAL:     return "Virtual card (Zorro III, high resolutions)";
        }
        return "???";
    }
};

/// Layout of a pixel in video memory.
enum class RtgFormat : long
{
    NONE,           ///< No picture
    PLANAR4,        ///< Four bitplanes, a group of 8 pixels is made up of 4 bytes
    CLUT8,          ///< One byte selects a palette entry
    RGB15_LE,       ///< 5:5:5 bits, little endian
    RGB16_LE,       ///< 5:6:5 bits, little endian
    RGB15_BE,       ///< 5:5:5 bits, big endian
    RGB16_BE,       ///< 5:6:5 bits, big endian
    BGR24,          ///< Three bytes: blue, green, red
    RGB24,          ///< Three bytes: red, green, blue
    BGRA32,         ///< Four bytes: blue, green, red, unused
    ARGB32          ///< Four bytes: unused, red, green, blue
};

struct RtgFormatEnum : utl::Reflectable<RtgFormatEnum, RtgFormat>
{
    static constexpr long minVal = 0;
    static constexpr long maxVal = long(RtgFormat::ARGB32);

    static const char *_key(RtgFormat value)
    {
        switch (value) {

            case RtgFormat::NONE:       return "NONE";
            case RtgFormat::PLANAR4:    return "PLANAR4";
            case RtgFormat::CLUT8:      return "CLUT8";
            case RtgFormat::RGB15_LE:   return "RGB15_LE";
            case RtgFormat::RGB16_LE:   return "RGB16_LE";
            case RtgFormat::RGB15_BE:   return "RGB15_BE";
            case RtgFormat::RGB16_BE:   return "RGB16_BE";
            case RtgFormat::BGR24:      return "BGR24";
            case RtgFormat::RGB24:      return "RGB24";
            case RtgFormat::BGRA32:     return "BGRA32";
            case RtgFormat::ARGB32:     return "ARGB32";
        }
        return "???";
    }
    static const char *help(RtgFormat value)
    {
        switch (value) {

            case RtgFormat::NONE:       return "No picture";
            case RtgFormat::PLANAR4:    return "16 colors (planar)";
            case RtgFormat::CLUT8:      return "256 colors";
            case RtgFormat::RGB15_LE:   return "15 bit";
            case RtgFormat::RGB16_LE:   return "16 bit";
            case RtgFormat::RGB15_BE:   return "15 bit";
            case RtgFormat::RGB16_BE:   return "16 bit";
            case RtgFormat::BGR24:      return "24 bit";
            case RtgFormat::RGB24:      return "24 bit";
            case RtgFormat::BGRA32:     return "32 bit";
            case RtgFormat::ARGB32:     return "32 bit";
        }
        return "???";
    }
};

/// Returns the number of bytes needed to store a row of pixels.
constexpr isize rtgBytes(RtgFormat format, isize pixels)
{
    switch (format) {

        case RtgFormat::NONE:       return 0;
        case RtgFormat::PLANAR4:    return (pixels + 7) / 8 * 4;
        case RtgFormat::CLUT8:      return pixels;
        case RtgFormat::RGB15_LE:
        case RtgFormat::RGB16_LE:
        case RtgFormat::RGB15_BE:
        case RtgFormat::RGB16_BE:   return pixels * 2;
        case RtgFormat::BGR24:
        case RtgFormat::RGB24:      return pixels * 3;
        case RtgFormat::BGRA32:
        case RtgFormat::ARGB32:     return pixels * 4;
    }
    return 0;
}


//
// Structures
//

/// Configuration of the graphics card.
struct RtgCardConfig
{
    RtgCardModel model;     ///< Emulated card
    isize vram;             ///< Video memory of the virtual card in MB
};

/** @brief  Screen mode of the graphics card
 *
 *  None of the values is limited by the interface. Which modes are available
 *  is determined by the emulated card and the size of the video memory.
 */
struct RtgMode
{
    i32 width = 0;                          ///< Pixels per row
    i32 height = 0;                         ///< Number of displayed lines
    i32 repeat = 1;                         ///< Number of lines showing the same row
    i32 split = INT32_MAX;                  ///< First line showing the start of the video memory
    i32 pitch = 0;                          ///< Distance between two rows in bytes
    u32 start = 0;                          ///< Location of the first row in video memory
    RtgFormat format = RtgFormat::NONE;     ///< Pixel format
    double refresh = 0.0;                   ///< Refresh rate in Hz

    /// Returns the number of rows needed to cover all lines.
    i32 rows() const { return (height + repeat - 1) / repeat; }

    bool operator==(const RtgMode &) const = default;
};

/// Hardware sprite of the graphics card.
struct RtgCursor
{
    bool visible = false;                   ///< Indicates whether the sprite is switched on
    i32 x = 0;                              ///< Horizontal position in pixels
    i32 y = 0;                              ///< Vertical position in lines
    i32 size = 0;                           ///< Width and height (at most 64)
    std::array<u32, 3> color {};            ///< Colors of the pixel values 1 to 3 (0xAABBGGRR)
    bool invert = false;                    ///< Pixel value 1 inverts the picture

    /// Pixel values (0 = transparent), 64 per row
    std::array<u8, 64 * 64> pixels {};

    bool operator==(const RtgCursor &) const = default;
};

/** @brief  Picture of the graphics card
 *
 *  The structure is owned by the viewer. RtgCardAPI::getFrame() brings it up to
 *  date and only touches the rows that have changed since the previous call.
 */
struct RtgFrame
{
    /// Range of rows
    struct Rows
    {
        i32 first;                          ///< Number of the first row
        i32 count;                          ///< Number of rows
        isize addr = 0;                     ///< Location of the first row in the video memory
    };

    u64 nr = 0;                             ///< Number of the picture (0 = none)
    RtgMode mode;                           ///< Screen mode
    std::array<u32, 256> palette {};        ///< Palette (0xAABBGGRR)
    RtgCursor cursor;                       ///< Hardware sprite
    isize rowBytes = 0;                     ///< Size of a single row
    std::vector<u8> data;                   ///< Raw pixels, one row after the other
    std::vector<Rows> changes;              ///< Rows updated by the latest call
    bool fresh = false;                     ///< All rows have been updated
    bool direct = false;                    ///< The pixels are in the RtgStorage and not in 'data'
    isize vramSize = 0;                     ///< Size of the video memory
};

/** Memory provided by the viewer that receives a copy of the video memory
 *
 *  A viewer can hand over memory the GPU has access to, which saves it from
 *  copying the pixels. See RtgCardAPI::setStorage().
 */
class RtgStorage
{
public:

    u8 *ptr = nullptr;                      ///< Start address
    isize size = 0;                         ///< Must match the size of the video memory

    virtual ~RtgStorage() = default;

    /** Checks whether the memory is being read. If so, the emulator leaves it alone
     *  and RtgCardAPI::getFrame() returns no new picture. Called by both threads.
     */
    virtual bool busy() const = 0;

    /** Called if getFrame() reports changes. From now on, the memory counts as busy
     *  until the viewer has read it.
     */
    virtual void claim() = 0;
};

/// Runtime state of the graphics card.
struct RtgCardInfo
{
    RtgCardModel model;                     ///< Emulated card
    bool mapped;                            ///< Indicates whether Kickstart has configured the card
    bool active;                            ///< Indicates whether the card drives the monitor
    u32 memAddr;                            ///< Base address of the video memory
    u32 regAddr;                            ///< Base address of the registers
    isize vramSize;                         ///< Size of the video memory in bytes
    RtgMode mode;                           ///< Screen mode
};

}
