import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Solara

Drawer {
    id: sheet

    edge: Qt.BottomEdge
    width: parent ? parent.width : 400
    height: parent ? Math.min(parent.height * 0.86, 640) : 600
    modal: true
    padding: 0

    /* 上滑面板用近乎不透明的实体雾面，避免文字与输入框和背后的彩色雾气糊在一起 */
    background: Rectangle {
        y: -24
        width: parent.width
        height: parent.height + 24
        radius: 22
        border.color: Theme.glassLine
        border.width: 1
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#F7FAFF" }
            GradientStop { position: 0.55; color: "#EFF5FE" }
            GradientStop { position: 1.0; color: "#E6EFFC" }
        }

        /* 顶部把手 */
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 32
            width: 38
            height: 4
            radius: 2
            color: Qt.rgba(0.42, 0.52, 0.68, 0.28)
        }
    }

    contentItem: ColumnLayout {
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 12
            Layout.topMargin: 16

            ColumnLayout {
                spacing: 2
                Text {
                    text: "存储与同步"
                    color: Theme.text
                    font.pixelSize: 17
                    font.bold: true
                }
                Text {
                    text: "收藏与播放记录可留在本机，也可同步到 WebDAV 或云数据库"
                    color: Theme.sub
                    font.pixelSize: 11
                }
            }
            Item { Layout.fillWidth: true }
            Item {
                width: 32
                height: 32
                Icon {
                    anchors.centerIn: parent
                    kind: "close"
                    size: 14
                    tint: Theme.sub
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: sheet.close()
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            spacing: 8

            Repeater {
                model: [
                    { "v": "local", "label": "本地" },
                    { "v": "webdav", "label": "WebDAV" },
                    { "v": "cloud", "label": "云数据库" }
                ]
                delegate: Rectangle {
                    Layout.fillWidth: true
                    height: 34
                    radius: 10
                    color: Sync.mode === modelData.v ? Theme.accent : Theme.chipBg
                    border.color: Sync.mode === modelData.v ? "transparent" : Theme.line

                    Text {
                        anchors.centerIn: parent
                        text: modelData.label
                        color: Sync.mode === modelData.v ? "#FFFFFF" : Theme.sub
                        font.pixelSize: 12
                        font.bold: Sync.mode === modelData.v
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: Sync.mode = modelData.v
                    }
                }
            }
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            Layout.topMargin: 4
            clip: true

            ColumnLayout {
                width: sheet.width - 36
                spacing: 8

                Text {
                    visible: Sync.mode === "local"
                    Layout.fillWidth: true
                    text: "所有数据保存在本机 App 私有目录（library.json），卸载应用会一起删除。"
                    color: Theme.sub
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }

                /* WebDAV */
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    visible: Sync.mode === "webdav"

                    Text { text: "WebDAV 目录地址"; color: Theme.sub; font.pixelSize: 11 }
                    TextField {
                        Layout.fillWidth: true
                        text: Sync.webdavUrl
                        placeholderText: "https://dav.jianguoyun.com/dav/solara/"
                        color: Theme.text
                        placeholderTextColor: Theme.faint
                        font.pixelSize: 13
                        background: Rectangle {
                            radius: 10
                            color: Qt.rgba(1, 1, 1, 0.92)
                            border.width: 1
                            border.color: parent.activeFocus ? Theme.accent : Qt.rgba(0.62, 0.70, 0.84, 0.55)
                        }
                        onEditingFinished: Sync.webdavUrl = text
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Text { text: "用户名"; color: Theme.sub; font.pixelSize: 11 }
                            TextField {
                                Layout.fillWidth: true
                                text: Sync.username
                                color: Theme.text
                                font.pixelSize: 13
                                background: Rectangle {
                                    radius: 10
                                    color: Qt.rgba(1, 1, 1, 0.92)
                                    border.width: 1
                                    border.color: parent.activeFocus ? Theme.accent : Qt.rgba(0.62, 0.70, 0.84, 0.55)
                                }
                                onEditingFinished: Sync.username = text
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Text { text: "密码 / 应用密码"; color: Theme.sub; font.pixelSize: 11 }
                            TextField {
                                Layout.fillWidth: true
                                text: Sync.password
                                echoMode: TextInput.Password
                                color: Theme.text
                                font.pixelSize: 13
                                background: Rectangle {
                                    radius: 10
                                    color: Qt.rgba(1, 1, 1, 0.92)
                                    border.width: 1
                                    border.color: parent.activeFocus ? Theme.accent : Qt.rgba(0.62, 0.70, 0.84, 0.55)
                                }
                                onEditingFinished: Sync.password = text
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "上传文件：<目录>/solara-library.json；目录不存在时会自动 MKCOL 创建。"
                        color: Theme.faint
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                    }
                }

                /* 云数据库 */
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    visible: Sync.mode === "cloud"

                    Text { text: "JSON 端点地址（支持 GET / PUT 或 POST）"; color: Theme.sub; font.pixelSize: 11 }
                    TextField {
                        Layout.fillWidth: true
                        text: Sync.cloudUrl
                        placeholderText: "https://your-worker.workers.dev/library"
                        color: Theme.text
                        placeholderTextColor: Theme.faint
                        font.pixelSize: 13
                        background: Rectangle {
                            radius: 10
                            color: Qt.rgba(1, 1, 1, 0.92)
                            border.width: 1
                            border.color: parent.activeFocus ? Theme.accent : Qt.rgba(0.62, 0.70, 0.84, 0.55)
                        }
                        onEditingFinished: Sync.cloudUrl = text
                    }

                    Text { text: "访问令牌（Bearer，可留空）"; color: Theme.sub; font.pixelSize: 11 }
                    TextField {
                        Layout.fillWidth: true
                        text: Sync.cloudToken
                        echoMode: TextInput.Password
                        color: Theme.text
                        font.pixelSize: 13
                        background: Rectangle {
                            radius: 10
                            color: Qt.rgba(1, 1, 1, 0.92)
                            border.width: 1
                            border.color: parent.activeFocus ? Theme.accent : Qt.rgba(0.62, 0.70, 0.84, 0.55)
                        }
                        onEditingFinished: Sync.cloudToken = text
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "适用于自建 Worker / Supabase / 任何能读写 JSON 的接口：上传 PUT（不支持时自动 POST），下载 GET，合并时按 源+歌曲ID 去重。"
                        color: Theme.faint
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            Layout.bottomMargin: 18
            spacing: 8

            Rectangle {
                Layout.fillWidth: true
                height: 36
                radius: 12
                color: Qt.rgba(1, 1, 1, 0.94)
                border.width: 1
                border.color: Theme.accent
                Text {
                    anchors.centerIn: parent
                    text: "测试连接"
                    color: Theme.accent
                    font.pixelSize: 12
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: Sync.test()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 36
                radius: 12
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#6E8FF6" }
                    GradientStop { position: 1.0; color: "#2F56D6" }
                }
                Text {
                    anchors.centerIn: parent
                    text: "保存配置"
                    color: "#FFFFFF"
                    font.pixelSize: 12
                    font.bold: true
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        Sync.save();
                        sheet.close();
                    }
                }
            }
        }
    }
}
