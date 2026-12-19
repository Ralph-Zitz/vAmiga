// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "ImageFile.h"
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <unordered_map>

static QByteArray
encodeTiff(const QImage &source)
{
    const QImage image = source.convertToFormat(QImage::Format_RGB888);
    const quint32 w = quint32(image.width()), h = quint32(image.height());

    QByteArray result;
    QDataStream out(&result, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    constexpr quint32 entries = 10, bitsOffset = 8 + 2 + 12 * entries + 4, dataOffset = bitsOffset + 8;
    const auto tag = [&](quint16 id, quint16 type, quint32 count, quint32 value) { out << id << type << count << value; };

    out.writeRawData("II*\0", 4);
    out << quint32(8) << quint16(entries);
    tag(256, 4, 1, w);                      // Width
    tag(257, 4, 1, h);                      // Height
    tag(258, 3, 3, bitsOffset);             // Bits per sample
    tag(259, 3, 1, 1);                      // No compression
    tag(262, 3, 1, 2);                      // RGB
    tag(273, 4, 1, dataOffset);             // Location of the pixels
    tag(277, 3, 1, 3);                      // Samples per pixel
    tag(278, 4, 1, h);                      // Rows per strip
    tag(279, 4, 1, 3 * w * h);              // Number of bytes
    tag(284, 3, 1, 1);                      // Chunky format
    out << quint32(0) << quint16(8) << quint16(8) << quint16(8) << quint16(0);
    for (int y = 0; y < image.height(); y++) {
        out.writeRawData(reinterpret_cast<const char *>(image.constScanLine(y)), int(3 * w));
    }
    return result;
}

static QByteArray
encodeGif(const QImage &source)
{
    // Amiga pictures often have few colors. Keep them exactly if possible
    const QImage rgb = source.convertToFormat(QImage::Format_RGB32);
    QList<QRgb> colors;
    std::unordered_map<QRgb, uchar> index;
    QByteArray pixels;
    pixels.reserve(rgb.width() * rgb.height());

    for (int y = 0; y < rgb.height() && colors.size() <= 256; y++) {
        const auto *line = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
        for (int x = 0; x < rgb.width(); x++) {
            auto it = index.find(line[x]);
            if (it == index.end()) {
                it = index.emplace(line[x], uchar(colors.size())).first;
                colors.append(line[x]);
                if (colors.size() > 256) break;
            }
            pixels.append(char(it->second));
        }
    }
    if (colors.size() > 256) {
        const QImage reduced = rgb.convertToFormat(QImage::Format_Indexed8);
        colors = reduced.colorTable();
        pixels.clear();
        for (int y = 0; y < reduced.height(); y++) {
            pixels.append(reinterpret_cast<const char *>(reduced.constScanLine(y)), reduced.width());
        }
    }
    colors.resize(256, 0);

    QByteArray result;
    QDataStream out(&result, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);

    out.writeRawData("GIF89a", 6);
    out << quint16(rgb.width()) << quint16(rgb.height()) << quint8(0xF7) << quint8(0) << quint8(0);
    for (const auto c : colors) out << quint8(qRed(c)) << quint8(qGreen(c)) << quint8(qBlue(c));
    out << quint8(0x2C) << quint16(0) << quint16(0) << quint16(rgb.width()) << quint16(rgb.height()) << quint8(0);

    // Compress the pixels (LZW)
    constexpr int clear = 256, end = 257;
    QByteArray packed;
    quint32 bits = 0;
    int count = 0, width = 9, next = 258;
    std::unordered_map<quint32, int> table;
    const auto put = [&](int code) {
        bits |= quint32(code) << count;
        for (count += width; count >= 8; count -= 8) { packed.append(char(bits & 0xFF)); bits >>= 8; }
    };
    put(clear);
    int prefix = -1;
    for (const char c : std::as_const(pixels)) {

        const int pixel = uchar(c);
        if (prefix < 0) { prefix = pixel; continue; }

        const quint32 key = quint32(prefix) << 8 | quint32(pixel);
        if (const auto it = table.find(key); it != table.end()) { prefix = it->second; continue; }

        put(prefix);
        if (next < 4096) {
            table[key] = next++;
            if (next > (1 << width) && width < 12) width++;
        } else {
            put(clear);
            table.clear();
            width = 9;
            next = 258;
        }
        prefix = pixel;
    }
    if (prefix >= 0) put(prefix);
    put(end);
    if (count > 0) packed.append(char(bits & 0xFF));

    out << quint8(8);
    for (qsizetype i = 0; i < packed.size(); i += 255) {
        const auto n = std::min<qsizetype>(255, packed.size() - i);
        out << quint8(n);
        out.writeRawData(packed.constData() + i, int(n));
    }
    out << quint8(0) << quint8(0x3B);
    return result;
}

QString
imageSuffix(ImageType type)
{
    switch (type) {
        case ImageType::TIFF: return "tiff";
        case ImageType::BMP:  return "bmp";
        case ImageType::GIF:  return "gif";
        case ImageType::JPG:  return "jpg";
        default:              return "png";
    }
}

bool
saveImage(const QImage &image, const QString &path, ImageType type)
{
    if (image.isNull()) return false;

    if (type == ImageType::TIFF || type == ImageType::GIF) {
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) return false;
        file.write(type == ImageType::TIFF ? encodeTiff(image) : encodeGif(image));
        return file.commit();
    }
    return image.convertToFormat(QImage::Format_RGB32).save(path, qPrintable(imageSuffix(type).toUpper()), 95);
}

QString
screenshotFolder()
{
    const QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/Screenshots");
    dir.mkpath(".");
    return dir.path();
}

QStringList
screenshots()
{
    const QDir dir(screenshotFolder());
    QStringList result;
    for (const auto &name : dir.entryList({ "[0-9]*.tiff", "[0-9]*.bmp", "[0-9]*.gif", "[0-9]*.jpg", "[0-9]*.png" },
                                          QDir::Files, QDir::Name)) {
        result.append(dir.filePath(name));
    }
    return result;
}

QString
nextScreenshot(ImageType type)
{
    const auto files = screenshots();
    const int nr = files.isEmpty() ? 0 : QFileInfo(files.last()).completeBaseName().toInt() + 1;
    return QString("%1/%2.%3").arg(screenshotFolder()).arg(nr, 5, 10, QChar('0')).arg(imageSuffix(type));
}
