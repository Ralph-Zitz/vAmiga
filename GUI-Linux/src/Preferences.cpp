// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "Preferences.h"
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include "VAmiga.h"
#include <map>

using vamiga::VAmiga;

static const std::map<QString, QString> &
fallbacks()
{
    static const std::map<QString, QString> result = {

        { "General.FullscreenKeepAspectRatio", "0" },
        { "General.FullscreenExitOnEsc", "1" },
        { "General.Fullscreen50Hz", "0" },
        { "General.RetainMouseByClick", "1" },
        { "General.RetainMouseByEntering", "0" },
        { "General.ReleaseMouseByShaking", "1" },
        { "General.EjectWithoutAsking", "0" },
        { "General.CloseWithoutAsking", "0" },
        { "General.PauseInBackground", "0" },

        { "Cap.SnapshotCompressor", "2" },
        { "Cap.SnapshotAutoDelete", "1" },
        { "Cap.ScreenshotFormat", "4" },
        { "Cap.ScreenshotSource", "0" },
        { "Cap.ScreenshotCutout", "0" },
        { "Cap.ScreenshotWidth", "1200" },
        { "Cap.ScreenshotHeight", "900" },

        // Format: key code:action:name
        { "Controls.MouseKeyMap", "" },
        { "Controls.JoyKeyMap1", "103:0:Up,108:1:Down,105:2:Left,106:3:Right,57:4:Space" },
        { "Controls.JoyKeyMap2", "18:0:E,45:1:X,31:2:S,32:3:D,46:4:C" },
        { "Controls.DisconnectKeys", "1" },
        { "Controls.CapsLockWarp", "0" },

        // 0 = Super, 1 = Super + Alt, 2 = none of them
        { "Controls.AmigaKeys", "0" },
        { "Controls.AmigaKeysLock", "0" },

        { "Devices.Schemes", "" },
        { "Peripherals.GameDevice1", "0" },
        { "Peripherals.GameDevice2", "-1" },

        // Names of MIDI devices. The first one is used if nothing is given
        { "Peripherals.MidiOut", "" },
        { "Peripherals.MidiIn", "" },

        { "View.StatusBar", "1" },
        { "View.ToolBar", "1" },
        { "View.ToolBarItems", "settings,inspectors,-,snapshots,-,ports,-,keyboard,-,controls" },
        { "View.Activity", "0" }
    };
    return result;
}

static const char *keysetKeys[] = { "Controls.MouseKeyMap", "Controls.JoyKeyMap1", "Controls.JoyKeyMap2" };

static QSettings
recentFiles()
{
    return QSettings(QFileInfo(Preferences::file()).dir().filePath("recent.ini"), QSettings::IniFormat);
}

Preferences &
Preferences::instance()
{
    static Preferences result;
    return result;
}

Preferences::Preferences()
{
    for (const auto &[key, value] : fallbacks()) {
        VAmiga::defaults.setFallback(key.toStdString(), value.toStdString());
    }
    load();
}

QString
Preferences::file()
{
    const QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation));
    dir.mkpath(".");
    return dir.filePath("vamiga.ini");
}

void
Preferences::load()
{
    VAmiga::defaults.remove();
    if (QFile::exists(file())) {
        try {
            VAmiga::defaults.load(std::filesystem::path(file().toStdU16String()));
        } catch (const std::exception &e) {
            std::fprintf(stderr, "vAmiga: The settings could not be read: %s\n", e.what());
        }
    }
    parseKeysets();
    touch();
    Q_EMIT recentChanged();
}

void
Preferences::save()
{
    try {
        VAmiga::defaults.save(std::filesystem::path(file().toStdU16String()));
    } catch (const std::exception &e) {
        std::fprintf(stderr, "vAmiga: The settings could not be saved: %s\n", e.what());
    }
}

void
Preferences::touch()
{
    m_revision++;
    Q_EMIT changed();
}

QString
Preferences::text(const QString &key) const
{
    try {
        return QString::fromStdString(VAmiga::defaults.getRaw(key.toStdString()));
    } catch (const std::exception &) {
        qWarning("Unknown preference: %s", qPrintable(key));
        return {};
    }
}

int
Preferences::number(const QString &key) const
{
    return text(key).toInt();
}

void
Preferences::set(const QString &key, const QVariant &value)
{
    const QString string = value.typeId() == QMetaType::Bool ? QString(value.toBool() ? "1" : "0") : value.toString();
    if (!fallbacks().contains(key) || text(key) == string) return;

    VAmiga::defaults.set(key.toStdString(), string.toStdString());
    save();
    touch();
}

void
Preferences::reset(const QString &group)
{
    for (const auto &[key, value] : fallbacks()) {
        if (key.startsWith(group + ".")) VAmiga::defaults.remove(key.toStdString());
    }
    parseKeysets();
    save();
    touch();
}

void
Preferences::factoryReset()
{
    VAmiga::defaults.remove();
    parseKeysets();
    save();
    touch();
}

//
// Recently used files
//

QStringList
Preferences::recent(const QString &kind) const
{
    return recentFiles().value(kind).toStringList();
}

void
Preferences::addRecent(const QString &kind, const QString &path)
{
    auto list = recent(kind);
    list.removeAll(path);
    list.prepend(path);
    while (list.size() > 10) list.removeLast();
    recentFiles().setValue(kind, list);
    Q_EMIT recentChanged();
}

void
Preferences::clearRecent(const QString &kind)
{
    recentFiles().remove(kind);
    Q_EMIT recentChanged();
}

//
// Keysets
//

void
Preferences::parseKeysets()
{
    for (int i = 0; i < 3; i++) {

        keysets[i].clear();
        keyNames[i].clear();
        for (const auto &entry : text(keysetKeys[i]).split(',', Qt::SkipEmptyParts)) {
            const auto parts = entry.split(':');
            if (parts.size() != 3) continue;
            keysets[i][parts[0].toInt()] = parts[1].toInt();
            keyNames[i][parts[1].toInt()] = parts[2];
        }
    }
}

void
Preferences::storeKeyset(int keyset)
{
    QStringList entries;
    for (const auto &[key, action] : keysets[keyset].asKeyValueRange()) {
        entries.append(QString("%1:%2:%3").arg(key).arg(action).arg(keyNames[keyset].value(action)));
    }
    entries.sort();
    set(keysetKeys[keyset], entries.join(','));
}

QString
Preferences::keyName(int keyset, int action) const
{
    return keyNames[keyset].value(action);
}

void
Preferences::bindKey(int keyset, int action, int key, const QString &name)
{
    // A key can only have one meaning, and an action can only have one key
    if (const int old = keysets[keyset].value(key, -1); old >= 0) keyNames[keyset].remove(old);
    keysets[keyset].removeIf([=](const auto &it) { return it.value() == action; });

    keysets[keyset][key] = action;
    keyNames[keyset][action] = QString(name).remove(',').remove(':').remove('=').trimmed();
    if (keyNames[keyset][action].isEmpty()) keyNames[keyset][action] = QString("Key %1").arg(key);
    storeKeyset(keyset);
}

void
Preferences::clearKeyset(int keyset)
{
    keysets[keyset].clear();
    keyNames[keyset].clear();
    storeKeyset(keyset);
}
