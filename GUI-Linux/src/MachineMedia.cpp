// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

// Disks, hard drives, ROMs, snapshots, workspaces, and scripts

#include "Machine.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLocale>
#include <QStandardPaths>
#include "MachineSupport.h"
#include "ImageStore.h"
#include "Preferences.h"
#include "Snapshot.h"
#include "RomManager.h"
#include <algorithm>

using namespace vamiga;
using retro::vault::RomManager;
using retro::vault::amiga::BootBlockId;
using retro::vault::amiga::FSFormat;

static constexpr size_t maxSnapshots = 16;

static bool validDrive(int nr) { return nr >= 0 && nr < 4; }
static FSFormat format(int nr) { return nr == 1 ? FSFormat::OFS : nr == 2 ? FSFormat::FFS : FSFormat::NODOS; }

QString
romPath(const QString &name)
{
    const QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/Roms");
    dir.mkpath(".");
    return name.isEmpty() ? dir.path() : dir.filePath(name);
}

//
// Opening files
//

QString
Machine::fileKind(const QString &path)
{
    const QFileInfo info(path);
    const QString suffix = info.suffix().toLower();

    if (suffix == "vamiga") return "workspace";
    if (suffix == "vasnap") return "snapshot";
    if (suffix == "retrosh") return "script";
    if (suffix == "hdf" || suffix == "hdz") return "hd";
    if (suffix == "rom" || suffix == "bin") return "rom";
    return "floppy";
}

void
Machine::openFile(const QUrl &url)
{
    if (!url.isLocalFile()) return;
    const QString kind = fileKind(url.toLocalFile());

    if (kind == "workspace") openWorkspace(url);
    else if (kind == "snapshot") loadSnapshot(url);
    else if (kind == "script") runScript(url);
    else if (kind == "hd") attachHardDrive(0, url);
    else if (kind == "rom") loadRom(url);
    else insertDisk(0, url);
}

void
Machine::runScript(const QUrl &url)
{
    attempt(tr("The script could not be run"), [&] { emu->retroShell.execScriptAsync(fsPath(url.toLocalFile())); });
}

//
// Floppy drives
//

QVariantList
Machine::drives() const
{
    QVariantList result;

    for (int i = 0; i < 4; i++) {

        const auto info = emu->df[i]->getInfo();
        result.append(QVariantMap {
            { "nr", i },
            { "connected", info.isConnected },
            { "hasDisk", info.hasDisk },
            { "modified", info.hasModifiedDisk },
            { "writeProtected", info.hasProtectedDisk },
            { "motor", info.motor },
            { "writing", info.writing },
            { "cylinder", int(info.head.cylinder) },
            { "name", info.hasDisk ? diskNames[size_t(i)] : QString() }
        });
    }
    return result;
}

QString
Machine::unsavedFloppies(int nr) const
{
    if (Preferences::instance().flag("General.EjectWithoutAsking")) return {};

    QStringList names;
    for (int i = 0; i < 4; i++) {
        if ((nr < 0 || nr == i) && emu->df[i]->getInfo().hasModifiedDisk) names.append(QString("df%1").arg(i));
    }
    return names.isEmpty() ? QString() : names.size() == 1 ?
        tr("Drive %1 contains an unsaved disk.").arg(names[0]) :
        tr("Drives %1 contain unsaved disks.").arg(names.join(", "));
}

void
Machine::insertDisk(int nr, const QUrl &url)
{
    if (!validDrive(nr) || !url.isLocalFile()) return;

    // The outcome is reported by a DISK_INSERT message
    const QString path = url.toLocalFile();
    pendingDisks[size_t(nr)] = path;
    pendingNames[size_t(nr)] = QFileInfo(path).completeBaseName();
    emu->df[nr]->insertAsync(fsPath(path), false);
}

void
Machine::diskInserted(int nr)
{
    // The core does not know where a disk comes from
    diskNames[size_t(nr)] = std::exchange(pendingNames[size_t(nr)], QString());
    const QString path = std::exchange(pendingDisks[size_t(nr)], QString());
    if (path.isEmpty()) return;

    auto &prefs = Preferences::instance();
    prefs.addRecent("floppy", path);

    // Suggest to write the disk back to where it came from
    prefs.clearRecent(QString("export%1").arg(nr));
    if (QFileInfo(path).suffix().toLower() == "adf") prefs.addRecent(QString("export%1").arg(nr), path);
}

void
Machine::ejectDisk(int nr)
{
    if (!validDrive(nr)) return;
    attempt(tr("The disk could not be ejected"), [&] { emu->df[nr]->ejectDisk(); });
    Preferences::instance().clearRecent(QString("export%1").arg(nr));
}

bool
Machine::newDisk(int nr, int fileSystem, int bootBlock, const QString &name, const QUrl &folder)
{
    if (!validDrive(nr)) return false;

    pendingDisks[size_t(nr)].clear();
    pendingNames[size_t(nr)] = name;
    const bool ok = attempt(tr("The disk could not be inserted"), [&] {
        const auto path = folder.isEmpty() ? std::filesystem::path() : fsPath(folder.toLocalFile());
        emu->df[nr]->insertBlankDisk(format(fileSystem), BootBlockId(bootBlock), name.toStdString(), path);
    });
    if (ok) Preferences::instance().clearRecent(QString("export%1").arg(nr));
    return ok;
}

void
Machine::exportDiskTo(int nr, const QString &path)
{
    if (!validDrive(nr)) return;

    const bool ok = attempt(tr("The disk could not be exported to %1").arg(path), [&] {
        emu->df[nr]->writeToFile(fsPath(path));
        emu->df[nr]->setFlag(DiskFlags::MODIFIED, false);
    });
    if (ok) Preferences::instance().addRecent(QString("export%1").arg(nr), path);
    Q_EMIT drivesChanged();
}

void
Machine::setWriteProtected(int nr, bool value)
{
    if (validDrive(nr)) emu->df[nr]->setFlag(DiskFlags::PROTECTED, value);
    Q_EMIT drivesChanged();
}

//
// Hard drives
//

QVariantList
Machine::hardDrives() const
{
    QVariantList result;

    for (int i = 0; i < 4; i++) {

        const auto info = emu->hd[i]->getInfo();
        const QString path = info.hasDisk ? fromPath(emu->hd[i]->path()) : QString();
        result.append(QVariantMap {
            { "nr", i },
            { "connected", info.isConnected },
            { "hasDisk", info.hasDisk },
            { "modified", info.hasModifiedDisk },
            { "dirty", info.dirty },
            { "writeProtected", info.hasProtectedDisk },
            { "bootable", emu->hd[i]->getFlag(DiskFlags::BOOTABLE) },
            { "writeThrough", emu->get(Opt::HDR_WRITE_THROUGH, i) != i64(WriteThroughMode::NEVER) },
            { "reading", info.state == HardDriveState::READING },
            { "writing", info.state == HardDriveState::WRITING },
            { "cylinder", int(info.head.cylinder) },
            { "path", path },
            { "name", QFileInfo(path).completeBaseName() }
        });
    }
    return result;
}

QString
Machine::unsavedHardDrives(int nr) const
{
    if (Preferences::instance().flag("General.EjectWithoutAsking")) return {};

    QStringList names;
    for (int i = 0; i < 4; i++) {

        // Changes are safe if they have been written back to the image file
        const auto info = emu->hd[i]->getInfo();
        if ((nr >= 0 && nr != i) || !info.hasModifiedDisk) continue;
        if (!emu->hd[i]->path().empty() && !info.dirty) continue;
        names.append(QString("hd%1").arg(i));
    }
    return names.isEmpty() ? QString() : names.size() == 1 ?
        tr("Hard drive %1 contains an unsaved disk.").arg(names[0]) :
        tr("Hard drives %1 contain unsaved disks.").arg(names.join(", "));
}

// Performs an action that requires the machine to be switched off
void
Machine::restarting(const QString &title, const std::function<void()> &fn)
{
    const bool wasPowered = powered();

    attempt(title, [&] {
        emu->powerOff();
        fn();
    });
    if (wasPowered && !powered()) togglePower();

    Q_EMIT drivesChanged();
    Q_EMIT optionsChanged();
    Q_EMIT stateChanged();
}

bool
Machine::newHardDrive(int nr, int c, int h, int s, int fileSystem, const QString &name, const QUrl &folder)
{
    if (!validDrive(nr)) return false;

    bool ok = false;
    restarting(tr("The hard drive could not be attached"), [&] {
        emu->set(Opt::HDC_CONNECT, true, nr);
        emu->hd[nr]->attach(c, h, s, 512);
        emu->hd[nr]->format(format(fileSystem), name.toStdString());
        if (!folder.isEmpty()) emu->hd[nr]->importFolder(fsPath(folder.toLocalFile()));
        ok = true;
    });
    return ok;
}

void
Machine::attachHardDrive(int nr, const QUrl &url)
{
    if (!validDrive(nr) || !url.isLocalFile()) return;

    const QString path = url.toLocalFile();
    restarting(tr("The hard drive could not be attached"), [&] {

        const bool wasConnected = emu->get(Opt::HDC_CONNECT, nr) != 0;
        emu->set(Opt::HDC_CONNECT, true, nr);
        try {
            emu->hd[nr]->attach(fsPath(path));
        } catch (...) {
            if (!wasConnected) emu->set(Opt::HDC_CONNECT, false, nr);
            throw;
        }
        Preferences::instance().addRecent("hd", path);
    });
}

void
Machine::detachHardDrive(int nr)
{
    if (!validDrive(nr)) return;
    restarting(tr("The hard drive could not be detached"), [&] { emu->set(Opt::HDC_CONNECT, false, nr); });
}

void
Machine::keepInMemory(int nr)
{
    if (!validDrive(nr)) return;
    attempt(tr("The hard drive could not be loaded into memory"), [&] { emu->hd[nr]->loadIntoMemory(); });
    Q_EMIT drivesChanged();
}

void
Machine::keepInFile(int nr, const QUrl &url)
{
    if (!validDrive(nr) || !url.isLocalFile()) return;

    attempt(tr("The hard drive could not be saved"), [&] {
        emu->hd[nr]->saveAs(fsPath(url.toLocalFile()));
        Preferences::instance().addRecent("hd", url.toLocalFile());
    });
    Q_EMIT drivesChanged();
}

void
Machine::persistHardDrive(int nr)
{
    if (!validDrive(nr)) return;
    attempt(tr("The hard drive could not be saved"), [&] { emu->hd[nr]->persist(); });
    Q_EMIT drivesChanged();
}

void
Machine::setHardDriveProtected(int nr, bool value)
{
    if (validDrive(nr)) emu->hd[nr]->setFlag(DiskFlags::PROTECTED, value);
    Q_EMIT drivesChanged();
}

void
Machine::setBootable(int nr, bool value)
{
    if (validDrive(nr)) emu->hd[nr]->setFlag(DiskFlags::BOOTABLE, value);
    Q_EMIT drivesChanged();
}

void
Machine::setWriteThrough(int nr, bool value)
{
    if (!validDrive(nr)) return;
    attempt(tr("The setting could not be changed"), [&] {
        emu->set(Opt::HDR_WRITE_THROUGH, i64(value ? WriteThroughMode::ON_IDLE : WriteThroughMode::NEVER), nr);
    });
    Q_EMIT drivesChanged();
}

QVariantMap
Machine::geometry(int nr) const
{
    if (!validDrive(nr)) return {};

    const auto traits = emu->hd[nr]->getTraits();
    QVariantList choices;
    for (const auto &[c, h, s] : emu->hd[nr]->geometries(traits.blocks)) {
        choices.append(QVariantMap { { "text", QString("%1 - %2 - %3").arg(c).arg(h).arg(s) },
                                     { "c", int(c) }, { "h", int(h) }, { "s", int(s) } });
    }
    return {
        { "c", int(traits.cylinders) }, { "h", int(traits.heads) }, { "s", int(traits.sectors) },
        { "bsize", int(traits.bsize) }, { "bytes", qint64(traits.bytes) },
        { "vendor", QString::fromUtf8(traits.diskVendor) }, { "product", QString::fromUtf8(traits.diskProduct) },
        { "choices", choices }, { "bootable", emu->hd[nr]->getFlag(DiskFlags::BOOTABLE) }
    };
}

bool
Machine::changeGeometry(int nr, int c, int h, int s)
{
    if (!validDrive(nr)) return false;
    return attempt(tr("The geometry could not be changed"), [&] { emu->hd[nr]->changeGeometry(c, h, s); });
}

//
// ROMs
//

void
Machine::exchangeRom(const std::function<void()> &fn)
{
    // ROMs can only be exchanged while the machine is switched off
    const bool ok = attempt(tr("The ROM could not be loaded"), [&] {
        emu->powerOff();
        fn();
    });
    if (ok) saveRoms();

    Q_EMIT romChanged();
    Q_EMIT stateChanged();
    Q_EMIT optionsChanged();
}

void
Machine::loadRom(const QUrl &url, bool extension)
{
    if (!url.isLocalFile()) return;

    const auto path = fsPath(url.toLocalFile());
    exchangeRom([&] { if (extension) emu->mem.loadExt(path); else emu->mem.loadRom(path); });
    if (hasRom() && !powered()) togglePower();
}

void
Machine::installAros()
{
    installBundledRom("aros-20250219");
}

void
Machine::installBundledRom(const QString &name)
{
    const auto read = [](const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    const QByteArray rom = read(QString(":/roms/%1-rom.bin").arg(name));
    const QByteArray ext = read(QString(":/roms/%1-ext.bin").arg(name));
    if (rom.isEmpty()) { qWarning("Unknown ROM: %s", qPrintable(name)); return; }

    exchangeRom([&] {

        emu->mem.loadRom(reinterpret_cast<const u8 *>(rom.constData()), rom.size());
        if (ext.isEmpty()) {
            emu->mem.deleteExt();
        } else {
            emu->mem.loadExt(reinterpret_cast<const u8 *>(ext.constData()), ext.size());
            emu->set(Opt::MEM_EXT_START, 0xE0);
        }

        // AROS needs at least 1 MB of memory
        const auto ram = emu->get(Opt::MEM_CHIP_RAM) + emu->get(Opt::MEM_SLOW_RAM) + emu->get(Opt::MEM_FAST_RAM);
        if (name.startsWith("aros") && ram < 1024) emu->set(Opt::MEM_SLOW_RAM, 512);
    });
    if (hasRom() && !powered()) togglePower();
}

void
Machine::removeRom(bool extension)
{
    exchangeRom([&] { if (extension) emu->mem.deleteExt(); else emu->mem.deleteRom(); });
}

void
Machine::saveRoms()
{
    attempt(tr("The ROM could not be stored for the next session"), [&] {

        const auto &config = emu->mem.getConfig();
        QFile::remove(romPath("rom.bin"));
        QFile::remove(romPath("ext.bin"));
        if (config.romSize > 0) emu->mem.saveRom(fsPath(romPath("rom.bin")));
        if (config.extSize > 0) emu->mem.saveExt(fsPath(romPath("ext.bin")));
    });
}

QVariantMap
Machine::romInfo(bool extension) const
{
    using namespace retro::vault;

    const auto traits = extension ? emu->mem.getExtTraits() : emu->mem.getRomTraits();
    const auto &config = emu->mem.getConfig();
    const bool installed = (extension ? config.extSize : config.romSize) > 0;
    const QString date = QString::fromStdString(RomDateToString(traits.released));
    const bool known = RomManager::shared().isKnownCRC32(traits.crc);

    return {
        { "installed", installed },
        { "known", known },
        { "title", installed ? QString::fromUtf8(traits.title) : tr("None") },
        { "revision", known ? QString::fromUtf8(traits.revision) : QString("CRC32: 0x%1").arg(traits.crc, 8, 16, QChar('0')) },
        { "released", date },
        { "type", installed ? QString::fromUtf8(RomTypeEnum::help(traits.type)) : QString() },
        { "patched", (traits.flags & RomFlags::Patched) != 0 },
        { "relocated", (traits.flags & RomFlags::Relocated) != 0 }
    };
}

static bool
isLibraryRom(const std::filesystem::path &path)
{
    return path.filename() != "rom.bin" && path.filename() != "ext.bin";
}

QUrl
Machine::romFolder() const
{
    return QUrl::fromLocalFile(romPath());
}

// Lists all known ROMs in the app's ROM folder
QVariantList
Machine::romLibrary(bool extension) const
{
    using namespace retro::vault;

    auto &manager = RomManager::shared();
    manager.clearFolderList();
    manager.addFolder(fsPath(romPath()));
    manager.scanFolders(isLibraryRom);

    QVariantList result;
    const auto roms = manager.getRoms([&](const RomTraits &t) {
        return t.platform == RomPlatform::Amiga && (t.type == RomType::AMIGA_EXTROM) == extension;
    });
    for (const auto &traits : roms) {
        if (const auto path = manager.getRomCRC32(traits.crc)) {
            result.append(QVariantMap {
                { "title", QString("%1 %2").arg(QString::fromUtf8(traits.title), QString::fromUtf8(traits.revision)).trimmed() },
                { "url", QUrl::fromLocalFile(fromPath(*path)) }
            });
        }
    }
    return result;
}

//
// Snapshots
//

QVariantList
Machine::snapshots() const
{
    QVariantList result;

    for (const auto &[snapshot, id] : storedSnapshots) {

        const auto taken = QDateTime::fromSecsSinceEpoch(snapshot->timestamp());
        result.append(QVariantMap {
            { "image", ImageStore::url(QString("snapshot%1").arg(id)) },
            { "time", taken.toString("HH:mm:ss") },
            { "taken", taken },
            { "size", QString("%1 MB").arg(double(snapshot->getSize()) / 1048576.0, 0, 'f', 2) },
            { "compressor", snapshot->isCompressed() ? QString::fromUtf8(utl::CompressorEnum::key(snapshot->compressor())) : QString() }
        });
    }
    return result;
}

void
Machine::appendSnapshot(std::shared_ptr<Snapshot> snapshot)
{
    static int nextId = 0;
    if (!snapshot) return;

    if (storedSnapshots.size() >= maxSnapshots) {
        if (!Preferences::instance().flag("Cap.SnapshotAutoDelete")) {
            Q_EMIT failed(tr("The snapshot could not be taken"),
                          tr("The snapshot storage is full. Delete a snapshot first, or allow vAmiga to delete the oldest one."));
            return;
        }
        deleteSnapshot(0);
    }

    // The preview image is part of the file header
    const auto [w, h] = snapshot->previewImageSize();
    const auto *data = reinterpret_cast<const uchar *>(snapshot->previewImageData());
    const int id = nextId++;
    if (data && w > 0 && h > 0) {
        ImageStore::put(QString("snapshot%1").arg(id), QImage(data, int(w), int(h), QImage::Format_RGBX8888).copy());
    }
    storedSnapshots.push_back({ std::move(snapshot), id });
    Q_EMIT snapshotsChanged();
}

bool
Machine::takeSnapshot()
{
    if (!powered()) return false;

    const auto count = storedSnapshots.empty() ? -1 : storedSnapshots.back().id;
    attempt(tr("The snapshot could not be taken"), [&] {
        const auto compressor = utl::Compressor(Preferences::instance().number("Cap.SnapshotCompressor"));
        appendSnapshot(emu->amiga.takeSnapshot(compressor));
    });
    const bool ok = !storedSnapshots.empty() && storedSnapshots.back().id != count;
    if (ok) Q_EMIT flash();
    return ok;
}

bool
Machine::restoreSnapshot(int index)
{
    const int count = int(storedSnapshots.size());
    if (index < 0) index = count - 1;
    if (index < 0 || index >= count) return false;

    return attempt(tr("The snapshot could not be restored"), [&] {
        emu->amiga.loadSnapshot(*storedSnapshots[size_t(index)].data);
        diskNames = {};
    });
}

void
Machine::deleteSnapshot(int index)
{
    if (index < 0 || index >= int(storedSnapshots.size())) return;

    ImageStore::remove(QString("snapshot%1").arg(storedSnapshots[size_t(index)].id));
    storedSnapshots.erase(storedSnapshots.begin() + index);
    Q_EMIT snapshotsChanged();
}

void
Machine::loadSnapshot(const QUrl &url)
{
    if (!url.isLocalFile()) return;
    attempt(tr("The snapshot could not be restored"), [&] {
        emu->amiga.loadSnapshot(fsPath(url.toLocalFile()));
        diskNames = {};
    });
}

void
Machine::saveSnapshot(const QUrl &url)
{
    if (!url.isLocalFile()) return;
    attempt(tr("The snapshot could not be saved"), [&] {
        emu->amiga.saveSnapshot(fsPath(url.toLocalFile()),
                                utl::Compressor(Preferences::instance().number("Cap.SnapshotCompressor")));
    });
}

//
// Workspaces
//

void
Machine::openWorkspace(const QUrl &url)
{
    if (!url.isLocalFile()) return;

    QString path = url.toLocalFile();
    while (path.size() > 1 && path.endsWith('/')) path.chop(1);
    if (!QFileInfo(path).isDir() || !QFile::exists(path + "/config.retrosh")) {
        Q_EMIT failed(tr("The workspace could not be opened"), tr("%1 is not a workspace.").arg(path));
        return;
    }
    if (attempt(tr("The workspace could not be opened"), [&] { emu->amiga.loadWorkspace(fsPath(path)); })) {
        workspace = path;
        Preferences::instance().addRecent("workspace", path);
        Q_EMIT workspaceChanged();
    }
}

static void
saveMachineDescription(VAmiga &emu, const QString &path)
{
    // The macOS app shows this information in the Finder's preview
    const auto agnus = AgnusRevision(emu.get(Opt::AGNUS_REVISION));
    const auto chipset = [](bool ocs, bool aga) { return QString(ocs ? "OCS" : aga ? "AGA" : "ECS"); };
    const auto denise = DeniseRev(emu.get(Opt::DENISE_REVISION));
    QString model = "2000";
    switch (MotherboardModel(emu.get(Opt::MOBO_MODEL))) {
        case MotherboardModel::A500:  model = "500"; break;
        case MotherboardModel::A500P: model = "500+"; break;
        case MotherboardModel::A600:  model = "600"; break;
        case MotherboardModel::A1000: model = "1000"; break;
        case MotherboardModel::A1200: model = "1200"; break;
        case MotherboardModel::A3000: model = "3000"; break;
        case MotherboardModel::A4000: model = "4000"; break;
        default: break;
    }
    const auto text = [](const QString &key, const QString &value) {
        return QString("\t<key>%1</key>\n\t<string>%2</string>\n").arg(key, value.toHtmlEscaped());
    };
    const auto number = [&](const QString &key, Opt opt) {
        return QString("\t<key>%1</key>\n\t<integer>%2</integer>\n").arg(key).arg(emu.get(opt));
    };
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return;
    file.write(("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                "<plist version=\"1.0\">\n<dict>\n"
                + text("Model", "Commodore Amiga " + model)
                + text("Kickstart", QString::fromUtf8(emu.mem.getRomTraits().title))
                + text("Agnus", chipset(agnus == AgnusRevision::OCS || agnus == AgnusRevision::OCS_OLD, agnus == AgnusRevision::AGA))
                + text("Denise", chipset(denise == DeniseRev::OCS, denise == DeniseRev::AGA))
                + number("Chip", Opt::MEM_CHIP_RAM) + number("Slow", Opt::MEM_SLOW_RAM) + number("Fast", Opt::MEM_FAST_RAM)
                + text("Version", QString::fromStdString(VAmiga::version()))
                + "</dict>\n</plist>\n").toUtf8());
}

void
Machine::saveWorkspace(const QUrl &url)
{
    if (!url.isLocalFile()) return;

    QString path = url.toLocalFile();
    while (path.size() > 1 && path.endsWith('/')) path.chop(1);
    if (!path.endsWith(".vamiga", Qt::CaseInsensitive)) path += ".vamiga";

    // The file dialog may have left an empty file behind
    if (const QFileInfo info(path); info.isFile() && info.size() == 0) QFile::remove(path);
    if (!QDir().mkpath(path)) {
        Q_EMIT failed(tr("The workspace could not be saved"), tr("The folder %1 could not be created.").arg(path));
        return;
    }

    // The outcome is reported by a WORKSPACE_SAVED message
    pendingWorkspace = path;
    emu->amiga.saveWorkspaceAsync(fsPath(path));
    saveMachineDescription(*emu, path + "/machine.plist");
}

//
// Pictures
//

QImage
Machine::texture(int lines) const
{
    constexpr int width = int(Tex::width), height = int(Tex::height);
    QImage result(width, height * lines, QImage::Format_RGBX8888);

    isize nr;
    bool lof, prevlof;
    emu->videoPort.lockTexture();
    const auto *pixels = reinterpret_cast<const uchar *>(emu->videoPort.getTexture(&nr, &lof, &prevlof));
    for (int y = 0; y < height; y++) {
        for (int i = 0; i < lines; i++) {
            std::copy_n(pixels + size_t(y) * width * 4, width * 4, result.scanLine(y * lines + i));
        }
    }
    emu->videoPort.unlockTexture();
    return result;
}

bool
Machine::saveTexture(const QString &path)
{
    return attempt(tr("The picture could not be saved"), [&] { emu->videoPort.saveTexture(fsPath(path)); });
}
