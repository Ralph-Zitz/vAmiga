// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "vaconfig.h"
#include "DiskExporter.h"
#include <QFileInfo>
#include "MachineSupport.h"
#include "Preferences.h"
#include "FloppyDrive.h"
#include "HardDrive.h"
#include "Volume.h"
#include "FileSystems/Amiga/FileSystem.h"

using namespace vamiga;
using namespace retro::vault;

struct DiskExporter::Images {

    std::unique_ptr<FloppyDiskImage> adf, ext, img;
    std::unique_ptr<HardDiskImage> hdf, hdz;

    // The file system refers to the volume, which refers to one of the images
    std::unique_ptr<Volume> volume;
    std::unique_ptr<amiga::FileSystem> files;

    void mount(const std::function<std::unique_ptr<Volume>()> &make)
    {
        files.reset();
        volume.reset();
        try {
            volume = make();
            files = std::make_unique<amiga::FileSystem>(*volume);
        } catch (const std::exception &) {
            files.reset();      // No compatible file system
        }
    }
};

DiskExporter::DiskExporter(QObject *parent) : QObject(parent) { }
DiskExporter::~DiskExporter() = default;

bool
DiskExporter::open(Machine *m, int nr, bool hardDrive)
{
    close();
    if (!m || nr < 0 || nr > 3) return false;
    machine = m;
    drive = nr;
    images = std::make_unique<Images>();

    // Not every disk can be converted into every format
    const auto convert = [](auto &target, const auto &source, ImageFormat format) {
        try { target = source.exportDisk(format); } catch (const std::exception &) { }
    };
    const auto core = m->core();
    core->suspend();
    if (hardDrive) {
        const auto &hd = core->getHardDrive(nr);
        convert(images->hdf, hd, ImageFormat::HDF);
        convert(images->hdz, hd, ImageFormat::HDZ);
    } else {
        const auto &df = core->getFloppyDrive(nr);
        convert(images->adf, df, ImageFormat::ADF);
        convert(images->ext, df, ImageFormat::EADF);
        convert(images->img, df, ImageFormat::IMG);
    }
    core->resume();

    if (images->adf) {
        images->mount([&] { return std::make_unique<Volume>(*images->adf); });
    }
    selectPartition(images->hdf && images->hdf->numPartitions() == 1 ? 0 : -1);
    return images->hdf || images->adf || images->ext || images->img;
}

void
DiskExporter::close()
{
    images.reset();
    partition = -1;
    Q_EMIT changed();
}

void
DiskExporter::selectPartition(int nr)
{
    partition = nr;
    if (images && images->hdf) {
        if (nr >= 0 && nr < images->hdf->numPartitions()) {
            images->mount([&] { return std::make_unique<Volume>(*images->hdf, images->hdf->partition(nr)); });
        } else {
            images->files.reset();
            images->volume.reset();
        }
    }
    Q_EMIT changed();
}

QString
DiskExporter::title() const
{
    return !images ? QString() : images->hdf ? tr("Amiga Hard Drive") : images->adf ? tr("Amiga Floppy Disk") :
        images->img ? tr("PC Disk") : images->ext ? tr("Extended Amiga Disk") : tr("Unrecognized device");
}

QString
DiskExporter::info() const
{
    if (!images) return {};

    const QString files = images->files
        ? QString::fromUtf8(amiga::FSFormatEnum::help(images->files->getTraits().dos))
        : tr("No compatible file system");
    if (!images->hdf) return files;

    const int count = int(images->hdf->numPartitions());
    if (partition < 0) return count > 1 ? tr("RDB hard drive with %1 partitions").arg(count) : tr("Standard hard drive");
    return tr("Partition %1 out of %2").arg(partition + 1).arg(count) + "\n" + files;
}

QStringList
DiskExporter::partitions() const
{
    QStringList result;
    if (images && images->hdf) {
        result << tr("Entire disk");
        for (int i = 0; i < images->hdf->numPartitions(); i++) result << tr("Partition %1").arg(i + 1);
    }
    return result;
}

QStringList
DiskExporter::formats() const
{
    QStringList result;
    if (!images) return result;
    if (images->hdf) result << "HDF";
    if (images->hdz && partition <= 0 && (partition < 0 || images->hdf->numPartitions() == 1)) result << "HDZ";
    if (images->adf) result << "ADF";
    if (images->ext) result << "Extended ADF";
    if (images->img) result << "IMG" << "IMA";
    if (images->files) result << "Folder";
    return result;
}

QString
DiskExporter::fileName(const QString &format) const
{
    QString name = images && images->files ? QString::fromStdString(images->files->stat().name.cpp_str()) : QString();
    name.replace('/', '_');
    if (name.isEmpty()) name = "Untitled";
    return name + "." + (format == "Extended ADF" ? QString("adf") : format.toLower());
}

QString
DiskExporter::save(const QString &format, const QUrl &url)
{
    if (!images || !machine || !url.isLocalFile()) return tr("There is nothing to export.");
    const QString file = url.toLocalFile();
    const auto path = fsPath(file);

    try {

        if (format == "Folder") {

            if (!images->files) return tr("No compatible file system");
            images->files->exporter.exportFiles(path, true, true);

        } else if (images->hdf) {

            // A volume in the only partition covers the entire disk
            const bool entire = partition < 0 || images->hdf->numPartitions() == 1;
            if (format == "HDZ" && images->hdz) images->hdz->copy(path);
            else if (entire) images->hdf->copy(path);
            else images->hdf->writePartitionToFile(path, partition);

        } else {

            auto *image = format == "ADF" ? images->adf.get() : format == "Extended ADF" ? images->ext.get() : images->img.get();
            if (!image) return tr("The disk cannot be exported in this format.");
            image->copy(path);
            Preferences::instance().addRecent(QString("export%1").arg(drive), file);
        }

    } catch (const std::exception &e) {
        return QString::fromUtf8(e.what());
    }

    // The disk counts as saved now
    const bool partial = images->hdf && partition >= 0 && images->hdf->numPartitions() > 1;
    if (images->hdf) {
        if (!partial) machine->core()->hd[drive]->setFlag(DiskFlags::MODIFIED, false);
    } else {
        machine->core()->df[drive]->setFlag(DiskFlags::MODIFIED, false);
    }
    Q_EMIT machine->drivesChanged();
    return {};
}
