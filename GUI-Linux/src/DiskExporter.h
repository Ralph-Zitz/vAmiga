// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QVariant>
#include <QtQml/qqmlregistration.h>
#include <memory>
#include "Machine.h"

// Writes the contents of a floppy drive or a hard drive to a file or a folder
class DiskExporter : public QObject {

    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString info READ info NOTIFY changed)
    Q_PROPERTY(QStringList partitions READ partitions NOTIFY changed)
    Q_PROPERTY(QStringList formats READ formats NOTIFY changed)

public:

    explicit DiskExporter(QObject *parent = nullptr);
    ~DiskExporter() override;

    // Loads the contents of a drive. Must be called first
    Q_INVOKABLE bool open(Machine *machine, int drive, bool hardDrive);
    Q_INVOKABLE void close();

    // Selects a partition (-1 = entire disk)
    Q_INVOKABLE void selectPartition(int nr);

    QString title() const;
    QString info() const;
    QStringList partitions() const;
    QStringList formats() const;

    // Proposes a file name
    Q_INVOKABLE QString fileName(const QString &format) const;

    // Writes the file. Returns an error message or an empty string
    Q_INVOKABLE QString save(const QString &format, const QUrl &url);

Q_SIGNALS:

    void changed();

private:

    struct Images;
    std::unique_ptr<Images> images;
    QPointer<Machine> machine;
    int drive = 0;
    int partition = -1;
};
