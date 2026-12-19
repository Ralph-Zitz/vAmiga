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

    Row result;
    for (u32 i = 0; i < 8; i++) result.words[i] = debugger.spypeek16(accessor, addr + 2 * i);
    result.mapped = debugger.getMemSrc(accessor, addr) != MemSrc::NONE;
    return result;
}

static QString
characters(const std::array<quint16, 8> &words)
{
    QString result(16, '.');
    for (int i = 0; i < 16; i++) {
        const int c = words[size_t(i / 2)] >> (i & 1 ? 0 : 8) & 0xFF;
        if (c >= 0x20 && c < 0x7F) result[i] = QChar(c);
    }
    return result;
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
    if (index.column() == 2) return characters(it->words);
    QString words;
    words.reserve(48);
    for (const auto word : it->words) {
        if (!words.isEmpty()) words += ' ';
        words += formatted(word, format, 4, 5);
    }
    return words;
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
