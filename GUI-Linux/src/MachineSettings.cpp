// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

// Saving, reverting, and describing the configuration

#include "Machine.h"
#include "MachineSupport.h"
#include "Preferences.h"
#include <algorithm>
#include <map>

using namespace vamiga;

// An option, together with the components it applies to
struct PageOption {
    Opt option;
    std::vector<isize> ids;
};

static const std::vector<PageOption> &
pageOptions(const QString &page)
{
    static const std::vector<isize> ports { 0, 1 }, drives { 0, 1, 2, 3 };
    static const std::map<QString, std::vector<PageOption>> pages = {

        { "hardware", {
            { Opt::AMIGA_VIDEO_FORMAT, {} }, { Opt::CPU_REVISION, {} }, { Opt::CPU_COPROCESSOR, {} },
            { Opt::CPU_OVERCLOCKING, {} }, { Opt::AGNUS_REVISION, {} }, { Opt::DENISE_REVISION, {} },
            { Opt::CIA_REVISION, ports }, { Opt::MOBO_MODEL, {} }, { Opt::RTC_MODEL, {} },
            { Opt::RTG_CARD, {} }, { Opt::RTG_VRAM, {} } } },

        { "memory", {
            { Opt::MEM_CHIP_RAM, {} }, { Opt::MEM_SLOW_RAM, {} }, { Opt::MEM_FAST_RAM, {} },
            { Opt::MEM_MOBO_RAM, {} }, { Opt::MEM_Z3_RAM, {} }, { Opt::MEM_RAM_INIT_PATTERN, {} },
            { Opt::MEM_UNMAPPING_TYPE, {} } } },

        { "roms", { { Opt::MEM_EXT_START, {} } } },

        { "peripherals", {
            { Opt::DRIVE_CONNECT, drives }, { Opt::DRIVE_TYPE, drives }, { Opt::DRIVE_RPM, drives },
            { Opt::HDC_CONNECT, drives }, { Opt::HDR_TYPE, drives }, { Opt::HDR_WRITE_THROUGH, drives },
            { Opt::SER_DEVICE, {} }, { Opt::SRV_PORT, { isize(ServerType::SER) } },
            { Opt::JOY_AUTOFIRE, ports }, { Opt::JOY_AUTOFIRE_BURSTS, ports },
            { Opt::JOY_AUTOFIRE_BULLETS, ports }, { Opt::JOY_AUTOFIRE_DELAY, ports } } },

        { "performance", {
            { Opt::AMIGA_WARP_MODE, {} }, { Opt::AMIGA_WARP_BOOT, {} }, { Opt::AMIGA_VSYNC, {} },
            { Opt::AMIGA_SPEED_BOOST, {} }, { Opt::AMIGA_RUN_AHEAD, {} }, { Opt::CIA_IDLE_SLEEP, ports },
            { Opt::DENISE_FRAME_SKIPPING, {} }, { Opt::AUD_FASTPATH, {} } } },

        { "compatibility", {
            { Opt::DENISE_CLX_SPR_SPR, {} }, { Opt::DENISE_CLX_SPR_PLF, {} }, { Opt::DENISE_CLX_PLF_PLF, {} },
            { Opt::BLITTER_ACCURACY, {} }, { Opt::CIA_TODBUG, ports }, { Opt::CIA_ECLOCK_SYNCING, ports },
            { Opt::AGNUS_PTR_DROPS, {} }, { Opt::MEM_SLOW_RAM_DELAY, {} }, { Opt::MEM_SLOW_RAM_MIRROR, {} },
            { Opt::DC_SPEED, {} }, { Opt::DC_LOCK_DSKSYNC, {} }, { Opt::DC_AUTO_DSKSYNC, {} },
            { Opt::DRIVE_MECHANICS, drives }, { Opt::KBD_ACCURACY, {} } } },

        { "audio", {
            { Opt::AUD_VOL0, {} }, { Opt::AUD_VOL1, {} }, { Opt::AUD_VOL2, {} }, { Opt::AUD_VOL3, {} },
            { Opt::AUD_PAN0, {} }, { Opt::AUD_PAN1, {} }, { Opt::AUD_PAN2, {} }, { Opt::AUD_PAN3, {} },
            { Opt::AUD_VOLL, {} }, { Opt::AUD_VOLR, {} }, { Opt::AUD_SAMPLING_METHOD, {} }, { Opt::AUD_ASR, {} },
            { Opt::AUD_BUFFER_SIZE, {} }, { Opt::AUD_FILTER_TYPE, {} },
            { Opt::DRIVE_PAN, drives }, { Opt::HDR_PAN, drives },
            { Opt::DRIVE_STEP_VOLUME, drives }, { Opt::DRIVE_POLL_VOLUME, drives },
            { Opt::DRIVE_INSERT_VOLUME, drives }, { Opt::DRIVE_EJECT_VOLUME, drives },
            { Opt::HDR_STEP_VOLUME, drives } } },

        { "geometry", {
            { Opt::MON_CENTER, {} }, { Opt::MON_HCENTER, {} }, { Opt::MON_VCENTER, {} },
            { Opt::MON_ZOOM, {} }, { Opt::MON_HZOOM, {} }, { Opt::MON_VZOOM, {} } } },

        { "look", {
            { Opt::MON_PALETTE, {} }, { Opt::MON_BRIGHTNESS, {} }, { Opt::MON_CONTRAST, {} }, { Opt::MON_SATURATION, {} },
            { Opt::MON_ENHANCER, {} }, { Opt::MON_UPSCALER, {} }, { Opt::MON_BLUR, {} }, { Opt::MON_BLUR_RADIUS, {} },
            { Opt::MON_BLOOM, {} }, { Opt::MON_BLOOM_RADIUS, {} }, { Opt::MON_BLOOM_BRIGHTNESS, {} },
            { Opt::MON_BLOOM_WEIGHT, {} }, { Opt::MON_DOTMASK, {} }, { Opt::MON_DOTMASK_BRIGHTNESS, {} },
            { Opt::MON_SCANLINES, {} }, { Opt::MON_SCANLINE_BRIGHTNESS, {} }, { Opt::MON_SCANLINE_WEIGHT, {} },
            { Opt::MON_DISALIGNMENT, {} }, { Opt::MON_DISALIGNMENT_H, {} }, { Opt::MON_DISALIGNMENT_V, {} },
            { Opt::MON_FLICKER_FIXER, {} }, { Opt::MON_FLICKER_JITTER, {} } } },

        { "server", {
            { Opt::SRV_ENABLE, { 0, 1, 2, 3, 4 } }, { Opt::SRV_PORT, { 0, 1, 2, 3, 4 } } } }
    };
    static const std::vector<PageOption> none;
    static const auto video = [] {
        auto result = pages.at("geometry");
        const auto &look = pages.at("look");
        result.insert(result.end(), look.begin(), look.end());
        return result;
    }();

    if (page == "video") return video;
    if (page == "summary") {
        static const auto all = [] {
            std::vector<PageOption> result;
            for (const auto &[name, options] : pages) result.insert(result.end(), options.begin(), options.end());
            return result;
        }();
        return all;
    }
    const auto it = pages.find(page);
    return it == pages.end() ? none : it->second;
}

static const std::vector<std::pair<QString, ModelPreset>> models = {
    { "Amiga 500", ModelPreset::A500 }, { "Amiga 1000", ModelPreset::A1000 }, { "Amiga 2000", ModelPreset::A2000 },
    { "Amiga 500+", ModelPreset::A500P }, { "Amiga 600", ModelPreset::A600 }, { "Amiga 1200", ModelPreset::A1200 },
    { "Amiga 3000", ModelPreset::A3000 }, { "Amiga 4000", ModelPreset::A4000 }
};
static const std::vector<std::pair<QString, MonitorPreset>> monitors = {
    { "TFT", MonitorPreset::TFT }, { "CRT", MonitorPreset::CRT }
};
static const std::vector<std::pair<QString, ProfilePreset>> profiles = {
    { "Default", ProfilePreset::DEFAULT }, { "Gaming", ProfilePreset::GAMING }, { "Productivity", ProfilePreset::PRODUCTIVITY }
};

// Returns the options that a named preset of a page changes
static OptionList
presetChanges(const QString &page, const QString &preset)
{
    if (page == "hardware" || page == "memory") {

        // Use that part of the model description that belongs to the page
        OptionList result;
        for (const auto &[name, model] : models) {
            if (name != preset) continue;
            for (const auto &entry : VAmiga::presetOptions(model)) {
                const auto &options = pageOptions(page);
                const bool wanted = std::any_of(options.begin(), options.end(),
                                                [&](const PageOption &o) { return o.option == entry.option; });
                if (wanted && entry.option != Opt::AMIGA_VIDEO_FORMAT) result.push_back(entry);
            }
        }
        return result;
    }
    static const std::map<std::pair<QString, QString>, OptionList> changes = {

        { { "compatibility", "High Accuracy" }, {
            { Opt::DENISE_CLX_SPR_PLF, 1 }, { Opt::DENISE_CLX_SPR_SPR, 1 }, { Opt::DENISE_CLX_PLF_PLF, 1 } } },
        { { "compatibility", "High Performance" }, {
            { Opt::BLITTER_ACCURACY, 0 }, { Opt::DC_SPEED, -1 }, { Opt::DRIVE_MECHANICS, 0, 0 }, { Opt::DRIVE_MECHANICS, 0, 1 },
            { Opt::DRIVE_MECHANICS, 0, 2 }, { Opt::DRIVE_MECHANICS, 0, 3 }, { Opt::KBD_ACCURACY, 0 },
            { Opt::CIA_ECLOCK_SYNCING, 0, 0 }, { Opt::CIA_ECLOCK_SYNCING, 0, 1 } } },
        { { "audio", "Stereo" }, {
            { Opt::AUD_PAN0, 100 }, { Opt::AUD_PAN1, 300 }, { Opt::AUD_PAN2, 300 }, { Opt::AUD_PAN3, 100 } } },
        { { "audio", "Mono" }, {
            { Opt::AUD_PAN0, 0 }, { Opt::AUD_PAN1, 0 }, { Opt::AUD_PAN2, 0 }, { Opt::AUD_PAN3, 0 } } },
        { { "video", "Monitor: ViewSonic VP191b" }, {
            { Opt::MON_ZOOM, 0 }, { Opt::MON_HZOOM, 676 }, { Opt::MON_VZOOM, 32 },
            { Opt::MON_CENTER, 0 }, { Opt::MON_HCENTER, 398 }, { Opt::MON_VCENTER, 1000 } } },
        { { "video", "Look: CRT" }, {
            { Opt::MON_BLUR_RADIUS, 330 }, { Opt::MON_BLOOM, 1 }, { Opt::MON_DOTMASK, 1 }, { Opt::MON_SCANLINES, 2 } } }
    };
    const auto it = changes.find({ page, preset });
    return it == changes.end() ? OptionList() : it->second;
}

QStringList
Machine::presets(const QString &page) const
{
    QStringList result { "Standard Settings" };
    if (page == "hardware" || page == "memory") for (const auto &[name, model] : models) result.append(name);
    if (page == "compatibility") result << "High Accuracy" << "High Performance";
    if (page == "audio") result << "Stereo" << "Mono";
    if (page == "video") result << "Monitor: Standard" << "Monitor: ViewSonic VP191b" << "Look: TFT" << "Look: CRT";
    return result;
}

//
// MIDI
//

QStringList
Machine::midiDevices(bool output) const
{
    QStringList result;
    for (const auto &name : vamiga::SerialPortAPI::midiDevices(output)) result.append(QString::fromStdString(name));
    return result;
}

int
Machine::midiDevice(bool output) const
{
    const auto &name = midiNames[output];
    const auto devices = midiDevices(output);
    if (name.isEmpty()) return devices.isEmpty() ? -1 : 0;
    return int(devices.indexOf(name));
}

void
Machine::setMidiDevice(bool output, int index)
{
    midiNames[output] = midiDevices(output).value(index, "-");
    connectMidi();
}

// The core addresses devices by number, which changes if devices come and go
void
Machine::connectMidi()
{
    if (SerialPortDevice(emu->get(Opt::SER_DEVICE)) != SerialPortDevice::MIDI) return;

    attempt(tr("The MIDI device cannot be used"), [&] {
        emu->serialPort.connectMidi(midiDevice(true), midiDevice(false));
    });
}

void
Machine::savePage(const QString &page)
{
    attempt(tr("The settings could not be saved"), [&] {

        for (const auto &[option, ids] : pageOptions(page)) {
            if (ids.empty()) VAmiga::defaults.set(option, emu->get(option));
            for (const auto id : ids) VAmiga::defaults.set(option, emu->get(option, id), { id });
        }
    });
    auto &prefs = Preferences::instance();
    if (page == "peripherals" || page == "summary") {
        prefs.set("Peripherals.GameDevice1", gameDevices[0]);
        prefs.set("Peripherals.GameDevice2", gameDevices[1]);
        prefs.set("Peripherals.MidiIn", midiNames[0]);
        prefs.set("Peripherals.MidiOut", midiNames[1]);
    }
    prefs.save();
}

void
Machine::revertPage(const QString &page, const QString &preset)
{
    QString scope = page;
    if (page == "video" && preset.startsWith("Monitor:")) scope = "geometry";
    if (page == "video" && preset.startsWith("Look:")) scope = "look";

    // Go on if an option is locked, but report it
    QString error;
    const auto set = [&](Opt option, i64 value, isize id) {
        try {
            if (id < 0) emu->set(option, value); else emu->set(option, value, id);
        } catch (const std::exception &e) {
            if (error.isEmpty()) error = QString::fromUtf8(e.what());
        }
    };
    for (const auto &[option, ids] : pageOptions(scope)) {
        if (ids.empty()) set(option, VAmiga::defaults.getFallback(option), -1);
        for (const auto id : ids) set(option, VAmiga::defaults.getFallback(option, id), id);
    }
    for (const auto &entry : presetChanges(page, preset)) set(entry.option, entry.value, entry.id);

    if (page == "peripherals") {
        setGameDevice(0, 0);
        setGameDevice(1, -1);
    }
    updateTextureRect();
    Q_EMIT optionsChanged();
    updateDrives();
    if (!error.isEmpty()) Q_EMIT failed(tr("Some settings could not be changed"), error);
}

void
Machine::applyPreset(const QString &kind, const QString &name)
{
    const auto find = [&](const auto &list, const auto &fn) {
        for (const auto &[title, preset] : list) if (title == name) fn(preset);
    };
    attempt(tr("The preset could not be applied"), [&] {

        // A preset must not change the video format chosen by the user
        const auto video = emu->get(Opt::AMIGA_VIDEO_FORMAT);
        if (kind == "model") find(models, [&](ModelPreset p) { emu->set(p); emu->set(Opt::AMIGA_VIDEO_FORMAT, video); });
        if (kind == "monitor") find(monitors, [&](MonitorPreset p) { emu->set(p); });
        if (kind == "profile") find(profiles, [&](ProfilePreset p) { emu->set(p); });
    });
    updateTextureRect();
    Q_EMIT optionsChanged();
    updateDrives();
}

void
Machine::factoryReset()
{
    powerOff();
    Preferences::instance().factoryReset();
    revertPage("summary");
    setGameDevice(0, 0);
    setGameDevice(1, -1);
}

//
// Describing the machine in words (like SummarySettings.swift in the macOS app)
//

QString
Machine::currentPreset(const QString &kind) const
{
    const auto matches = [&](const OptionList &options) {
        return std::all_of(options.begin(), options.end(), [&](const OptionValue &entry) {
            if (entry.option == Opt::AMIGA_VIDEO_FORMAT) return true;
            const auto value = entry.id < 0 ? emu->get(entry.option) : emu->get(entry.option, entry.id);
            return value == entry.value;
        });
    };
    const auto find = [&](const auto &list) -> QString {
        for (const auto &[name, preset] : list) if (matches(VAmiga::presetOptions(preset))) return name;
        return {};
    };
    return kind == "model" ? find(models) : kind == "monitor" ? find(monitors) : find(profiles);
}

static QString
enumerate(const QStringList &items)
{
    if (items.size() < 2) return items.join("");
    return items.mid(0, items.size() - 1).join(", ") + " and " + items.last();
}

static QString
memorySize(i64 kb)
{
    return kb >= 1024 && kb % 1024 == 0 ? QString("%1 MB").arg(kb / 1024) : QString("%1 KB").arg(kb);
}

static QString
counted(int number, const QString &what)
{
    static const char *words[] = { "No", "One", "Two", "Three", "Four" };
    return QString("%1 %2%3").arg(words[std::clamp(number, 0, 4)], what, number == 1 ? "" : "s");
}

QStringList
Machine::describeModel(QSet<int> &warnings) const
{
    const auto value = [&](Opt opt, isize id = -1) { return id < 0 ? emu->get(opt) : emu->get(opt, id); };
    static const char *cpus[] = { "68000", "68010", "68EC020", "68020", "68EC030", "68030", "68EC040", "68LC040", "68040" };
    QStringList result;

    const bool pal = value(Opt::AMIGA_VIDEO_FORMAT) == i64(TV::PAL);
    const double mhz = (pal ? 7.09379 : 7.15909) * double(std::max<i64>(1, value(Opt::CPU_OVERCLOCKING)));
    result << QString("Motorola %1 CPU at %2 MHz").arg(cpus[std::clamp<i64>(value(Opt::CPU_REVISION), 0, 8)]).arg(qRound(mhz));

    if (hasRom()) {
        result << romTitle();
    } else {
        warnings.insert(int(result.size()));
        result << "No Kickstart ROM installed";
    }

    const auto agnus = AgnusRevision(value(Opt::AGNUS_REVISION));
    const auto denise = DeniseRev(value(Opt::DENISE_REVISION));
    const bool ecsAgnus = agnus == AgnusRevision::ECS_1MB || agnus == AgnusRevision::ECS_2MB;
    if (agnus == AgnusRevision::AGA || denise == DeniseRev::AGA) {
        result << "AGA chip set";
    } else {
        result << QString("%1 Agnus with %2 Denise").arg(ecsAgnus ? "ECS" : "OCS", denise == DeniseRev::ECS ? "ECS" : "OCS");
    }

    result << memorySize(value(Opt::MEM_CHIP_RAM)) + " Chip RAM";
    for (const auto &[opt, name] : { std::pair(Opt::MEM_SLOW_RAM, "Slow RAM"), { Opt::MEM_FAST_RAM, "Fast RAM" },
                                     { Opt::MEM_MOBO_RAM, "Motherboard RAM" } }) {
        if (value(opt) > 0) result << QString("%1 %2").arg(memorySize(value(opt)), name);
    }
    if (value(Opt::MEM_Z3_RAM) > 0) {
        const bool problem = !z3RamProblem().isEmpty();
        if (problem) warnings.insert(int(result.size()));
        result << QString("%1 %2").arg(memorySize(value(Opt::MEM_Z3_RAM)), z3RamName()) + (problem ? " (not usable)" : "");
    }
    if (const auto card = RtgCardModel(value(Opt::RTG_CARD)); card != RtgCardModel::NONE) {
        const bool problem = !cardProblem().isEmpty();
        if (problem) warnings.insert(int(result.size()));
        if (card == RtgCardModel::PICASSO2P) {
            result << (problem ? "Picasso II+ graphics card (no room, reduce Fast RAM to 4 MB)" : "Picasso II+ graphics card");
        } else {
            result << QString("Virtual graphics card, %1 MB").arg(value(Opt::RTG_VRAM)) + (problem ? " (needs a 68020 or better)" : "");
        }
    }

    for (const auto &[type, name] : { std::pair(FloppyDriveType::DD_35, "3.5″ floppy drive"),
                                      { FloppyDriveType::HD_35, "3.5″ HD floppy drive" },
                                      { FloppyDriveType::DD_525, "5.25″ floppy drive" } }) {
        int count = 0;
        for (int i = 0; i < 4; i++) {
            count += value(Opt::DRIVE_CONNECT, i) != 0 && FloppyDriveType(value(Opt::DRIVE_TYPE, i)) == type;
        }
        if (count) result << counted(count, name);
    }
    int hds = 0;
    for (int i = 0; i < 4; i++) hds += value(Opt::HDC_CONNECT, i) != 0;
    if (hds) result << counted(hds, "hard drive");

    result << (pal ? "PAL video (50 Hz)" : "NTSC video (60 Hz)");
    if (value(Opt::MON_FLICKER_FIXER)) result << "Flicker fixer";
    return result;
}

// Checks for a processor with an address bus of 24 bits
static bool
hasNarrowBus(i64 revision)
{
    const auto cpu = CPURev(revision);
    return cpu == CPURev::M68000 || cpu == CPURev::M68010 || cpu == CPURev::M68EC020;
}

// An A1200 has no Zorro slots. Its additional RAM represents an accelerator card.
QString
Machine::z3RamName() const
{
    const bool a1200 = MotherboardModel(emu->get(Opt::MOBO_MODEL)) == MotherboardModel::A1200;
    return a1200 ? "Accelerator RAM" : "Zorro III RAM";
}

// Explains why the Amiga can't make use of the Zorro III RAM
QString
Machine::z3RamProblem() const
{
    if (emu->get(Opt::MEM_Z3_RAM) == 0) return {};

    const auto model = MotherboardModel(emu->get(Opt::MOBO_MODEL));
    if (model != MotherboardModel::A1200 && model != MotherboardModel::A3000 && model != MotherboardModel::A4000) {
        return "This Amiga can't use the RAM. It needs an A1200, A3000 or A4000.";
    }
    if (hasNarrowBus(emu->get(Opt::CPU_REVISION))) {
        return "The processor can't reach the RAM. It needs a 68020 or better. The 68EC020 doesn't suffice.";
    }
    return {};
}

// Explains why the Amiga can't make use of the selected graphics card
QString
Machine::cardProblem() const
{
    const auto card = RtgCardModel(emu->get(Opt::RTG_CARD));

    // The card and the Fast RAM have to share the address space of Zorro II
    if (card == RtgCardModel::PICASSO2P && emu->get(Opt::MEM_FAST_RAM) > 4096) {
        return "There is no room for the card. It shares an address range with Fast RAM, which must not exceed 4 MB.";
    }
    // The video memory is located outside the 24 bit address space
    if (card == RtgCardModel::VIRTUAL && hasNarrowBus(emu->get(Opt::CPU_REVISION))) {
        return "The processor can't reach the card. It needs a 68020 or better. The 68EC020 doesn't suffice.";
    }
    return {};
}

QStringList
Machine::describeMonitor() const
{
    const auto value = [&](Opt opt) { return emu->get(opt); };
    QStringList result, effects;

    if (value(Opt::MON_SCANLINES)) effects << "scanlines";
    if (value(Opt::MON_DOTMASK)) effects << "dot mask";
    if (value(Opt::MON_BLOOM)) effects << "bloom";
    result << (effects.isEmpty() ? QString("Flat-panel picture") : "CRT look with " + enumerate(effects));

    switch (Palette(value(Opt::MON_PALETTE))) {
        case Palette::RGB:         result << "RGB colors"; break;
        case Palette::BLACK_WHITE: result << "Black-and-white picture"; break;
        case Palette::PAPER_WHITE: result << "Paper-white picture"; break;
        case Palette::GREEN:       result << "Green monochrome picture"; break;
        case Palette::AMBER:       result << "Amber monochrome picture"; break;
        case Palette::SEPIA:       result << "Sepia picture"; break;
        default:                   result << "Composite colors"; break;
    }
    switch (value(Opt::MON_UPSCALER)) {
        case 1:  result << "EPX upscaler (2×)"; break;
        case 2:  result << "xBR upscaler (4×)"; break;
        default: result << (value(Opt::MON_BLUR) && value(Opt::MON_BLUR_RADIUS) > 0 ? "Soft pixels" : "Sharp pixels");
    }
    return result;
}

QStringList
Machine::describeProfile() const
{
    const auto value = [&](Opt opt, isize id = -1) { return id < 0 ? emu->get(opt) : emu->get(opt, id); };
    QStringList result, warp, timing, accuracy;

    if (value(Opt::AMIGA_WARP_BOOT) > 0) warp << QString("%1-second warp boot").arg(value(Opt::AMIGA_WARP_BOOT));
    if (Warp(warpMode()) == Warp::AUTO) warp << "warp during disk access";
    if (Warp(warpMode()) == Warp::ALWAYS) warp << "permanent warp";
    QString text = warp.isEmpty() ? QString("No warp mode") : enumerate(warp);
    text[0] = text[0].toUpper();
    result << text;

    if (value(Opt::AMIGA_RUN_AHEAD) > 0) timing << QString("%1-frame run-ahead").arg(value(Opt::AMIGA_RUN_AHEAD));
    if (value(Opt::AMIGA_VSYNC)) timing << "VSYNC";
    result << (timing.isEmpty() ? QString("No run-ahead") : enumerate(timing));

    accuracy << (value(Opt::BLITTER_ACCURACY) >= 2 ? "Accurate blitter" : "Fast blitter");
    switch (const auto speed = value(Opt::DC_SPEED)) {
        case -1: accuracy << "turbo floppy drives"; break;
        case 1:  accuracy << (value(Opt::DRIVE_MECHANICS, 0) ? "authentic drive mechanics" : "original floppy speed"); break;
        default: accuracy << QString("%1× floppy speed").arg(speed);
    }
    result << accuracy.join(", ");
    return result;
}

QVariantMap
Machine::summary() const
{
    QSet<int> warnings;
    const auto features = describeModel(warnings);
    QVariantList model;
    for (int i = 0; i < features.size(); i++) {
        model.append(QVariantMap { { "text", features[i] }, { "warning", warnings.contains(i) } });
    }
    const auto plain = [](const QStringList &list) {
        QVariantList result;
        for (const auto &text : list) result.append(QVariantMap { { "text", text }, { "warning", false } });
        return result;
    };
    const QString name = currentPreset("model");
    return {
        { "title", name.isEmpty() ? QString("Custom Amiga") : name },
        { "model", model }, { "monitor", plain(describeMonitor()) }, { "profile", plain(describeProfile()) },
        { "modelPreset", name }, { "monitorPreset", currentPreset("monitor") }, { "profilePreset", currentPreset("profile") },
        { "pal", emu->get(Opt::AMIGA_VIDEO_FORMAT) == i64(TV::PAL) }
    };
}
