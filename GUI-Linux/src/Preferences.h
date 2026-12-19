// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariant>

/* The preferences of the GUI. They live in the same file as the saved options
 * of the emulator core (see VAmiga::defaults) and use the keys of the macOS app.
 * Changes are written to disk at once. All windows share one instance, which is
 * available as "prefs" in QML. Bindings must refer to 'revision' to be updated.
 */
class Preferences : public QObject {

    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:

    // The input devices that can be emulated with the keyboard
    enum Keyset { MOUSE_KEYS, JOY_KEYS_1, JOY_KEYS_2 };
    Q_ENUM(Keyset)

    static Preferences &instance();
    static QString file();

    int revision() const { return m_revision; }

    // Reads the file (missing values are replaced by the defaults)
    void load();
    void save();

    Q_INVOKABLE bool flag(const QString &key) const { return number(key) != 0; }
    Q_INVOKABLE int number(const QString &key) const;
    Q_INVOKABLE QString text(const QString &key) const;
    Q_INVOKABLE void set(const QString &key, const QVariant &value);

    // Restores the default values of all GUI keys in a group, e.g., "General"
    Q_INVOKABLE void reset(const QString &group);

    // Deletes all settings, including those of the emulator core
    void factoryReset();

    // Recently used files. Kinds: "floppy", "hd", "workspace", "export0" ... "export3"
    Q_INVOKABLE QStringList recent(const QString &kind) const;
    Q_INVOKABLE void addRecent(const QString &kind, const QString &path);
    Q_INVOKABLE void clearRecent(const QString &kind);

    // Keysets. Keys are Linux key codes, actions are values of type GamePadAction
    int keysetAction(int keyset, int key) const { return keysets[keyset].value(key, -1); }
    Q_INVOKABLE QString keyName(int keyset, int action) const;
    Q_INVOKABLE void bindKey(int keyset, int action, int key, const QString &name);
    Q_INVOKABLE void clearKeyset(int keyset);

Q_SIGNALS:

    void changed();
    void recentChanged();

private:

    Preferences();
    void parseKeysets();
    void storeKeyset(int keyset);
    void touch();

    int m_revision = 0;
    QHash<int, int> keysets[3];
    QHash<int, QString> keyNames[3];
};
