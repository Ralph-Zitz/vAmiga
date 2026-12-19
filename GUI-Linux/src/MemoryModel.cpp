// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "MemoryModel.h"
#include "VAmiga.h"

using namespace vamiga;

static QString
formatted(u32 value, int format, int hexDigits, int decDigits)
{
    const bool hex = format < 2, zeroes = format & 1;
    return QString("%1").arg(value, hex ? hexDigits : decDigits, hex ? 16 : 10, QLatin1Char(zeroes ? '0' : ' ')).toUpper();
}

MemoryModel::Row
MemoryModel::read(int row) const
{
    if (!machine) return {};
    const auto &debugger = machine->core()->mem.debugger;
    const auto accessor = agnusView ? Accessor::AGNUS : Accessor::CPU;
    const auto addr = u32(row * 16);

    QStringList words;
    for (u32 i = 0; i < 16; i += 2) words << formatted(debugger.spypeek16(accessor, addr + i), format, 4, 5);
    return { words.join(' '), QString::fromStdString(debugger.ascDump(accessor, addr, 16)),
             debugger.getMemSrc(accessor, addr) != MemSrc::NONE };
}

QVariant
MemoryModel::data(const QModelIndex &index, int role) const
{
    if ((role != Qt::DisplayRole && role != Qt::UserRole) || !index.isValid()) return {};

    const int row = index.row();
    auto it = cache.find(row);
    if (it == cache.end()) it = cache.insert(row, read(row));
    if (role == Qt::UserRole) return it->mapped;
    if (index.column() == 0) return formatted(u32(row * 16), format, 6, 8);
    return index.column() == 1 ? it->words : it->ascii;
}

void
MemoryModel::reload()
{
    cache.clear();
    Q_EMIT viewChanged();
    Q_EMIT dataChanged(index(0, 0), index(rowCount() - 1, 2));
}

void
MemoryModel::refresh(int first, int last)
{
    if (!machine || first < 0 || last < first) return;

    QHash<int, Row> fresh;
    const auto emu = machine->core();

    // The registers of the clock are only up to date if somebody asks for them
    if (emu->mem.debugger.getMemSrc(Accessor::CPU, u32(first * 16)) == MemSrc::RTC) emu->rtc.update();

    // Suspend once, not once per row
    emu->suspend();
    for (int row = first; row <= last && row < rowCount(); row++) fresh.insert(row, read(row));
    emu->resume();

    // Only redraw the rows that have changed
    const auto old = std::exchange(cache, fresh);
    for (auto it = fresh.cbegin(); it != fresh.cend(); ++it) {
        if (const auto prev = old.find(it.key()); prev == old.end() || !(*prev == *it)) {
            Q_EMIT dataChanged(index(it.key(), 0), index(it.key(), 2));
        }
    }
}
