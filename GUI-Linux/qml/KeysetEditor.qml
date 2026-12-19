import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Assigns keys to the actions of an emulated input device
RowLayout {
    id: editor

    required property int keyset
    required property var actions       // [[title, action], ...]
    property int recording: -1

    spacing: 10
    Repeater {
        model: editor.actions
        delegate: ColumnLayout {
            id: entry
            required property var modelData
            readonly property bool active: editor.recording === modelData[1]
            Label { text: entry.modelData[0]; Layout.alignment: Qt.AlignHCenter }
            Button {
                id: button
                implicitWidth: 78
                text: entry.active ? "…" : (prefs.revision, prefs.keyName(editor.keyset, entry.modelData[1])) || "–"
                highlighted: entry.active
                onClicked: { editor.recording = entry.modelData[1]; forceActiveFocus() }
                onActiveFocusChanged: if (!activeFocus && entry.active) editor.recording = -1

                // The keys must not trigger anything else while recording
                Keys.onShortcutOverride: (event) => event.accepted = entry.active
                Keys.onPressed: (event) => {
                    if (!entry.active) return;
                    event.accepted = true;
                    if (event.isAutoRepeat) return;
                    if (event.key !== Qt.Key_Escape) prefs.bindKey(editor.keyset, entry.modelData[1], event.nativeScanCode - 8, app.keyName(event.key, event.text));
                    editor.recording = -1;
                }
            }
        }
    }
    IconButton { symbol: "trash"; tip: "Remove all keys"; onClicked: prefs.clearKeyset(editor.keyset) }
}
