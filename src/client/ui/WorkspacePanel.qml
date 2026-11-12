/**
* @file    WorkspacePanel.qml
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   右侧工作区
*
* 展示版本、默认接收路径与接收状态三项只读信息。全部内容来自控制器
* 属性绑定，窗口不自行推断业务状态，也不触发任何文件操作。
*/

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import cqnu.gridyard.client 1.0
import "../utils/Style.js" as Style

Rectangle {
    id: workspace

    color: Style.Color.pageBg

    // 顶部信息条：产品名与版本由应用对象给出，随版本声明变化
    Item {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: Style.Space.xl
        anchors.rightMargin: Style.Space.xl
        anchors.topMargin: Style.Space.xl
        height: Style.Size.headerHeight

        Label {
            id: productName
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("鸽邮 GridYard")
            color: Style.Color.textMain
            font.pixelSize: Style.Type.title
            font.bold: true
        }

        Label {
            id: versionLabel
            objectName: "versionLabel"
            anchors.left: productName.right
            anchors.leftMargin: Style.Space.sm
            anchors.baseline: productName.baseline
            text: "v" + AppController.applicationVersion
            color: Style.Color.textWeakStrong
            font.pixelSize: Style.Type.caption
        }
    }

    Button {
        anchors.right: header.right
        anchors.verticalCenter: header.verticalCenter
        text: qsTr("设置")
        onClicked: settings.open()
    }

    Dialog {
        id: settings
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("设置")
        standardButtons: Dialog.Cancel

        Column {
            spacing: Style.Space.md
            width: 420
            SettingsCard {
                width: parent.width

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Style.Space.lg

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Style.Space.xs

                        Label {
                            text: qsTr("开发者模式")
                            font.pixelSize: Style.Type.heading
                            font.bold: true
                            color: Style.Color.textMain
                        }
                        Label {
                            text: qsTr("开启后可直接拉起一个隔离实例，数据与端口互不影响。\n开关只控制本入口，不改变当前实例。")
                            color: Style.Color.textMuted
                            font.pixelSize: Style.Type.body
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                            HoverHandler { id: developerDescHover }
                            ToolTip.text: qsTr("命令行可用 --instance=N（N 为实例号，端口偏移，窗口标题带 #N 标识）。详细说明见项目 README 的核心特性。")
                            ToolTip.delay: 500
                            ToolTip.visible: developerDescHover.hovered
                        }
                    }
                    AppSwitch {
                        id: developerSwitch
                        objectName: "developerSwitch"
                        checked: AppController.developerEnabled
                        Accessible.name: qsTr("启用开发者模式")
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: Style.Color.borderSoft
                    visible: AppController.developerEnabled
                }
                Button {
                    Material.elevation: 0
                    objectName: "launchDeveloperButton"
                    visible: AppController.developerEnabled
                    text: qsTr("启动新实例")
                    onClicked: settingsHint.text = AppController.launchDeveloperInstance()
                }
                Connections {
                    target: AppController
                    function onDeveloperLaunchResult(message) { settingsHint.text = message }
                }
                Label {
                    id: settingsHint
                    Layout.fillWidth: true
                    visible: text.length > 0
                    color: Style.Color.warning
                    font.pixelSize: Style.Type.caption
                    wrapMode: Text.Wrap
                }
            }
            Button {
                objectName: "saveDeveloperButton"
                text: qsTr("保存更改")
                onClicked: settingsHint.text = AppController.saveDeveloperEnabled(developerSwitch.checked)
            }
            Label {
                text: AppController.networkStatus
                width: parent.width
                wrapMode: Text.Wrap
            }
            Label {
                text: AppController.resourcePaths
                width: parent.width
                wrapMode: Text.WrapAnywhere
            }
        }
    }

    // 信息卡：接收路径与检查状态成组展示，组间统一间距
    Rectangle {
        id: infoCard
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.leftMargin: Style.Space.xl
        anchors.rightMargin: Style.Space.xl
        anchors.topMargin: Style.Space.md
        height: infoColumn.implicitHeight + Style.Space.lg * 2
        radius: Style.Radius.lg
        color: Style.Color.window
        border.color: Style.Color.border
        border.width: Style.Size.hairline

        Column {
            id: infoColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Style.Space.lg
            anchors.rightMargin: Style.Space.lg
            spacing: Style.Space.md

            Label {
                text: qsTr("接收目录")
                color: Style.Color.textMain
                font.pixelSize: Style.Type.heading
                font.bold: true
            }

            // 路径行：长路径按容器宽度省略，完整值仍由绑定提供
            Column {
                width: parent.width
                spacing: Style.Space.xs

                Label {
                    text: qsTr("默认路径")
                    color: Style.Color.textMuted
                    font.pixelSize: Style.Type.caption
                }

                Label {
                    id: receivePathLabel
                    objectName: "receivePathLabel"
                    width: parent.width
                    text: AppController.receiveRootPath
                    color: Style.Color.textSecondary
                    font.pixelSize: Style.Type.body
                    elide: Text.ElideMiddle
                }
            }

            // 状态行：状态文字由核心层给出
            Column {
                width: parent.width
                spacing: Style.Space.xs

                Label {
                    text: qsTr("状态")
                    color: Style.Color.textMuted
                    font.pixelSize: Style.Type.caption
                }

                Row {
                    spacing: Style.Space.sm

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Style.Size.statusDot
                        height: Style.Size.statusDot
                        radius: width / 2
                        color: Style.Color.warning
                    }

                    Label {
                        id: receiveStatusLabel
                        objectName: "receiveStatusLabel"
                        text: AppController.receiveStatus
                        color: Style.Color.textWeakStrong
                        font.pixelSize: Style.Type.body
                    }
                }
            }

            Button {
                objectName: "refreshReceiveDirectoryButton"
                text: qsTr("重新检查")
                onClicked: AppController.refreshReceiveDirectory()
            }
        }
    }
}
