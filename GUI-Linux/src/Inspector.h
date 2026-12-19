// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QPointer>
#include <QTimer>
#include <QVariantMap>
#include "Machine.h"
#include "RowModel.h"

namespace vamiga { class GuardsAPI; }

/* Supplies an inspector window with data. Only the visible panel is kept up to
 * date. While the machine is running, the emulator copies the required parts of
 * its state ten times per second. It is not interrupted for this.
 */
class Inspector : public QObject {

    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Machine *machine READ getMachine WRITE setMachine NOTIFY settingsChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY settingsChanged)
    Q_PROPERTY(QString panel MEMBER panel WRITE setPanel NOTIFY settingsChanged)
    Q_PROPERTY(int cpuTab MEMBER cpuTab WRITE setCpuTab NOTIFY settingsChanged)
    Q_PROPERTY(int format MEMBER format WRITE setFormat NOTIFY settingsChanged)
    Q_PROPERTY(bool hex READ hex NOTIFY settingsChanged)
    Q_PROPERTY(bool padding READ padding NOTIFY settingsChanged)
    Q_PROPERTY(int cia MEMBER cia WRITE setCia NOTIFY settingsChanged)
    Q_PROPERTY(int sprite MEMBER sprite WRITE setSprite NOTIFY settingsChanged)
    Q_PROPERTY(bool agnusView MEMBER agnusView WRITE setAgnusView NOTIFY settingsChanged)
    Q_PROPERTY(bool symbolic1 MEMBER symbolic1 WRITE setSymbolic1 NOTIFY settingsChanged)
    Q_PROPERTY(bool symbolic2 MEMBER symbolic2 WRITE setSymbolic2 NOTIFY settingsChanged)

    // State of the visible panel. Formatted values have upper case names
    Q_PROPERTY(QVariantMap info MEMBER info NOTIFY refreshed)
    Q_PROPERTY(QString timeStamp MEMBER timeStamp NOTIFY refreshed)

    Q_PROPERTY(RowModel *program READ getProgram CONSTANT)
    Q_PROPERTY(RowModel *trace READ getTrace CONSTANT)
    Q_PROPERTY(RowModel *breakpoints READ getBreakpoints CONSTANT)
    Q_PROPERTY(RowModel *watchpoints READ getWatchpoints CONSTANT)
    Q_PROPERTY(RowModel *copperBreakpoints READ getCopperBreakpoints CONSTANT)
    Q_PROPERTY(RowModel *copperList1 READ getCopperList1 CONSTANT)
    Q_PROPERTY(RowModel *copperList2 READ getCopperList2 CONSTANT)
    Q_PROPERTY(RowModel *banks READ getBanks CONSTANT)
    Q_PROPERTY(RowModel *events READ getEvents CONSTANT)
    Q_PROPERTY(RowModel *spriteLines READ getSpriteLines CONSTANT)

public:

    enum GuardKind { Breakpoints, Watchpoints, CopperBreakpoints };
    Q_ENUM(GuardKind)

    explicit Inspector(QObject *parent = nullptr);
    ~Inspector() override;

    Machine *getMachine() const { return machine; }
    void setMachine(Machine *value);
    bool active() const { return timer.isActive(); }
    void setActive(bool value);
    void setPanel(const QString &value) { if (change(panel, value)) updateMask(); }
    void setCpuTab(int value) { change(cpuTab, value); }
    void setFormat(int value);
    bool hex() const { return format < 2; }
    bool padding() const { return format & 1; }
    void setCia(int value) { change(cia, value); }
    void setSprite(int value) { change(sprite, value); }
    void setAgnusView(bool value) { change(agnusView, value); }
    void setSymbolic1(bool value) { change(symbolic1, value); }
    void setSymbolic2(bool value) { change(symbolic2, value); }

    RowModel *getProgram() { return &program; }
    RowModel *getTrace() { return &trace; }
    RowModel *getBreakpoints() { return &guards[Breakpoints]; }
    RowModel *getWatchpoints() { return &guards[Watchpoints]; }
    RowModel *getCopperBreakpoints() { return &guards[CopperBreakpoints]; }
    RowModel *getCopperList1() { return &copperList[0]; }
    RowModel *getCopperList2() { return &copperList[1]; }
    RowModel *getBanks() { return &banks; }
    RowModel *getEvents() { return &events; }
    RowModel *getSpriteLines() { return &spriteLines; }

    // Updates everything in the visible panel
    Q_INVOKABLE void refresh() { refresh(0, true); }

    // Formats a number with the selected number format
    Q_INVOKABLE QString number(qint64 value, int bits) const;

    // Shows an address in the program. An empty string brings back the program counter
    Q_INVOKABLE bool goTo(const QString &address);
    Q_INVOKABLE void clearTrace();

    // Managing breakpoints and watchpoints by address or by number
    Q_INVOKABLE void cycleGuard(int kind, qint64 addr);     // Set, disable, enable
    Q_INVOKABLE void switchGuard(int kind, qint64 addr);    // Set, remove
    Q_INVOKABLE void toggleGuard(int kind, int nr);
    Q_INVOKABLE void removeGuard(int kind, int nr);
    Q_INVOKABLE bool moveGuard(int kind, int nr, const QString &address);   // Adds one if it does not exist

    // Shows more or less lines of a Copper list than the Copper has executed
    Q_INVOKABLE void resizeCopperList(int nr, int delta);
    Q_INVOKABLE void findCopper();

    // Returns the first memory bank of some type or -1
    Q_INVOKABLE int findBank(const QStringList &sources) const;

Q_SIGNALS:

    void settingsChanged();
    void refreshed();
    void stopped();             // The machine has been paused

private:

    template <typename T> bool change(T &member, const T &value)
    {
        if (member == value) return false;
        member = value;
        Q_EMIT settingsChanged();
        refreshSoon();
        return true;
    }
    template <typename T> const auto &read(const T &component) const
    {
        return live ? component.getInfo() : component.getCachedInfo();
    }

    void tick();
    void refresh(int count, bool full);
    void refreshSoon();
    void updateMask();
    void process(int type, qint64 value);

    void refreshCpu(int count, bool full);
    void refreshProgram(qint64 addr, bool full);
    void refreshMemory(int count, bool full);
    void refreshBus();
    void refreshCia();
    void refreshAgnus();
    void refreshCopper(int count, bool full);
    void refreshBlitter();
    void refreshDenise();
    void refreshPaula();
    void refreshPorts();
    void refreshEvents();
    void refreshGuards(int kind);
    vamiga::GuardsAPI &guardsOf(int kind) const;
    RowModel::Mark markAt(int kind, quint32 addr) const;

    // Adds a number to 'info', in the selected format, in binary format, and as is
    void put(const QString &name, qint64 value, int bits) { next[name] = number(value, bits); }
    void putBinary(const QString &name, qint64 value, int bits);
    void putRaw(const QString &name, const QVariant &value) { next[name] = value; }

    QPointer<Machine> machine;
    QTimer timer;
    QString panel = "CPU";
    int cpuTab = 0;
    int format = 0;
    int cia = 0;
    int sprite = 0;
    bool agnusView = false;
    bool symbolic1 = true, symbolic2 = true;

    QVariantMap info, next;
    QString timeStamp;

    bool live = true;                   // Read the state directly
    bool wasRunning = true;
    bool refreshPending = false;
    int ticks = 0;

    RowModel program, trace, guards[3], copperList[2], banks, events, spriteLines;
    qint64 firstAddr = 0;               // Address in the first row of the program
    qint64 programCounter = -1;
    qint64 alertAddr = -1;              // Address of an instruction that stopped the machine
    qint64 requestedAddr = -1;
    int extraRows[2] = { 0, 0 };
    QStringList bankSources;            // Names of the memory types, one for each bank
    int states[4] = { 0, 0, 0, 0 };     // Displayed state of the audio channels
};
