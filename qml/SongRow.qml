import QtQuick
import QtQuick.Layouts
import Solara

Rectangle {
    id: row
    height: 62
    radius: 14

    property var song: ({})
    property bool current: false
    property bool removable: false
    property bool addable: false

    signal playRequested()
    signal removeRequested()
    signal addRequested()

    color: current ? Theme.glassCard : (rowArea.pressed ? Theme.chipBg : "transparent")
    border.color: rowArea.pressed ? Theme.line : "transparent"
    border.width: 1

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: (row.addable || row.removable) ? 46 : 8
        spacing: 12

        Rectangle {
            width: 42
            height: 42
            radius: 10
            clip: true
            color: Theme.placeholderTop
            border.color: Theme.glassLine
            border.width: 1

            Image {
                id: rowCover
                anchors.fill: parent
                source: row.song.pic || ""
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                cache: true
                visible: source !== "" && status === Image.Ready
            }

            Text {
                anchors.centerIn: parent
                visible: !rowCover.visible
                text: (row.song.name || "·").charAt(0)
                color: Theme.text
                font.pixelSize: 18
                font.bold: true
            }

            Text {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 2
                text: row.current ? "♪" : ""
                color: Theme.accent
                font.pixelSize: 10
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3

            Text {
                Layout.fillWidth: true
                text: row.song.name || ""
                color: row.current ? Theme.accent : Theme.text
                font.pixelSize: 15
                font.bold: row.current
                elide: Text.ElideRight
            }

            Text {
                Layout.fillWidth: true
                text: row.song.artist || ""
                color: Theme.sub
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }
    }

    /* 整行点击：位于列表内容之上，但低于右侧图标 */
    MouseArea {
        id: rowArea
        anchors.fill: parent
        z: 1
        onClicked: row.playRequested()
    }

    Item {
        anchors.right: parent.right
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        width: 38
        height: 38
        z: 2
        visible: row.addable || row.removable

        Icon {
            anchors.centerIn: parent
            kind: row.removable ? "trash" : "plus"
            size: row.removable ? 16 : 15
            tint: row.removable ? Theme.faint : Theme.sub
        }
        MouseArea {
            anchors.fill: parent
            onClicked: {
                if (row.removable)
                    row.removeRequested();
                else
                    row.addRequested();
            }
        }
    }
}
