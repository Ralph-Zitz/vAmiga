// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "MemoryModel.h"
#include "VAmiga.h"

using namespace vamiga;

MemoryModel::Row
MemoryModel::read(int row) const
{
    if (!machine) return {};
    const auto &debugger = machine->core()->mem.debugger;
    const auto addr = u32(row * 16);

    return { QString::fromStdString(debugger.hexDump(Accessor::CPU, addr, 16, 2)).trimmed(),
             QString::fromStdString(debugger.ascDump(Accessor::CPU, addr, 16)) };
}

QVariant
MemoryModel::data(const QModelIndex &index, int role) const
{
    if (role != Qt::DisplayRole || !index.isValid()) return {};

    const int row = index.row();
    if (index.column() == 0) return QString("%1").arg(row * 16, 6, 16, QChar('0')).toUpper();

    auto it = cache.find(row);
    if (it == cache.end()) it = cache.insert(row, read(row));
    return index.column() == 1 ? it->hex : it->ascii;
}

void
MemoryModel::refresh(int first, int last)
{
    if (!machine || first < 0 || last < first) return;

    QHash<int, Row> fresh;
    const auto emu = machine->core();

    // Suspend once, not once per row
    emu->suspend();
    for (int row = first; row <= last && row < rowCount(); row++) fresh.insert(row, read(row));
    emu->resume();

    // Only redraw the rows that have changed
    const auto old = std::exchange(cache, fresh);
    for (auto it = fresh.cbegin(); it != fresh.cend(); ++it) {
        if (const auto prev = old.find(it.key()); prev == old.end() || !(*prev == *it)) {
            Q_EMIT dataChanged(index(it.key(), 1), index(it.key(), 2), { Qt::DisplayRole });
        }
    }
}
