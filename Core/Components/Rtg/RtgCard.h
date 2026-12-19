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
#include "utl/wrappers.h"

namespace vamiga {

/* A graphics card (RTG = ReTargetable Graphics)
 *
 * The Picasso II+ consists of two Zorro II boards. The first one provides the
 * video memory and is emulated by this class. The second one provides the
 * registers (see RtgRegisters). Both boards are configured independently by
 * Kickstart.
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

        Opt::RTG_CARD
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

    // Graphics chip
    CirrusVGA chip { CirrusVGA::GD5428, vram };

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
        }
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
        << baseAddr
        << state
        << monitor
        << irqEnable
        << irqPending
        << vblankStart
        << frameCycles
        << frames;

        if (config.model != RtgCardModel::NONE) {

            worker << vram.data;
            chip.serialize(worker);
        }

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
    virtual isize pages() const override         { return 0x20; }
    virtual u8 type() const override             { return ERT_ZORROII | ERTF_CHAINEDCONFIG; }
    virtual u8 product() const override          { return 11; }
    virtual u8 flags() const override            { return 0x00; }
    virtual u16 manufacturer() const override    { return 2167; }
    virtual u32 serialNumber() const override    { return 0x00100000; }
    virtual u16 initDiagVec() const override     { return 0x0; }
    virtual string vendorName() const override   { return "Village Tronic"; }
    virtual string productName() const override  { return "Picasso II+ (Memory)"; }
    virtual string revisionName() const override { return "1.0"; }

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

    // Draws a reduced picture. Returns false if the card doesn't show anything
    bool drawThumbnail(struct Thumbnail &image) const;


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
 * monitor switch, and the interrupt switch.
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
    virtual u8 type() const override             { return ERT_ZORROII; }
    virtual u8 product() const override          { return 12; }
    virtual u8 flags() const override            { return 0x00; }
    virtual u16 manufacturer() const override    { return 2167; }
    virtual u32 serialNumber() const override    { return 0x00100000; }
    virtual u16 initDiagVec() const override     { return 0x0; }
    virtual string vendorName() const override   { return "Village Tronic"; }
    virtual string productName() const override  { return "Picasso II+ (Registers)"; }
    virtual string revisionName() const override { return "1.0"; }

private:

    void updateMemSrcTables() override;

    u8 peek8(u32 addr) override;
    u16 peek16(u32 addr) override;
    u8 spypeek8(u32 addr) const override;
    u16 spypeek16(u32 addr) const override;
    void poke8(u32 addr, u8 value) override;
    void poke16(u32 addr, u16 value) override;
};

}
