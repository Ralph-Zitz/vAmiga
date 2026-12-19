import QtQuick
import QtQuick.Controls

// Edits a preference with a fixed set of values: [[text, value], ...]
ComboBox {
    id: combo
    required property string key
    required property var entries
    model: entries.map(e => e[0])
    implicitWidth: 200
    currentIndex: (prefs.revision, entries.findIndex(e => e[1] === prefs.number(key)))
    onActivated: (index) => {
        prefs.set(key, entries[index][1]);
        currentIndex = Qt.binding(() => (prefs.revision, combo.entries.findIndex(e => e[1] === prefs.number(combo.key))));
    }
}
