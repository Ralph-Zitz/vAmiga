// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QUrl>

// Makes pictures in memory available to QML under the address image://store/<name>
class ImageStore : public QQuickImageProvider {

    static inline QMutex mutex;
    static inline QHash<QString, QImage> images;

public:

    ImageStore() : QQuickImageProvider(QQuickImageProvider::Image) { }

    static QUrl url(const QString &name) { return QUrl("image://store/" + name); }

    static void put(const QString &name, const QImage &image)
    {
        QMutexLocker guard(&mutex);
        images[name] = image;
    }

    static void remove(const QString &name)
    {
        QMutexLocker guard(&mutex);
        images.remove(name);
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override
    {
        QMutexLocker guard(&mutex);
        QImage image = images.value(id);
        if (image.isNull()) { image = QImage(1, 1, QImage::Format_RGB32); image.fill(Qt::black); }
        if (size) *size = image.size();
        return requested.width() > 0 && requested.height() > 0
            ? image.scaled(requested, Qt::IgnoreAspectRatio, Qt::SmoothTransformation) : image;
    }
};
