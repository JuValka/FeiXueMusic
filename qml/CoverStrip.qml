import QtQuick
import QtQuick.Layouts
import Solara

/** 封面横向滑动条（最近播放 / 收藏共用） */
Item {
    id: strip

    property var items: []
    property string emptyText: "还没有内容"

    signal playRequested(int index)

    implicitHeight: 152

    ListView {
        id: list
        anchors.fill: parent
        orientation: ListView.Horizontal
        spacing: 12
        clip: true
        model: strip.items
        boundsBehavior: Flickable.StopAtBounds

        delegate: Item {
            width: 112
            height: list.height

            Rectangle {
                width: 112
                height: 112
                radius: 18
                color: Theme.placeholderTop
                border.color: Qt.rgba(1, 1, 1, 0.75)
                border.width: 1
                clip: true

                Image {
                    id: tileCover
                    anchors.fill: parent
                    source: modelData.pic || ""
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    cache: true
                    visible: source !== "" && status === Image.Ready
                }

                Text {
                    anchors.centerIn: parent
                    visible: !tileCover.visible
                    text: (modelData.name || "?").charAt(0)
                    color: Theme.sub
                    font.pixelSize: 26
                    font.bold: true
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 26
                    visible: Player.currentSong.id === modelData.id
                    color: Qt.rgba(0.10, 0.16, 0.28, 0.42)
                    Text {
                        anchors.centerIn: parent
                        text: "正在播放"
                        color: "#FFFFFF"
                        font.pixelSize: 9
                    }
                }
            }

            Text {
                anchors.top: parent.top
                anchors.topMargin: 118
                width: parent.width
                text: modelData.name || ""
                color: Theme.text
                font.pixelSize: 11
                elide: Text.ElideRight
            }
            Text {
                anchors.top: parent.top
                anchors.topMargin: 134
                width: parent.width
                text: modelData.artist || ""
                color: Theme.faint
                font.pixelSize: 9
                elide: Text.ElideRight
            }

            MouseArea {
                anchors.fill: parent
                onClicked: strip.playRequested(index)
            }
        }

        Text {
            anchors.centerIn: parent
            visible: strip.items.length === 0
            text: strip.emptyText
            color: Theme.faint
            font.pixelSize: 12
            horizontalAlignment: Text.AlignHCenter
        }
    }
}
