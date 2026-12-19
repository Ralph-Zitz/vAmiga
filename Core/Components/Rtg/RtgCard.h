// -----------------------------------------------------------------------------
// This file is part of vAmiga
//
// Copyright (C) Dirk W. Hoffmann. www.dirkwhoffmann.de
// Licensed under the Mozilla Public License v2
//
// See https://mozilla.org/MPL/2.0 for license information
// -----------------------------------------------------------------------------

#pragma once

#include "ZorroBoard.h"
#include "CirrusVGA.h"
#include "RtgDisplay.h"
#include "VirtualGfx.h"
#include "utl/wrappers.h"

namespace vamiga {

/* A graphics card (RTG = ReTargetable Graphics)
 *
 * The Picasso II+ consists of two Zorro II boards. The first one provides the
 * video memory and is emulated by this class. The second one provides the
 * registers (see RtgRegisters). Both boards are configured independently by
 * Kickstart.
 *
 * The virtual card is made up of two boards, too. The first one is a Zorro III
 * board which solely consists of video memory. The second one contains a Rom
 * with a Picasso96 driver that forwards all requests to class VirtualGfx.
 *
 * The card contains a monitor switch. If it is turned on, the card drives the
 * monitor. Otherwise, the monitor displays the native video signal.
 */
class RtgCard final : public ZorroBoard {

    Descriptions descriptions = {{

        .type           = Class::RtgCard,
        .name           = "RtgCard",
        .description    = "Graphics Card",
        .shell          = "rtg"
    }};

    Options options = {

        Opt::RTG_CARD,
        Opt::RTG_VRAM
    };

    // Current configuration
    RtgCardConfig config = {};

public:

    // Result of the latest inspection
    utl::Backed<RtgCardInfo> info;

    // Hands the picture over to the GUI
    RtgDisplay display;

private:

    // Video memory
    VideoMemory vram;

    // Graphics chip of the Picasso II+
    CirrusVGA chip { CirrusVGA::GD5428, vram };

    // Graphics chip of the virtual card
    VirtualGfx gfx { mem, cpu, vram };

    // Result of the latest command sent to the virtual card
    u32 result = 0;

    // Monitor switch
    bool monitor = false;

    // Interrupt logic
    bool irqEnable = false;
    bool irqPending = false;

    // Start of the latest vertical blank and duration of the current frame
    Cycle vblankStart = 0;
    Cycle frameCycles = 0;

    // Frame counter
    i64 frames = 0;


    //
    // Constructing
    //

public:

    RtgCard(Amiga& ref);

    RtgCard& operator= (const RtgCard& other) {

        CLONE(config)
        CLONE(baseAddr)
        CLONE(state)
        if (config.model != RtgCardModel::NONE) {

            CLONE(vram)
            CLONE(chip)
            CLONE(gfx)
        }
        CLONE(result)
        CLONE(monitor)
        CLONE(irqEnable)
        CLONE(irqPending)
        CLONE(vblankStart)
        CLONE(frameCycles)
        CLONE(frames)

        return *this;
    }


    //
    // Methods from CoreObject
    //

private:

    void _dump(Category category, std::ostream &os) const override;


    //
    // Methods from CoreComponent
    //

private:

    template <class T>
    void serialize(T& worker)
    {
        // The state is initialized in _didReset()
        if (isResetter(worker)) return;

        worker

        << config.model
        << config.vram
        << baseAddr
        << state
        << monitor
        << irqEnable
        << irqPending
        << vblankStart
        << frameCycles
        << frames;

        if (config.model != RtgCardModel::NONE) {

            vram.serialize(worker);
            chip.serialize(worker);
            gfx.serialize(worker);
        }
        worker << result;

    } SERIALIZERS(serialize);

    void _didReset(bool hard) override;
    void _didLoad() override;

public:

    const Descriptions &getDescriptions() const override { return descriptions; }


    //
    // Methods from Configurable
    //

public:

    const RtgCardConfig &getConfig() const { return config; }
    const Options &getOptions() const override { return options; }
    i64 getOption(Opt option) const override;
    void checkOption(Opt opt, i64 value) override;
    void setOption(Opt option, i64 value) override;


    //
    // Methods from ZorroBoard
    //

public:

    virtual bool pluggedIn() const override      { return config.model != RtgCardModel::NONE; }
    virtual isize pages() const override         { return vramSize() / KB(64); }
    virtual u8 type() const override             { return isVirtual() ? ERT_ZORROIII : (ERT_ZORROII | ERTF_CHAINEDCONFIG); }
    virtual u8 product() const override          { return isVirtual() ? 0x69 : 11; }
    virtual u8 flags() const override            { return 0x00; }
    virtual u16 manufacturer() const override    { return isVirtual() ? 0x07B9 : 2167; }
    virtual u32 serialNumber() const override    { return 0x00100000; }
    virtual u16 initDiagVec() const override     { return 0x0; }
    virtual string vendorName() const override   { return isVirtual() ? "VAMIGA" : "Village Tronic"; }
    virtual string productName() const override  { return isVirtual() ? "Virtual graphics card (Memory)" : "Picasso II+ (Memory)"; }
    virtual string revisionName() const override { return "1.0"; }

    // The virtual card only requires a CPU with a 32 bit address bus
    bool supported() const override;

private:

    void updateMemSrcTables() override;

    u8 peek8(u32 addr) override                  { return chip.peek8(addr - baseAddr); }
    u16 peek16(u32 addr) override                { return chip.peek16(addr - baseAddr); }
    u8 spypeek8(u32 addr) const override         { return chip.spypeek8(addr - baseAddr); }
    u16 spypeek16(u32 addr) const override       { return HI_LO(spypeek8(addr), spypeek8(addr + 1)); }
    void poke8(u32 addr, u8 value) override      { chip.poke8(addr - baseAddr, value); }
    void poke16(u32 addr, u16 value) override    { chip.poke16(addr - baseAddr, value); }


    //
    // Analyzing
    //

public:

    RtgCardInfo cacheInfo() const;

    // Checks whether the card drives the monitor
    bool isActive() const { return monitor; }

    // Checks whether the virtual card is in use
    bool isVirtual() const { return config.model == RtgCardModel::VIRTUAL; }

    // Returns the size of the video memory of the selected card
    isize vramSize() const { return isVirtual() ? MB(config.vram) : MB(2); }

    // Draws a reduced picture. Returns false if the card doesn't show anything
    bool drawThumbnail(struct Thumbnail &image) const;


private:

    // Reads the state of the graphics chip
    RtgMode getMode() const { return isVirtual() ? gfx.getMode() : chip.getMode(); }
    std::array<u32, 256> getPalette() const { return isVirtual() ? gfx.getPalette() : chip.getPalette(); }
    double refreshRate() const { return isVirtual() ? gfx.refreshRate() : chip.refreshRate(); }


    //
    // Accessing the video memory of the virtual card (called by Memory)
    //

public:

    bool mappedInVram(u32 addr) const
    {
        return addr - baseAddr < u32(vram.size()) && state == BoardState::ACTIVE && isVirtual();
    }

    // The caller has checked the address of the first byte
    u8 readVram8(u32 addr) const { return vram.ptr()[addr - baseAddr]; }
    u16 readVram16(u32 addr) const { return fits(addr, 2) ? R16BE(vram.ptr() + (addr - baseAddr)) : 0; }
    u32 readVram32(u32 addr) const { return fits(addr, 4) ? R32BE(vram.ptr() + (addr - baseAddr)) : 0; }
    void writeVram8(u32 addr, u8 value)
    {
        vram.ptr()[addr - baseAddr] = value; vram.touch(addr - baseAddr);
    }
    void writeVram16(u32 addr, u16 value)
    {
        if (fits(addr, 2)) { W16BE(vram.ptr() + (addr - baseAddr), value); vram.touch(addr - baseAddr, 2); }
    }
    void writeVram32(u32 addr, u32 value)
    {
        if (fits(addr, 4)) { W32BE(vram.ptr() + (addr - baseAddr), value); vram.touch(addr - baseAddr, 4); }
    }

private:

    bool fits(u32 addr, isize bytes) const { return isize(addr - baseAddr) + bytes <= vram.size(); }


    //
    // Accessing the register board of the virtual card
    //

public:

    // Reading from the command area executes a command
    u16 peekVirtual16(u32 addr);
    u8 spypeekVirtual8(u32 addr) const;

private:

    u32 execute(u32 command);


    //
    // Accessing registers (called by the register board)
    //

public:

    u8 peekReg8(u32 addr);
    u8 spypeekReg8(u32 addr) const;
    void pokeReg8(u32 addr, u8 value);

private:

    void setMonitor(bool value);

    // Tells the GUI which picture to show
    void updateDisplay();

    // Returns the position of the electron beam (0 = top, 1 = end of frame)
    double beam() const;


    //
    // Serving events
    //

public:

    void serviceEvent();

    // Called by Denise when a native frame has been completed
    void nativeFrameReady() { updateDisplay(); }

private:

    // Called at the beginning of each vertical blank
    void serviceVblankEvent();

    // Hands the picture over to the GUI and schedules the next event
    void publish();
};


/* Register board of a graphics card
 *
 * The board is located in the Zorro II I/O area. It provides the VGA ports, the
 * monitor switch, and the interrupt switch. In case of the virtual card, it
 * provides the driver and the command area.
 */
class RtgRegisters final : public ZorroBoard {

public:

    using ZorroBoard::ZorroBoard;

    RtgRegisters& operator= (const RtgRegisters& other) {

        CLONE(baseAddr)
        CLONE(state)

        return *this;
    }


    //
    // Methods from CoreObject
    //

private:

    void _dump(Category category, std::ostream &os) const override;


    //
    // Methods from CoreComponent
    //

private:

    template <class T>
    void serialize(T& worker)
    {
        if (isResetter(worker)) return;

        worker

        << baseAddr
        << state;

    } SERIALIZERS(serialize);

    void _didReset(bool hard) override;

public:

    const Options &getOptions() const override { return options; }


    //
    // Methods from ZorroBoard
    //

public:

    virtual bool pluggedIn() const override;
    virtual isize pages() const override         { return 1; }
    virtual u8 type() const override;
    virtual u8 product() const override;
    virtual u8 flags() const override            { return 0x00; }
    virtual u16 manufacturer() const override;
    virtual u32 serialNumber() const override    { return 0x00100000; }
    virtual u16 initDiagVec() const override;
    virtual string vendorName() const override;
    virtual string productName() const override;
    virtual string revisionName() const override { return "1.0"; }

private:

    bool supported() const override;
    void updateMemSrcTables() override;

    u8 peek8(u32 addr) override;
    u16 peek16(u32 addr) override;
    u8 spypeek8(u32 addr) const override;
    u16 spypeek16(u32 addr) const override;
    void poke8(u32 addr, u8 value) override;
    void poke16(u32 addr, u16 value) override;
};

}
