// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "Inspector.h"
#include "VAmiga.h"
#include <climits>

using namespace vamiga;

static QString
padded(qint64 value, int base, int digits, char fill)
{
    return QString("%1").arg(quint64(value), digits, base, QLatin1Char(fill)).toUpper();
}

Inspector::Inspector(QObject *parent) : QObject(parent)
{
    // The macOS app refreshes the inspectors twelve times per second, too
    timer.setInterval(83);
    connect(&timer, &QTimer::timeout, this, &Inspector::tick);
}

Inspector::~Inspector()
{
    if (machine) machine->inspect(this, 0);
}

void
Inspector::setMachine(Machine *value)
{
    if (machine == value) return;
    machine = value;
    if (machine) connect(machine, &Machine::debugEvent, this, &Inspector::process);
    updateMask();
    Q_EMIT settingsChanged();
}

void
Inspector::setActive(bool value)
{
    if (value == timer.isActive()) return;
    if (value) timer.start(); else timer.stop();
    updateMask();
    Q_EMIT settingsChanged();
    refreshSoon();
}

void
Inspector::setFormat(int value)
{
    const bool wasHex = hex();
    if (!change(format, value) || !machine || hex() == wasHex) return;
    machine->setOption("CPU.DASM_NUMBERS", long(hex() ? DasmNumbers::HEX : DasmNumbers::DEC));
}

void
Inspector::updateMask()
{
    if (!machine) return;

    const auto bits = [](std::initializer_list<Class> list) {
        quint64 result = 0;
        for (const auto c : list) result |= 1ULL << long(c);
        return result;
    };
    static const QHash<QString, quint64> masks = {
        { "Memory",  bits({ Class::Memory }) },
        { "CIA",     bits({ Class::CIA }) },
        { "Copper",  bits({ Class::Copper }) },
        { "Blitter", bits({ Class::Blitter }) },
        { "Denise",  bits({ Class::Denise }) },
        { "Paula",   bits({ Class::Paula, Class::DiskController, Class::StateMachine }) },
        { "Ports",   bits({ Class::ControlPort, Class::SerialPort, Class::UART }) }
    };
    // The position of the beam and the instructions are recorded in any case
    machine->inspect(this, active() ? bits({ Class::Agnus, Class::CPU }) | masks.value(panel) : 0);
}

void
Inspector::process(int type, qint64 value)
{
    if (!active()) return;

    switch (Msg(type)) {

        case Msg::RUN: case Msg::RESET:
            alertAddr = -1;
            refreshSoon();
            break;

        case Msg::STEP:
            alertAddr = -1;
            programCounter = -1;
            refreshSoon();
            break;

        case Msg::PAUSE:
            programCounter = -1;
            refreshSoon();
            Q_EMIT stopped();
            break;

        case Msg::BREAKPOINT_REACHED:
            alertAddr = -1;
            requestedAddr = value;
            refreshSoon();
            break;

        case Msg::WATCHPOINT_REACHED: case Msg::CATCHPOINT_REACHED: case Msg::SWTRAP_REACHED:
            alertAddr = requestedAddr = value;
            refreshSoon();
            break;

        case Msg::CONFIG: case Msg::POWER: case Msg::GUARD_UPDATED: case Msg::MEM_LAYOUT:
        case Msg::COPPERBP_REACHED: case Msg::COPPERWP_REACHED: case Msg::BEAMTRAP_REACHED:
        case Msg::EOF_REACHED: case Msg::EOL_REACHED: case Msg::SNAPSHOT_RESTORED: case Msg::WORKSPACE_LOADED:
            refreshSoon();
            break;

        default:
            break;
    }
}

void
Inspector::refreshSoon()
{
    if (refreshPending) return;
    refreshPending = true;
    QMetaObject::invokeMethod(this, [this] { refreshPending = false; refresh(0, true); }, Qt::QueuedConnection);
}

void
Inspector::tick()
{
    if (!machine) return;
    if (machine->running()) refresh(ticks++, false); else if (wasRunning) refresh(0, true);
    wasRunning = machine->running();
}

void
Inspector::refresh(int count, bool full)
{
    if (!machine || !active()) return;

    live = !machine->running();
    next.clear();

    try {
        const AgnusInfo agnus = read(machine->core()->agnus);
        const auto part = [&](qint64 value) {
            return padding() ? padded(value, hex() ? 16 : 10, 3, '0') : padded(value, hex() ? 16 : 10, 0, ' ');
        };
        timeStamp = QString("%1:%2:%3").arg(padded(agnus.frame, hex() ? 16 : 10, 0, ' '), part(agnus.vpos), part(agnus.hpos));

        if (panel == "CPU")          refreshCpu(count, full);
        else if (panel == "Memory")  refreshMemory(count, full);
        else if (panel == "Bus")     refreshBus();
        else if (panel == "CIA")     refreshCia();
        else if (panel == "Agnus")   refreshAgnus();
        else if (panel == "Copper")  refreshCopper(count, full);
        else if (panel == "Blitter") refreshBlitter();
        else if (panel == "Denise")  refreshDenise();
        else if (panel == "Paula")   refreshPaula();
        else if (panel == "Ports")   refreshPorts();
        else if (panel == "Events")  refreshEvents();

    } catch (const std::exception &e) {
        qWarning("Inspection failed: %s", e.what());
    }
    info = next;
    Q_EMIT refreshed();
}

QString
Inspector::number(qint64 value, int bits) const
{
    value &= bits >= 64 ? -1 : (1LL << bits) - 1;
    if (!padding()) return padded(value, hex() ? 16 : 10, 0, ' ');
    return hex() ? padded(value, 16, (bits + 3) / 4, '0')
                 : padded(value, 10, int(QString::number((1LL << bits) - 1).size()), '0');
}

void
Inspector::putBinary(const QString &name, qint64 value, int bits)
{
    next[name] = padded(value & ((1LL << bits) - 1), 2, bits, '0');
}

//
// Breakpoints and watchpoints
//

GuardsAPI &
Inspector::guardsOf(int kind) const
{
    auto &core = *machine->core();
    return kind == Breakpoints ? core.cpu.breakpoints : kind == Watchpoints ? core.cpu.watchpoints : core.agnus.copper.breakpoints;
}

RowModel::Mark
Inspector::markAt(int kind, quint32 addr) const
{
    const auto guard = guardsOf(kind).guardAt(addr);
    return !guard ? RowModel::None : guard->enabled ? RowModel::Enabled : RowModel::Disabled;
}

void
Inspector::refreshGuards(int kind)
{
    std::vector<RowModel::Row> rows;
    const auto &list = guardsOf(kind);
    for (isize i = 0; i < list.elements(); i++) {
        const auto guard = list.guardNr(i);
        if (!guard) continue;
        rows.push_back({ { number(guard->addr, 24) }, guard->enabled ? RowModel::Enabled : RowModel::Disabled,
                         guard->enabled ? RowModel::Normal : RowModel::Dimmed, guard->addr });
    }
    guards[kind].setRows(std::move(rows));
}

void
Inspector::cycleGuard(int kind, qint64 addr)
{
    if (!machine || addr < 0) return;
    auto &list = guardsOf(kind);
    switch (markAt(kind, quint32(addr))) {
        case RowModel::Enabled:  list.disableAtAsync(u32(addr)); break;
        case RowModel::Disabled: list.enableAtAsync(u32(addr)); break;
        default:                 list.setAtAsync(u32(addr)); break;
    }
}

void
Inspector::switchGuard(int kind, qint64 addr)
{
    if (!machine || addr < 0) return;
    auto &list = guardsOf(kind);
    if (markAt(kind, quint32(addr)) == RowModel::None) list.setAtAsync(u32(addr)); else list.removeAtAsync(u32(addr));
}

void
Inspector::toggleGuard(int kind, int nr)
{
    if (machine && nr >= 0 && nr < guardsOf(kind).elements()) guardsOf(kind).toggleAsync(nr);
}

void
Inspector::removeGuard(int kind, int nr)
{
    if (machine && nr >= 0 && nr < guardsOf(kind).elements()) guardsOf(kind).removeAsync(nr);
}

static std::optional<u32>
parseAddress(const QString &text)
{
    QString digits = text.trimmed();
    if (digits.startsWith('$')) digits.remove(0, 1);
    bool ok = false;
    const auto addr = digits.toUInt(&ok, 16);
    if (!ok || addr > 0xFFFFFF) return {};
    return addr;
}

bool
Inspector::moveGuard(int kind, int nr, const QString &address)
{
    auto addr = parseAddress(address);
    if (!machine || !addr) return false;

    // Instructions start at even addresses
    if (kind != Watchpoints) *addr &= ~1U;
    auto &list = guardsOf(kind);
    if (list.guardAt(*addr)) return false;

    if (nr >= 0 && nr < list.elements()) list.moveToAsync(nr, *addr); else list.setAtAsync(*addr);
    if (kind == Breakpoints) requestedAddr = *addr;
    return true;
}

//
// CPU
//

bool
Inspector::goTo(const QString &address)
{
    if (address.trimmed().isEmpty()) {
        programCounter = -1;
    } else {
        const auto addr = parseAddress(address);
        if (!addr) return false;
        requestedAddr = *addr;
    }
    refresh();
    return true;
}

void
Inspector::clearTrace()
{
    if (!machine) return;
    machine->core()->cpu.debugger.clearLog();
    refresh();
}

void
Inspector::refreshCpu(int, bool full)
{
    const auto &core = *machine->core();
    const CPUInfo cpu = read(core.cpu);

    QStringList d, a;
    for (int i = 0; i < 8; i++) { d << number(cpu.d[i], 32); a << number(cpu.a[i], 32); }
    putRaw("D", d);
    putRaw("A", a);
    put("PC", cpu.pc0, 32);
    put("IRD", cpu.ird, 16);
    put("IRC", cpu.irc, 16);
    put("ISP", cpu.isp, 32);
    put("USP", cpu.usp, 32);
    put("MSP", cpu.msp, 32);
    put("VBR", cpu.vbr, 32);
    put("SFC", cpu.sfc, 4);
    put("DFC", cpu.dfc, 4);
    put("CACR", cpu.cacr, 32);
    put("CAAR", cpu.caar, 32);
    putRaw("sr", cpu.sr);
    putRaw("ipl", cpu.ipl);
    putRaw("fc", cpu.fc);
    putRaw("halt", cpu.halt);
    putRaw("revision", int(core.cpu.getConfig().revision));

    // The emulator only has to wait if its memory is read
    if (cpuTab == 0) {
        refreshProgram(cpu.pc0, full);
    } else if (cpuTab == 1) {
        std::vector<RowModel::Row> rows;
        core.suspend();
        try {
            const auto count = core.cpu.debugger.loggedInstructions();
            rows.reserve(size_t(count));
            for (isize i = 0; i < count; i++) {
                rows.push_back({ QString::fromStdString(core.cpu.debugger.disassembleRecorded(i, "%p\t%f\t%i")).split('\t') });
            }
        } catch (...) { core.resume(); throw; }
        core.resume();
        trace.setRows(std::move(rows));
    }
    if (full) {
        refreshGuards(Breakpoints);
        refreshGuards(Watchpoints);
    }
}

void
Inspector::refreshProgram(qint64 pc, bool full)
{
    const bool jump = requestedAddr >= 0 || pc != programCounter;
    const auto target = requestedAddr >= 0 ? requestedAddr : pc;
    programCounter = pc;
    requestedAddr = -1;

    const bool inside = program.rowOf(target) >= 0;
    if (full || (jump && !inside)) {

        // The program counter moves on quickly while the machine is running. There
        // is no point in preparing more lines than the window can show.
        const size_t count = machine->running() ? 64 : 256;
        if (jump && !inside) firstAddr = target;

        std::vector<RowModel::Row> rows;
        const auto fill = [&] {
            rows.clear();
            rows.reserve(count);
            const auto &core = *machine->core();
            core.suspend();
            try {
                auto addr = u32(firstAddr);
                while (rows.size() < count) {
                    isize length = 0;
                    const auto line = core.cpu.debugger.disassemble(addr, "%p\t%b\t%i", &length);
                    auto mark = addr == alertAddr ? RowModel::Alert : markAt(Breakpoints, addr);
                    rows.push_back({ QString::fromStdString(line).split('\t'), mark,
                                     mark == RowModel::Enabled ? RowModel::Warning : mark == RowModel::Disabled ? RowModel::Dimmed
                                     : RowModel::Normal, addr });
                    addr += u32(std::max(length, isize(2)));
                }
            } catch (...) { core.resume(); throw; }
            core.resume();
        };
        fill();

        // Other bytes in front of the target may have hidden it
        if (jump && std::none_of(rows.begin(), rows.end(), [&](const auto &row) { return row.addr == target; })) {
            firstAddr = target;
            fill();
        }
        program.setRows(std::move(rows));
    }
    if (jump) program.select(program.rowOf(target));
}

//
// Memory
//

struct BankType { const char *title; const char *color; bool mirror = false; };

static BankType
describe(MemSrc source)
{
    switch (source) {
        case MemSrc::CHIP:          return { "Chip Ram", "#80ff00" };
        case MemSrc::CHIP_MIRROR:   return { "Chip Ram Mirror", "#80ff00", true };
        case MemSrc::SLOW:          return { "Slow Ram", "#66cc00" };
        case MemSrc::SLOW_MIRROR:   return { "Slow Ram Mirror", "#66cc00", true };
        case MemSrc::FAST:          return { "Fast Ram", "#4c9900" };
        case MemSrc::CIA:           return { "CIA", "#66b2ff" };
        case MemSrc::CIA_MIRROR:    return { "CIA Mirror", "#66b2ff", true };
        case MemSrc::RTC:           return { "Real-time Clock", "#b266ff" };
        case MemSrc::CUSTOM:        return { "Chipset", "#ffff66" };
        case MemSrc::CUSTOM_MIRROR: return { "Chipset Mirror", "#ffff66", true };
        case MemSrc::ZOR2_AUTOCONF: return { "Zorro II Autoconf", "#ff66b2" };
        case MemSrc::ZOR2:          return { "Zorro II device", "#ff66b2" };
        case MemSrc::ROM:           return { "Rom", "#ff0000" };
        case MemSrc::ROM_MIRROR:    return { "Rom Mirror", "#ff0000", true };
        case MemSrc::WOM:           return { "Wom", "#cc0000" };
        case MemSrc::EXT:           return { "Extended Rom", "#990000" };
        case MemSrc::MOBO:          return { "Motherboard Ram", "#4c9900" };
        case MemSrc::ZOR3_AUTOCONF: return { "Zorro III Autoconf", "#ff66b2" };
        case MemSrc::ZOR3:          return { "Zorro III device", "#ff66b2" };
        case MemSrc::MOBO_REGS:     return { "Motherboard Registers", "#ffff66" };
        case MemSrc::SDMAC:         return { "SCSI Controller", "#ffff66" };
        case MemSrc::IDE:           return { "IDE Controller", "#ffff66" };
        case MemSrc::GAYLE:         return { "Gayle", "#ffff66" };
        default:                    return { "Unmapped", "#808080" };
    }
}

void
Inspector::refreshMemory(int count, bool full)
{
    // The memory map changes rarely
    if (!full && count % 8) { next = info; return; }

    const auto &core = *machine->core();
    const MemInfo mem = read(core.mem);
    const auto *sources = agnusView ? mem.agnusMemSrc : mem.cpuMemSrc;

    QVariantList areas;
    std::vector<RowModel::Row> rows;
    bankSources.clear();
    for (int i = 0, start = 0; i < 256; i++) {
        const auto type = describe(sources[i]);
        bankSources << MemSrcEnum::key(sources[i]);
        rows.push_back({ { padded(i, 16, 2, '0'), type.title }, RowModel::None,
                         sources[i] == MemSrc::NONE ? RowModel::Dimmed : RowModel::Normal, i });
        if (i == 255 || sources[i + 1] != sources[i]) {
            areas << QVariantMap { { "start", start }, { "count", i + 1 - start }, { "color", type.color }, { "mirror", type.mirror } };
            start = i + 1;
        }
    }
    banks.setRows(std::move(rows));

    const auto &config = core.mem.getConfig();
    const auto size = [](i32 bytes) { return QString("%1 KB").arg(bytes / 1024); };
    putRaw("areas", areas);
    putRaw("chip", size(config.chipSize));
    putRaw("slow", size(config.slowSize));
    putRaw("fast", size(config.fastSize));
    putRaw("rom", size(config.romSize));
    putRaw("wom", size(config.womSize));
    putRaw("ext", size(config.extSize));
}

int
Inspector::findBank(const QStringList &sources) const
{
    for (int i = 0; i < bankSources.size(); i++) if (sources.contains(bankSources[i])) return i;
    return -1;
}

//
// Chipset
//

void
Inspector::refreshBus()
{
    const auto &xray = machine->core()->agnus.xray.getConfig();
    QStringList colors;
    for (int i = 0; i < 8; i++) colors << "#" + padded(xray.debugColor[i] >> 8, 16, 6, '0');
    putRaw("colors", colors);
    putRaw("visualize", xray.mode == XRayMode::DMA);
}

void
Inspector::refreshCia()
{
    const auto &core = *machine->core();
    const CIAInfo chip = read(cia ? core.ciaB : core.ciaA);

    put("PRA", chip.portA.reg, 8);      putBinary("PRAb", chip.portA.reg, 8);
    put("DDRA", chip.portA.dir, 8);     putBinary("DDRAb", chip.portA.dir, 8);
    put("PRB", chip.portB.reg, 8);      putBinary("PRBb", chip.portB.reg, 8);
    put("DDRB", chip.portB.dir, 8);     putBinary("DDRBb", chip.portB.dir, 8);
    putRaw("pa", chip.portA.port);
    putRaw("pb", chip.portB.port);

    const auto timerState = [&](const QString &name, const CIATimerInfo &t) {
        put(name, t.count, 16);
        put(name + "latch", t.latch, 16);
        putRaw(name + "running", t.running);
        putRaw(name + "toggle", t.toggle);
        putRaw(name + "pbout", t.pbout);
        putRaw(name + "oneShot", t.oneShot);
    };
    timerState("TA", chip.timerA);
    timerState("TB", chip.timerB);

    put("ICR", chip.icr, 8);            putBinary("ICRb", chip.icr, 8);
    put("IMR", chip.imr, 8);            putBinary("IMRb", chip.imr, 8);
    putRaw("irq", chip.irq);
    const auto tod = [&](u32 value) {
        return QStringList { number(value >> 16, 8), number(value >> 8, 8), number(value, 8) }.join(" : ");
    };
    putRaw("TOD", tod(chip.tod.value));
    putRaw("ALARM", tod(chip.tod.alarm));
    putRaw("todIrq", chip.todIrqEnable);
    put("SDR", chip.sdr, 8);
    putBinary("SSR", chip.ssr, 8);
}

void
Inspector::refreshAgnus()
{
    const AgnusInfo agnus = read(machine->core()->agnus);

    put("VPOS", agnus.vpos, 16);        put("HPOS", agnus.hpos, 16);
    put("DMACON", agnus.dmacon, 16);    put("BPL0CON", agnus.bplcon0, 16);
    put("DDFSTRT", agnus.ddfstrt, 16);  put("DDFSTOP", agnus.ddfstop, 16);
    put("DIWSTRT", agnus.diwstrt, 16);  put("DIWSTOP", agnus.diwstop, 16);
    put("BLTAMOD", agnus.bltamod, 16);  put("BLTBMOD", agnus.bltbmod, 16);
    put("BLTCMOD", agnus.bltcmod, 16);  put("BLTDMOD", agnus.bltdmod, 16);
    put("BPL1MOD", agnus.bpl1mod, 16);  put("BPL2MOD", agnus.bpl2mod, 16);
    put("COPPC", agnus.coppc0, 24);     put("DSKPT", agnus.dskpt, 24);

    const auto list = [&](const QString &name, const u32 *values, int count) {
        QStringList result;
        for (int i = 0; i < count; i++) result << number(values[i], 24);
        putRaw(name, result);
    };
    list("BPLPT", agnus.bplpt, 6);      list("SPRPT", agnus.sprpt, 8);
    list("AUDPT", agnus.audpt, 4);      list("AUDLC", agnus.audlc, 4);
    list("BLTPT", agnus.bltpt, 4);
    putRaw("dmacon", agnus.dmacon);
    putRaw("bplcon0", agnus.bplcon0);
    putRaw("bltcon0", agnus.bltcon0);
    putRaw("bls", agnus.bls);
}

void
Inspector::resizeCopperList(int nr, int delta)
{
    extraRows[nr] = std::clamp(extraRows[nr] + delta, 0, 1000);
    refresh();
    Q_EMIT copperList[nr].revealed(copperList[nr].count() - 1);
}

void
Inspector::findCopper()
{
    if (!machine) return;
    const qint64 pc = machine->core()->agnus.copper.getInfo().coppc0;
    for (auto &list : copperList) list.select(list.rowOf(pc));
}

void
Inspector::refreshCopper(int count, bool full)
{
    const auto &core = *machine->core();
    const CopperInfo copper = read(core.agnus.copper);

    put("COP1LC", copper.cop1lc, 24);   put("COP2LC", copper.cop2lc, 24);
    put("COP1INS", copper.cop1ins, 16); put("COP2INS", copper.cop2ins, 16);
    put("COPPC", copper.coppc0, 24);
    putRaw("cdang", copper.cdang);

    if (!full && count % 4) return;
    if (full) refreshGuards(CopperBreakpoints);

    const u32 starts[] = { copper.copList1Start, copper.copList2Start };
    const u32 ends[] = { copper.copList1End, copper.copList2End };
    std::vector<RowModel::Row> rows[2];

    core.suspend();
    try {
        for (int nr = 0; nr < 2; nr++) {
            // The list ends behind the last executed instruction. Include the one the Copper has just started with
            i64 bytes = i64(ends[nr]) - i64(starts[nr]);
            if (copper.coppc0 >= starts[nr] && copper.coppc0 <= ends[nr] && bytes > 0) {
                bytes = std::max(bytes, i64(copper.coppc0) + 4 - i64(starts[nr]));
            }
            const isize used = std::clamp(bytes / 4, i64(0), i64(500));
            auto addr = starts[nr];
            for (isize i = 0; i < used + extraRows[nr]; i++, addr += 4) {
                const auto line = core.agnus.copper.disassemble(addr, nr == 0 ? symbolic1 : symbolic2);
                const int tone = i >= used ? RowModel::Dimmed : core.agnus.copper.isIllegalInstr(addr) ? RowModel::Warning : RowModel::Normal;
                rows[nr].push_back({ { number(addr, 24), QString::fromStdString(line) }, markAt(CopperBreakpoints, addr), tone, addr });
            }
        }
    } catch (...) { core.resume(); throw; }
    core.resume();

    for (int nr = 0; nr < 2; nr++) {
        auto &list = copperList[nr];
        list.setRows(std::move(rows[nr]));
        if (const int row = list.rowOf(copper.coppc0); row != list.current()) list.select(row);
    }
}

void
Inspector::refreshBlitter()
{
    const BlitterInfo blitter = read(machine->core()->agnus.blitter);

    putRaw("bltcon0", blitter.bltcon0);
    putRaw("bltcon1", blitter.bltcon1);
    put("CON0a", blitter.ash, 4);       put("CON0b", blitter.bltcon0 >> 8, 4);      put("CON0c", blitter.bltcon0, 8);
    put("CON1a", blitter.bsh, 4);       put("CON1b", blitter.bltcon1 >> 8, 4);      put("CON1c", blitter.bltcon1, 8);
    putRaw("bbusy", blitter.bbusy);     putRaw("bzero", blitter.bzero);
    putRaw("firstWord", blitter.firstWord);
    putRaw("lastWord", blitter.lastWord);

    put("Ahold", blitter.ahold, 16);    put("Bhold", blitter.bhold, 16);
    put("Chold", blitter.chold, 16);    put("Dhold", blitter.dhold, 16);
    put("Aold", blitter.aold, 16);      put("Bold", blitter.bold, 16);
    put("Anew", blitter.anew, 16);      put("Bnew", blitter.bnew, 16);

    putBinary("maskIn", blitter.anew, 16);
    putBinary("AFWM", blitter.bltafwm, 16);
    putBinary("ALWM", blitter.bltalwm, 16);
    putBinary("maskOut", blitter.aold, 16);
    putBinary("barrelAin", blitter.barrelAin, 16);
    putBinary("barrelAout", blitter.barrelAout, 16);
    putBinary("barrelBin", blitter.barrelBin, 16);
    putBinary("barrelBout", blitter.barrelBout, 16);
    putBinary("fillIn", blitter.fillIn, 16);
    putBinary("fillOut", blitter.fillOut, 16);

    const int a = blitter.ahold, b = blitter.bhold, c = blitter.chold;
    putBinary("LFA", a, 16);
    putBinary("LFB", b, 16);
    putBinary("LFC", c, 16);
    putBinary("LFD", blitter.dhold, 16);

    // Minterm 0 is "abc" (all inputs negated), minterm 7 is "ABC"
    QStringList minterms;
    for (int i = 0; i < 8; i++) {
        const int value = (i & 4 ? a : ~a) & (i & 2 ? b : ~b) & (i & 1 ? c : ~c) & 0xFFFF;
        minterms << padded(value, 2, 16, '0');
    }
    putRaw("minterms", minterms);
}

static QString
amigaColor(u16 rgb)
{
    return "#" + padded(rgb & 0xFFF, 16, 3, '0');
}

void
Inspector::refreshDenise()
{
    const auto &core = *machine->core();
    const DeniseInfo denise = read(core.denise);

    putRaw("bplcon0", denise.bplcon0);  put("BPLCON0", denise.bplcon0, 16);
    putRaw("bplcon1", denise.bplcon1);  put("BPLCON1", denise.bplcon1, 16);
    putRaw("bplcon2", denise.bplcon2);  put("BPLCON2", denise.bplcon2, 16);
    putRaw("bpu", denise.bpu);
    putRaw("ecs", core.denise.getConfig().revision != DeniseRev::OCS);
    put("DIWSTRT", denise.diwstrt, 16); put("DIWSTOP", denise.diwstop, 16);
    putRaw("start", QString("(%1,%2)").arg(denise.viewport.hstrt).arg(denise.viewport.vstrt));
    putRaw("stop", QString("(%1,%2)").arg(denise.viewport.hstop).arg(denise.viewport.vstop));
    put("CLXDAT", denise.clxdat, 16);

    QStringList colors;
    for (int i = 0; i < 32; i++) colors << amigaColor(denise.colorReg[i]);
    putRaw("colors", colors);

    QVariantList armed;
    for (int i = 0; i < 8; i++) armed << (denise.sprite[i].height != 0);
    putRaw("armed", armed);

    const auto &current = denise.sprite[sprite & 7];
    put("HSTRT", current.hstrt, 16);
    put("VSTRT", current.vstrt, 16);
    put("VSTOP", current.vstop, 16);
    putRaw("attach", current.attach);

    // Each pair of sprites has got its own colors
    QStringList shades;
    for (int i = 0; i < 4; i++) shades << amigaColor(current.colors[(sprite & 6) * 2 + i]);
    putRaw("shades", shades);

    std::vector<RowModel::Row> rows;
    for (isize line = 0; current.data && line + 1 < std::min(current.height, isize(VPOS_CNT)); line++) {
        const u64 data = current.data[line];
        QString pixels(16, '0');
        for (int i = 0; i < 16; i++) {
            pixels[i] = QLatin1Char(char('0' + ((data >> (15 - i)) & 1) + 2 * ((data >> (31 - i)) & 1)));
        }
        rows.push_back({ { pixels } });
    }
    spriteLines.setRows(std::move(rows));
}

void
Inspector::refreshPaula()
{
    const auto &core = *machine->core();
    const PaulaInfo paula = read(core.paula);
    const DiskControllerInfo disk = read(core.paula.diskController);

    putRaw("intena", paula.intena);     put("INTENA", paula.intena, 16);
    putRaw("intreq", paula.intreq);     put("INTREQ", paula.intreq, 16);

    static const QHash<DriveDmaState, QString> names = {
        { DriveDmaState::OFF, "Idle" }, { DriveDmaState::WAIT, "Waiting for sync signal" },
        { DriveDmaState::READ, "Reading" }, { DriveDmaState::WRITE, "Writing" }, { DriveDmaState::FLUSH, "Flushing" }
    };
    putRaw("state", names.value(disk.state));
    putRaw("drive", qint64(disk.selectedDrive));
    putRaw("dsklen", disk.dsklen);      put("DSKLEN", disk.dsklen, 16);
    putRaw("dskbytr", disk.dskbytr);    put("DSKBYTR", disk.dskbytr, 16);
    putRaw("adkcon", paula.adkcon);     put("ADKCON", paula.adkcon >> 8, 8);
    putRaw("dsksync", disk.dsksync);    put("DSKSYNC", disk.dsksync, 16);
    QStringList fifo;
    for (int i = 0; i < std::min(int(disk.fifoCount), 6); i++) fifo << padded(disk.fifo[i] & 0xFF, 16, 2, '0');
    putRaw("fifo", fifo);

    const AudioChannelAPI *channels[] = { &core.paula.audioChannel0, &core.paula.audioChannel1,
                                          &core.paula.audioChannel2, &core.paula.audioChannel3 };
    QVariantList audio;
    for (int i = 0; i < 4; i++) {

        const StateMachineInfo channel = read(*channels[i]);

        // The state changes faster than one can see. This simulates a sequence of states
        auto &state = states[i];
        switch (state) {
            case 0: if (channel.state != 0) state = channel.dma ? 1 : 2; break;
            case 1: state = 5; break;
            case 5: state = 2; break;
            case 2: state = 3; break;
            default: state = channel.state == 2 || channel.state == 3 ? 2 : 0;
        }
        audio << QVariantMap {
            { "LEN", number(channel.audlenLatch, 16) }, { "PER", number(channel.audperLatch, 16) },
            { "VOL", number(channel.audvolLatch, 16) }, { "DAT", number(channel.auddat, 16) }, { "state", state }
        };
    }
    putRaw("audio", audio);
}

void
Inspector::refreshPorts()
{
    const auto &core = *machine->core();
    const ControlPortInfo port1 = read(core.controlPort1), port2 = read(core.controlPort2);
    const SerialPortInfo serial = read(core.serialPort);
    const UARTInfo uart = read(core.paula.uart);

    putRaw("potgo", port1.potgo);       put("POTGO", port1.potgo, 16);
    putRaw("potgor", port1.potgor);     put("POTGOR", port1.potgor, 16);
    const auto port = [&](const ControlPortInfo &p) {
        return QVariantMap { { "JOYDAT", number(p.joydat, 16) }, { "POTDAT", number(p.potdat, 16) },
                             { "m0v", p.m0v }, { "m0h", p.m0h }, { "m1v", p.m1v }, { "m1h", p.m1h } };
    };
    putRaw("port1", port(port1));
    putRaw("port2", port(port2));

    put("SERPER", uart.serper, 16);
    putRaw("long", bool(uart.serper & 0x8000));
    putRaw("baud", QString("%1 Baud").arg(uart.baudRate));
    putRaw("txd", serial.txd);          putRaw("rxd", serial.rxd);
    putRaw("cts", serial.cts);          putRaw("dsr", serial.dsr);
    putRaw("cd", serial.cd);            putRaw("dtr", serial.dtr);
    put("recShift", uart.receiveShiftReg, 16);
    put("recBuffer", uart.receiveBuffer, 16);
    put("transShift", uart.transmitShiftReg, 16);
    put("transBuffer", uart.transmitBuffer, 16);
    putRaw("incoming", machine->serialInput());
    putRaw("outgoing", machine->serialOutput());
}

void
Inspector::refreshEvents()
{
    const AgnusInfo agnus = read(machine->core()->agnus);

    const auto &clocks = agnus.eventInfo;
    const auto progress = [](Cycle master, Cycle cycles) {
        return QStringList { QString::number(master), QString::number(cycles) };
    };
    putRaw("cpu", progress(clocks.cpuClock, clocks.cpuCycles));
    putRaw("dma", progress(clocks.dmaClock, clocks.dmaClock / 8));
    putRaw("ciaA", progress(clocks.ciaAClock, clocks.ciaAClock / 40));
    putRaw("ciaB", progress(clocks.ciaBClock, clocks.ciaBClock / 40));

    std::vector<RowModel::Row> rows;
    for (isize i = 0; i < SLOT_COUNT; i++) {

        const auto &slot = agnus.slotInfo[i];
        const QString name = EventSlotEnum::help(i);
        if (slot.trigger == INT64_MAX) {
            rows.push_back({ { name, slot.eventName, "none", "", "", "", "" }, RowModel::None, RowModel::Dimmed });
            continue;
        }
        const auto position = [&](isize value) { return QString::number(value, hex() ? 16 : 10); };
        rows.push_back({ { name, slot.eventName, QString::number(slot.trigger),
                           slot.frameRel < 0 ? "previous" : slot.frameRel == 0 ? "current" : QString("current + %1").arg(slot.frameRel),
                           position(slot.vpos), position(slot.hpos),
                           slot.triggerRel == 0 ? "due immediately" : QString("due in %1 DMA cycles").arg(slot.triggerRel / 8) } });
    }
    events.setRows(std::move(rows));
}
