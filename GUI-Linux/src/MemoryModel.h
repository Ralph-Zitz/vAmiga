// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QAbstractTableModel>
#include <QHash>
#include <QPointer>
#include <QtQml/qqmlregistration.h>
#include "Machine.h"

/* Live view of the 24-bit address space (one million rows). Only the rows on
 * the screen are ever read.
 */
class MemoryModel : public QAbstractTableModel {

    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Machine *machine MEMBER machine NOTIFY machineChanged)

public:

    using QAbstractTableModel::QAbstractTableModel;

    int rowCount(const QModelIndex & = {}) const override { return 0x1000000 / 16; }
    int columnCount(const QModelIndex & = {}) const override { return 3; }
    QVariant data(const QModelIndex &index, int role) const override;

    Q_INVOKABLE void refresh(int first, int last);

Q_SIGNALS:

    void machineChanged();

private:

    struct Row {
        QString hex, ascii;
        bool operator==(const Row &) const = default;
    };
    Row read(int row) const;

    QPointer<Machine> machine;
    mutable QHash<int, Row> cache;
};
