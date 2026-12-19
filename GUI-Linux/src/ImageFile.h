// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QImage>
#include <QString>

// Image formats for screenshots (with the numbers used by the macOS app)
enum class ImageType { TIFF, BMP, GIF, JPG, PNG };

/* Saves a picture. GIF files are written without the help of Qt, because Qt can
 * only read them. TIFF files are written directly, too, because the required
 * plugin is not installed everywhere.
 */
bool saveImage(const QImage &image, const QString &path, ImageType type);

// The name suffix of an image type
QString imageSuffix(ImageType type);

// Screenshots are numbered files in the app's data folder
QString screenshotFolder();
QStringList screenshots();
QString nextScreenshot(ImageType type);
