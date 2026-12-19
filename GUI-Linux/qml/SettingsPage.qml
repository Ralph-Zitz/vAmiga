import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Common frame of all pages of the settings window
ScrollView {
    default property alias content: column.data

    contentWidth: availableWidth
    ColumnLayout {
        id: column
        width: parent.width
        spacing: 14
    }
}
