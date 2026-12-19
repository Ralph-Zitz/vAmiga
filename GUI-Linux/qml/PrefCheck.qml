import QtQuick
import QtQuick.Controls

// Edits a preference that can be switched on and off
CheckBox {
    id: box
    required property string key
    checked: (prefs.revision, prefs.flag(key))
    onToggled: { prefs.set(key, checked); checked = Qt.binding(() => (prefs.revision, prefs.flag(box.key))) }
}
