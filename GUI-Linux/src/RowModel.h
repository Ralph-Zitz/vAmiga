// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QAbstractListModel>
#include <QStringList>
#include <QtQml/qqmlregistration.h>
#include <algorithm>
#include <vector>

/* The rows of a table in the inspector. Only the rows that have changed are
 * passed on to the table, which keeps its scroll position.
 */
class RowModel : public QAbstractListModel {

    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int current READ current NOTIFY currentChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:

    enum Mark { None, Enabled, Disabled, Alert };       // Symbol in front of the row
    enum Tone { Normal, Dimmed, Warning };              // Color of the text

    struct Row {
        QStringList cells;
        int mark = None;
        int tone = Normal;
        qint64 addr = -1;
        bool operator==(const Row &) const = default;
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    int count() const { return int(rows.size()); }
    int current() const { return currentRow; }

    QHash<int, QByteArray> roleNames() const override
    {
        return { { Qt::UserRole, "cells" }, { Qt::UserRole + 1, "mark" },
                 { Qt::UserRole + 2, "tone" }, { Qt::UserRole + 3, "addr" } };
    }
    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid() || index.row() >= count()) return {};
        const auto &row = rows[size_t(index.row())];
        switch (role) {
            case Qt::UserRole:      return row.cells;
            case Qt::UserRole + 1:  return row.mark;
            case Qt::UserRole + 2:  return row.tone;
            case Qt::UserRole + 3:  return row.addr;
            default:                return {};
        }
    }

    void setRows(std::vector<Row> fresh)
    {
        const int before = count(), after = int(fresh.size());

        if (after < before) {
            beginRemoveRows({}, after, before - 1);
            rows.resize(fresh.size());
            endRemoveRows();
        }
        const int common = std::min(before, after);
        for (int i = 0; i < common; i++) {
            if (rows[size_t(i)] == fresh[size_t(i)]) continue;
            const int first = i;
            while (i < common && !(rows[size_t(i)] == fresh[size_t(i)])) { rows[size_t(i)] = fresh[size_t(i)]; i++; }
            Q_EMIT dataChanged(index(first), index(i - 1));
        }
        if (after > before) {
            beginInsertRows({}, before, after - 1);
            rows = std::move(fresh);
            endInsertRows();
        }
        if (after != before) Q_EMIT countChanged();
    }

    // Returns the row showing the given address or -1
    int rowOf(qint64 addr) const
    {
        const auto it = std::find_if(rows.begin(), rows.end(), [&](const Row &row) { return row.addr == addr; });
        return it == rows.end() ? -1 : int(it - rows.begin());
    }

    // Highlights a row and scrolls to it
    void select(int row)
    {
        if (currentRow != row) { currentRow = row; Q_EMIT currentChanged(); }
        if (row >= 0) Q_EMIT revealed(row);
    }

Q_SIGNALS:

    void currentChanged();
    void countChanged();
    void revealed(int row);

private:

    std::vector<Row> rows;
    int currentRow = -1;
};
