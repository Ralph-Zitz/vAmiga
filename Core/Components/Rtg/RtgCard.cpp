// -----------------------------------------------------------------------------
// This file is part of vAmiga
//
// Copyright (C) Dirk W. Hoffmann. www.dirkwhoffmann.de
// Licensed under the Mozilla Public License v2
//
// See https://mozilla.org/MPL/2.0 for license information
// -----------------------------------------------------------------------------

#include "vaconfig.h"
#include "RtgCard.h"
#include "Emulator.h"
#include "Snapshot.h"
#include "Memory.h"
#include "Paula.h"
#include "CPU.h"
#include "VirtualCardRom.h"
#include "utl/io.h"
#include <cmath>

namespace vamiga {

RtgCard::RtgCard(Amiga& ref) : ZorroBoard(ref)
{
    info.bind([this] { return cacheInfo(); } );
}

void
RtgCard::_dump(Category category, std::ostream &os) const
{
    using namespace utl;

    if (category == Category::Config) {

        dumpConfig(os);
        return;
    }

    ZorroBoard::_dump(category, os);

    if (category == Category::State && pluggedIn()) {

        auto mode = getMode();

        os << tab("Monitor");
        os << bol(monitor, "Graphics card", "Native video") << std::endl;
        os << tab("Resolution");
        os << dec(mode.width) << " x " << dec(mode.height) << std::endl;
        os << tab("Pixel format");
        os << RtgFormatEnum::key(mode.format) << std::endl;
        os << tab("Bytes per row");
        os << dec(mode.pitch) << std::endl;
        os << tab("Start offset");
        os << hex(mode.start) << std::endl;
        os << tab("Refresh rate");
        os << flt(mode.refresh) << " Hz" << std::endl;
        os << tab("Interrupt");
        os << bol(irqEnable && !isVirtual() && chip.irqEnabled(), "enabled", "disabled") << std::endl;
    }
}

void
RtgCard::_didReset(bool hard)
{
    if (hard) vram.init(pluggedIn() ? vramSize() : 0);

    // Return to autoconfig state
    state = pluggedIn() ? BoardState::AUTOCONF : BoardState::SHUTUP;
    baseAddr = 0;

    irqEnable = false;
    irqPending = false;
    vblankStart = agnus.clock;
    frameCycles = amiga.sec(1.0) / 60;
    frames = 0;
    setMonitor(false);
    updateDisplay();

    if (pluggedIn()) {

        isVirtual() ? gfx.reset() : chip.reset();
        agnus.scheduleRel<SLOT_RTG>(frameCycles, RTG_VBLANK);

    } else {

        agnus.cancel<SLOT_RTG>();
    }
}

void
RtgCard::_didLoad()
{
    vram.touchAll();
    if (!isVirtual() && pluggedIn()) chip.updateBanks();
    updateDisplay();
}

i64
RtgCard::getOption(Opt option) const
{
    switch (option) {

        case Opt::RTG_CARD: return (i64)config.model;
        case Opt::RTG_VRAM: return (i64)config.vram;

        default:
            fatalError;
    }
}

void
RtgCard::checkOption(Opt opt, i64 value)
{
    switch (opt) {

        case Opt::RTG_CARD:

            if (!isPoweredOff()) {
                throw CoreError(CoreError::OPT_LOCKED);
            }
            if (!RtgCardModelEnum::isValid(value)) {
                throw CoreError(CoreError::OPT_INV_ARG, RtgCardModelEnum::keyList());
            }
            return;

        case Opt::RTG_VRAM:

            if (!isPoweredOff()) {
                throw CoreError(CoreError::OPT_LOCKED);
            }
            if (value != 16 && value != 32 && value != 64 && value != 128 && value != 256) {
                throw CoreError(CoreError::OPT_INV_ARG, "16, 32, 64, 128, 256");
            }
            return;

        default:
            throw CoreError(CoreError::OPT_UNSUPPORTED);
    }
}

void
RtgCard::setOption(Opt option, i64 value)
{
    switch (option) {

        case Opt::RTG_CARD:

            config.model = RtgCardModel(value);
            return;

        case Opt::RTG_VRAM:

            config.vram = isize(value);
            return;

        default:
            fatalError;
    }
}

bool
RtgCard::supported() const
{
    return !isVirtual() || cpu.getAddrMask() == 0xFFFFFFFF;
}

void
RtgCard::updateMemSrcTables()
{
    // Only proceed if this board has been configured
    if (state != BoardState::ACTIVE || baseAddr == 0) return;

    // The virtual card is located outside the 24 bit address space
    if (isVirtual()) return;

    /* Some versions of AROS assign an address range that overlaps with the Fast
     * RAM. In this case, the board that has been configured first wins.
     */
    for (isize i = firstPage(); i <= std::min(lastPage(), isize(0xFF)); i++) {
        if (mem.cpuMemSrc[i] == MemSrc::NONE) mem.cpuMemSrc[i] = MemSrc::ZOR2;
    }
}

RtgCardInfo
RtgCard::cacheInfo() const
{
    RtgCardInfo result;

    result.model = config.model;
    result.mapped = state == BoardState::ACTIVE;
    result.active = monitor;
    result.memAddr = baseAddr;
    result.regAddr = rtgRegisters.getBaseAddr();
    result.vramSize = vram.size();
    result.mode = pluggedIn() ? getMode() : RtgMode();

    return result;
}

void
RtgCard::setMonitor(bool value)
{
    monitor = value;

    /* Denise doesn't draw anything while the card is in use. For this reason, the
     * picture of the card stays until the next native frame has been completed.
     */
    if (value) updateDisplay();
}

void
RtgCard::updateDisplay()
{
    // In run-ahead mode, the primary instance provides the picture
    if (!isRunAheadInstance()) display.setActive(monitor);
}

double
RtgCard::beam() const
{
    auto elapsed = double(agnus.clock - vblankStart) / double(std::max(Cycle(1), frameCycles));
    auto result = (isVirtual() ? gfx.vblankStart() : chip.vblankStart()) + elapsed;
    return result - std::floor(result);
}

/* Register map
 *
 *     $0000 - $0FFF : VGA ports
 *     $1000 - $1FFF : VGA ports with an odd address
 *     $8000 - $FFFF : Switches. The value doesn't matter
 *
 *                     A13 = 1, A0 = 0 : Monitor switch (A12 = 0: card, A12 = 1: native)
 *                     A12 = 1         : Interrupts (A0 = 0: off, A0 = 1: on)
 *
 * Many Amigas can't access bytes at odd addresses in I/O space reliably. For
 * this reason, all ports with an odd address show up at an even address, too.
 */

static u32
portAddr(u32 addr)
{
    return ((addr & 0x1000) ? addr | 1 : addr) & 0xFFF;
}

static bool
isPort(u32 port)
{
    return port >= 0x3B0 && port <= 0x3DF;
}

u8
RtgCard::peekReg8(u32 addr)
{
    auto port = portAddr(addr);
    if ((addr & 0x8000) || !isPort(port)) return 0;

    return chip.readPort(port, CirrusVGA::needsBeam(port) ? beam() : 0, irqPending);
}

u8
RtgCard::spypeekReg8(u32 addr) const
{
    auto port = portAddr(addr);
    return (addr & 0x8000) || !isPort(port) ? 0 : chip.spyPort(port);
}

void
RtgCard::pokeReg8(u32 addr, u8 value)
{
    if (addr & 0x8000) {

        if ((addr & 0x2001) == 0x2000) setMonitor(!(addr & 0x1000));
        if (addr & 0x1000) irqEnable = addr & 1;
        return;
    }

    if (auto port = portAddr(addr); isPort(port)) {

        chip.writePort(port, value);

        // Disabling the interrupt acknowledges it
        if (irqPending && !chip.irqEnabled()) irqPending = false;
    }
}

/* Register board of the virtual card
 *
 *     $0040 - $3FFF : Rom containing the Picasso96 driver
 *     $4000 - $40FF : Command area
 *     $4100 - $4109 : Location and size of the video memory, status
 *     $4200 - $7FFF : List of screen modes
 *
 * Reading the upper word of a long word in the command area executes a command.
 * The lower word completes the result.
 */

u32
RtgCard::execute(u32 command)
{
    if (command == VirtualGfx::SET_SWITCH) {

        auto old = monitor;
        setMonitor(u16(cpu.getD(0)) != 0);
        return old;
    }
    return gfx.execute(command, baseAddr);
}

u16
RtgCard::peekVirtual16(u32 addr)
{
    if (addr >= VirtualGfx::CMD && addr < VirtualGfx::CMD + 4 * VirtualGfx::COMMANDS) {

        if (addr & 2) return LO_WORD(result);
        result = execute((addr - VirtualGfx::CMD) / 4);
        return HI_WORD(result);
    }

    // The status register indicates the vertical blank
    if (addr == VirtualGfx::INFO + 8) return beam() >= gfx.vblankStart();

    return HI_LO(spypeekVirtual8(addr), spypeekVirtual8(addr + 1));
}

u8
RtgCard::spypeekVirtual8(u32 addr) const
{
    if (addr < sizeof(virtualCardRom)) return virtualCardRom[addr];

    if (addr >= VirtualGfx::INFO && addr < VirtualGfx::INFO + 8) {

        bool active = state == BoardState::ACTIVE;
        auto value = !active ? 0 : (addr & 4) ? u32(vram.size()) : baseAddr;
        return u8(value >> 8 * (3 - (addr & 3)));
    }
    if (addr >= VirtualGfx::MODES && addr < 0x8000) {
        return VirtualGfx::peekModes(addr - VirtualGfx::MODES, vram.size());
    }
    return 0;
}

void
RtgCard::serviceEvent()
{
    agnus.id[SLOT_RTG] == RTG_PUBLISH ? publish() : serviceVblankEvent();
}

void
RtgCard::serviceVblankEvent()
{
    vblankStart = agnus.clock;
    frameCycles = Cycle(double(PAL::CLK_FREQUENCY) / refreshRate());
    frames++;

    if (!isVirtual() && chip.irqEnabled()) {

        irqPending = true;
        if (irqEnable) paula.raiseIrq(IrqSource::PORTS);
    }

    publish();
}

void
RtgCard::publish()
{
    auto vblank = vblankStart + frameCycles;

    // In warp mode, most frames can be skipped
    if (monitor && !isRunAheadInstance() && (!emulator.isWarping() || frames % 8 == 0)) {

        if (!display.publish(vram, getMode(), getPalette(), isVirtual() ? gfx.getCursor() : chip.getCursor())) {

            // The GUI is busy. Try again soon instead of delaying the picture by a frame
            if (auto retry = agnus.clock + MSEC(1); retry < vblank) {

                agnus.scheduleAbs<SLOT_RTG>(retry, RTG_PUBLISH);
                return;
            }
        }
    }

    agnus.scheduleAbs<SLOT_RTG>(vblank, RTG_VBLANK);
}


//
// RtgRegisters
//

void
RtgRegisters::_dump(Category category, std::ostream &os) const
{
    ZorroBoard::_dump(category, os);
}

void
RtgRegisters::_didReset(bool hard)
{
    state = pluggedIn() ? BoardState::AUTOCONF : BoardState::SHUTUP;
    baseAddr = 0;
}

bool
RtgRegisters::pluggedIn() const
{
    return rtgCard.pluggedIn();
}

bool
RtgRegisters::supported() const
{
    return rtgCard.supported();
}

u8
RtgRegisters::type() const
{
    return rtgCard.isVirtual() ? (ERT_ZORROII | ERTF_DIAGVALID) : ERT_ZORROII;
}

u8
RtgRegisters::product() const
{
    return rtgCard.isVirtual() ? 0x6A : 12;
}

u16
RtgRegisters::manufacturer() const
{
    return rtgCard.manufacturer();
}

u16
RtgRegisters::initDiagVec() const
{
    return rtgCard.isVirtual() ? 0x40 : 0x0;
}

string
RtgRegisters::vendorName() const
{
    return rtgCard.vendorName();
}

string
RtgRegisters::productName() const
{
    return rtgCard.isVirtual() ? "Virtual graphics card (Driver)" : "Picasso II+ (Registers)";
}

void
RtgRegisters::updateMemSrcTables()
{
    if (state != BoardState::ACTIVE || baseAddr == 0) return;

    auto &src = mem.cpuMemSrc[firstPage() & 0xFF];
    if (src == MemSrc::NONE) src = MemSrc::ZOR2;
}

u8
RtgRegisters::peek8(u32 addr)
{
    if (rtgCard.isVirtual()) return rtgCard.spypeekVirtual8(addr & 0xFFFF);
    return rtgCard.peekReg8(addr & 0xFFFF);
}

u16
RtgRegisters::peek16(u32 addr)
{
    if (rtgCard.isVirtual()) return rtgCard.peekVirtual16(addr & 0xFFFF);

    auto hi = peek8(addr);
    return HI_LO(hi, peek8(addr + 1));
}

u8
RtgRegisters::spypeek8(u32 addr) const
{
    if (rtgCard.isVirtual()) return rtgCard.spypeekVirtual8(addr & 0xFFFF);
    return rtgCard.spypeekReg8(addr & 0xFFFF);
}

u16
RtgRegisters::spypeek16(u32 addr) const
{
    return HI_LO(spypeek8(addr), spypeek8(addr + 1));
}

void
RtgRegisters::poke8(u32 addr, u8 value)
{
    if (!rtgCard.isVirtual()) rtgCard.pokeReg8(addr & 0xFFFF, value);
}

void
RtgRegisters::poke16(u32 addr, u16 value)
{
    poke8(addr, HI_BYTE(value));

    // The switches are triggered by a single access
    if (!(addr & 0x8000)) poke8(addr + 1, LO_BYTE(value));
}


bool
RtgCard::drawThumbnail(Thumbnail &image) const
{
    constexpr isize maxWidth = HPIXELS / 2, maxHeight = VPIXELS;

    auto mode = getMode();
    if (mode.format == RtgFormat::NONE) return false;

    auto palette = getPalette();

    // Keep the aspect ratio
    auto square = double(mode.width) * mode.repeat;
    auto scale = std::min({ 1.0, maxWidth / square, maxHeight / double(mode.height) });
    image.width = std::max(i32(1), i32(square * scale));
    image.height = std::max(i32(1), i32(mode.height * scale));

    auto expand = [](u32 value, isize bits) { return value * 255 / ((1u << bits) - 1); };
    auto rgba = [](u32 r, u32 g, u32 b) { return 0xFF000000 | b << 16 | g << 8 | r; };

    for (isize y = 0; y < image.height; y++) {

        auto line = isize(y * mode.height / image.height);
        auto row = line < mode.split ?
        mode.start + line / mode.repeat * isize(mode.pitch) :
        (line - mode.split) / mode.repeat * isize(mode.pitch);

        for (isize x = 0; x < image.width; x++) {

            auto column = isize(x * mode.width / image.width);
            auto &target = image.screen[y * image.width + x];
            target = 0xFF000000;

            if (row + rtgBytes(mode.format, column + 8) > vram.size()) continue;
            auto *p = vram.ptr() + row;

            switch (mode.format) {

                case RtgFormat::NONE:

                    break;

                case RtgFormat::PLANAR4:
                {
                    isize index = 0;
                    for (isize i = 0; i < 4; i++) {
                        index |= ((p[column / 8 * 4 + i] >> (7 - column % 8)) & 1) << i;
                    }
                    target = palette[index];
                    break;
                }
                case RtgFormat::CLUT8:

                    target = palette[p[column]];
                    break;

                case RtgFormat::RGB15_LE:
                case RtgFormat::RGB16_LE:
                case RtgFormat::RGB15_BE:
                case RtgFormat::RGB16_BE:
                {
                    bool le = mode.format == RtgFormat::RGB15_LE || mode.format == RtgFormat::RGB16_LE;
                    bool hi = mode.format == RtgFormat::RGB16_LE || mode.format == RtgFormat::RGB16_BE;
                    p += 2 * column;
                    u32 v = le ? p[0] | p[1] << 8 : p[1] | p[0] << 8;
                    target = hi ?
                    rgba(expand(v >> 11 & 31, 5), expand(v >> 5 & 63, 6), expand(v & 31, 5)) :
                    rgba(expand(v >> 10 & 31, 5), expand(v >> 5 & 31, 5), expand(v & 31, 5));
                    break;
                }
                case RtgFormat::BGR24:  p += 3 * column; target = rgba(p[2], p[1], p[0]); break;
                case RtgFormat::RGB24:  p += 3 * column; target = rgba(p[0], p[1], p[2]); break;
                case RtgFormat::BGRA32: p += 4 * column; target = rgba(p[2], p[1], p[0]); break;
                case RtgFormat::ARGB32: p += 4 * column; target = rgba(p[1], p[2], p[3]); break;
            }
        }
    }
    return true;
}

}
