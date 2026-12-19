// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QAbstractTableModel>
#include <QHash>
#include <QPointer>
#include <QtQml/qqmlregistration.h>
#include <array>
#include "Machine.h"

/* Live view of the 24-bit address space (one million rows with an address, eight
 * words, and the matching characters). Only the rows on the screen are ever read.
 */
class MemoryModel : public QAbstractTableModel {

    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Machine *machine MEMBER machine NOTIFY machineChanged)
    Q_PROPERTY(bool agnusView MEMBER agnusView WRITE setAgnusView NOTIFY viewChanged)   // Or what the CPU sees
    Q_PROPERTY(int format MEMBER format WRITE setFormat NOTIFY viewChanged)             // See class Inspector

public:

    using QAbstractTableModel::QAbstractTableModel;

    int rowCount(const QModelIndex & = {}) const override { return 0x1000000 / 16; }
    int columnCount(const QModelIndex & = {}) const override { return 3; }
    QVariant data(const QModelIndex &index, int role) const override;

    QHash<int, QByteArray> roleNames() const override { return { { Qt::DisplayRole, "display" }, { Qt::UserRole, "mapped" } }; }

    void setAgnusView(bool value) { agnusView = value; reload(); }
    void setFormat(int value) { format = value; reload(); }

    Q_INVOKABLE void refresh(int first, int last);

Q_SIGNALS:

    void machineChanged();
    void viewChanged();

private:

    // Only the bytes are read while the emulator is waiting. They are formatted when they are displayed
    struct Row {
        std::array<quint16, 8> words {};
        bool mapped = false;
        bool operator==(const Row &) const = default;
    };
    Row read(int row) const;
    void reload();

    QPointer<Machine> machine;
    bool agnusView = false;
    int format = 0;
    mutable QHash<int, Row> cache;
};
