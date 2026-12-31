/**
* @file    SettingsDialog.qml
* @version 1.0.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   偏好设置对话框
*
* 沿用居中弹窗、上方本机信息页头、中部滚动卡片区与固定页脚的既有形态。
* 课程版保留「存储与接收」与「开发者模式」两张卡，字段全部经控制器
* 既有接口读写，页脚保存失败时在页内给出原因。
*/

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Dialogs
import cqnu.gridyard.client 1.0
import "../utils/Style.js" as Style

Dialog {
    id: settingsDialog

    // 实例管理入口交给主窗口装配，避免弹窗互相持有
    signal instanceManagerRequested()

    title: qsTr("偏好设置")
    modal: true
    anchors.centerIn: parent
    width: Math.min(680, parent ? parent.width - 32 : 680)
    height: Math.min(620, parent ? parent.height - 32 : 620)
    padding: 0

    // 页内反馈：保存失败原因或启动实例的结果
    property string hintText: ""
    readonly property int kEnterDuration: 200

    enter: Transition {
        NumberAnimation {
            property: "opacity"
            from: 0
            to: 1
            duration: settingsDialog.kEnterDuration
            easing.type: Easing.OutCubic
        }
    }

    // 打开时从控制器恢复草稿；输入框与开关每次重开都把绑定挂回去
    onAboutToShow: {
        AppController.beginSettings()
        // 控件自身写入会打断此前的绑定，按规范窄例外用 Qt.binding 重挂
        receivePathField.text = Qt.binding(function () { return AppController.settingsDraftPath })
        developerSwitch.checked = Qt.binding(function () { return AppController.settingsDraftDeveloper })
        hintText = ""
        receiveStatusCard.refreshHint = ""
        AppController.refreshReceiveDirectory()
    }

    background: Rectangle {
        color: Style.Color.pageBg
        radius: Style.Radius.md
        border.color: Style.Color.border
    }

    header: Rectangle {
        implicitHeight: 100
        color: Style.Color.surface
        radius: Style.Radius.md

        RowLayout {
            anchors.fill: parent
            anchors.margins: 24
            spacing: Style.Space.lg

            Rectangle {
                Layout.preferredWidth: 56
                Layout.preferredHeight: 56
                radius: width / 2
                color: Style.Color.primary

                Label {
                    anchors.centerIn: parent
                    text: AppController.localDeviceName.length > 0
                          ? AppController.localDeviceName.charAt(0).toUpperCase()
                          : "?"
                    color: Style.Color.surface
                    font.pixelSize: 24
                    font.bold: true
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Style.Space.xs

                Label {
                    text: qsTr("偏好设置")
                    font.pixelSize: Style.Type.title
                    font.bold: true
                    color: Style.Color.textMain
                }

                Label {
                    objectName: "settingsHeaderSubtitle"
                    text: "%1 · %2".arg(AppController.localDeviceName)
                                    .arg(AppController.localEndpointText)
                    color: Style.Color.textMuted
                    font.pixelSize: Style.Type.caption
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Style.Color.border
        }
    }

    contentItem: ScrollView {
        id: scrollView
        clip: true
        contentWidth: availableWidth

        // 滚动条按需出现并收窄到 6px，handle 收编为圆角细条
        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
            width: 6
            contentItem: Rectangle {
                implicitWidth: 6
                radius: width / 2
                color: Style.Color.textWeak
            }
        }

        // ScrollView 内的 Layout.margins 不生效：外层 Item 提供真实左右内边距
        Item {
            id: contentWrapper
            x: Style.Space.lg
            width: scrollView.availableWidth - Style.Space.lg * 2
            implicitHeight: contentColumn.implicitHeight

            ColumnLayout {
                id: contentColumn
                width: parent.width
                spacing: Style.Space.lg

                Item { Layout.preferredHeight: Style.Space.sm }

                // 存储与接收卡：路径、检查结果、重新检查与更改目录
                SettingsCard {
                    id: receiveStatusCard

                    property string refreshHint: ""

                    Label {
                        text: qsTr("存储与接收")
                        font.pixelSize: Style.Type.heading
                        font.bold: true
                        color: Style.Color.textMain
                    }

                    Label {
                        text: qsTr("收到的文件保存到下面的目录；每次接收前仍会逐次确认。")
                        color: Style.Color.textMuted
                        font.pixelSize: Style.Type.body
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.Space.sm

                        TextField {
                            id: receivePathField
                            objectName: "receivePathInput"
                            Layout.fillWidth: true
                            text: AppController.settingsDraftPath
                            placeholderText: ""
                            selectByMouse: true
                            font.pixelSize: Style.Type.body
                            onTextEdited: {
                                AppController.setSettingsDraftPath(text)
                                receiveStatusCard.refreshHint = ""
                            }

                            background: Rectangle {
                                radius: Style.Radius.sm
                                color: Style.Color.window
                                border.width: receivePathField.activeFocus ? 1.5 : 1
                                border.color: receivePathField.activeFocus
                                              ? Style.Color.primary : Style.Color.border

                                Label {
                                    visible: receivePathField.text.length === 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left
                                    anchors.leftMargin: 16
                                    text: qsTr("输入或粘贴接收路径")
                                    color: Style.Color.textWeak
                                    font.pixelSize: Style.Type.body
                                }

                                Behavior on border.color {
                                    ColorAnimation { duration: Style.Motion.base }
                                }
                            }
                        }

                        Button {
                            objectName: "chooseReceiveDirectoryButton"
                            Material.elevation: 0
                            text: qsTr("更改目录")
                            onClicked: folderPicker.open()
                        }
                    }

                    // 检查结果行：路径状态与重新检查入口
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.Space.sm

                        Label {
                            objectName: "receiveStatusLabel"
                            Layout.fillWidth: true
                            text: AppController.receiveStatus
                            color: Style.Color.textMuted
                            font.pixelSize: Style.Type.caption
                            wrapMode: Text.Wrap
                            elide: Text.ElideRight
                        }

                        Button {
                            objectName: "refreshReceiveDirectoryButton"
                            Material.elevation: 0
                            flat: true
                            text: qsTr("重新检查")
                            onClicked: {
                                AppController.refreshReceiveDirectory()
                                receiveStatusCard.refreshHint = qsTr("已重新检查接收目录。")
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: receiveStatusCard.refreshHint.length > 0
                        text: receiveStatusCard.refreshHint
                        color: Style.Color.textWeakStrong
                        font.pixelSize: Style.Type.caption
                        wrapMode: Text.Wrap
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: Style.Color.borderSoft
                    }

                    // 接收仍需逐次确认，此处只说明口径
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.Space.lg

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Style.Space.xs

                            Label {
                                text: qsTr("逐次确认接收")
                                font.bold: true
                                font.pixelSize: Style.Type.body
                                color: Style.Color.textSecondary
                            }

                            Label {
                                Layout.fillWidth: true
                                text: qsTr("每个来件都会询问是否接收，确认后才写入上面的目录。")
                                color: Style.Color.textWeak
                                font.pixelSize: Style.Type.caption
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }

                // 开发者模式卡：开关、启动实例与资源状态
                SettingsCard {
                    id: developerCard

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
                                text: qsTr("开启后可启动独立实例。关闭并保存时将结束其他测试实例并重启，请先完成传输。")
                                color: Style.Color.textMuted
                                font.pixelSize: Style.Type.body
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true

                                HoverHandler { id: developerDescHover }
                                ToolTip.text: qsTr("等价命令行参数：--instance=N（N 为实例号，端口偏移，窗口标题带 #N 标识）。")
                                ToolTip.delay: 500
                                ToolTip.visible: developerDescHover.hovered
                            }
                        }

                        AppSwitch {
                            id: developerSwitch
                            objectName: "developerSwitch"
                            checked: AppController.settingsDraftDeveloper
                            Accessible.name: qsTr("启用开发者模式")
                            onToggled: AppController.setSettingsDraftDeveloper(checked)
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: Style.Color.borderSoft
                        visible: AppController.settingsDraftDeveloper
                    }

                    Button {
                        objectName: "launchDeveloperButton"
                        Material.elevation: 0
                        visible: AppController.settingsDraftDeveloper
                        text: qsTr("启动新实例")
                        onClicked: {
                            const error = AppController.saveSettings(true,
                                                                    AppController.settingsDraftPath)
                            if (error.length > 0) {
                                settingsDialog.hintText = error
                                return
                            }
                            settingsDialog.hintText = AppController.launchDeveloperInstance()
                        }
                    }

                    // 可同时清理已停止的子实例，只删历史库、日志与设置，保留接收文件
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.Space.sm

                        CheckBox {
                            id: clearStoppedCheck
                            objectName: "clearStoppedInstancesCheck"
                            text: qsTr("一并清理已停止的子实例")
                            font.pixelSize: Style.Type.caption
                        }

                        Item { Layout.fillWidth: true }

                        Button {
                            objectName: "clearCacheButton"
                            Material.elevation: 0
                            enabled: !AppController.cleanupPending
                            text: AppController.cleanupPending ? qsTr("清理中…") : qsTr("清空缓存")
                            onClicked: {
                                settingsDialog.hintText = AppController.clearCache(clearStoppedCheck.checked)
                            }
                        }
                    }

                    Button {
                        objectName: "instanceManagerButton"
                        Material.elevation: 0
                        visible: AppController.settingsDraftDeveloper
                        text: qsTr("实例管理")
                        onClicked: settingsDialog.instanceManagerRequested()
                    }

                    // 编号耗尽与拉起失败常驻显示，不随页脚提示消失
                    Label {
                        objectName: "instanceLimitReasonLabel"
                        Layout.fillWidth: true
                        visible: AppController.instanceLimitReason.length > 0
                        text: AppController.instanceLimitReason
                        color: Style.Color.warning
                        font.pixelSize: Style.Type.caption
                        wrapMode: Text.Wrap
                    }

                    Label {
                        Layout.fillWidth: true
                        text: AppController.networkStatus
                        color: Style.Color.textSecondary
                        font.pixelSize: Style.Type.caption
                        wrapMode: Text.Wrap
                    }

                    Label {
                        objectName: "resourcePathsLabel"
                        Layout.fillWidth: true
                        text: AppController.resourcePaths
                        color: Style.Color.textWeak
                        font.pixelSize: Style.Type.caption
                        wrapMode: Text.WrapAnywhere
                    }
                }

                Item { Layout.preferredHeight: Style.Space.sm }
            }
        }
    }

    footer: Rectangle {
        implicitHeight: 72
        color: Style.Color.surface
        radius: Style.Radius.md

        Rectangle {
            anchors.top: parent.top
            width: parent.width
            height: 1
            color: Style.Color.border
        }

        RowLayout {
            anchors.fill: parent
            anchors.margins: Style.Space.xl
            spacing: Style.Space.md

            Label {
                objectName: "settingsHintLabel"
                Layout.fillWidth: true
                text: settingsDialog.hintText.length > 0
                      ? settingsDialog.hintText
                      : (AppController.settingsModified ? qsTr("修改尚未应用") : qsTr("设置已是最新"))
                color: settingsDialog.hintText.length > 0 || AppController.settingsModified
                       ? Style.Color.warning : Style.Color.textWeakStrong
                font.pixelSize: Style.Type.body
                font.bold: AppController.settingsModified

                Behavior on color {
                    ColorAnimation {
                        duration: Style.Motion.base
                        easing.type: Easing.OutCubic
                    }
                }
            }

            Button {
                objectName: "settingsCancelButton"
                text: qsTr("取消")
                flat: true
                onClicked: settingsDialog.reject()
            }

            Button {
                objectName: "settingsSaveButton"
                Material.elevation: 0
                text: qsTr("保存更改")
                highlighted: true
                enabled: AppController.settingsModified
                onClicked: {
                    const error = AppController.saveSettings(AppController.settingsDraftDeveloper,
                                                             AppController.settingsDraftPath)
                    if (error.length > 0) {
                        settingsDialog.hintText = error
                        return
                    }
                    settingsDialog.hintText = ""
                    settingsDialog.accept()
                }
            }
        }
    }

    // 接收目录选择：结果经控制器写回草稿
    FolderDialog {
        id: folderPicker
        objectName: "receiveFolderPicker"
        title: qsTr("选择接收路径")
        // 使用系统原生目录对话框，在支持桌面门户或 GTK 的环境下自动对接
        currentFolder: AppController.settingsDraftFolder
        onAccepted: {
            AppController.setSettingsDraftFolder(selectedFolder)
            // 选目录后把输入框重新挂回草稿路径，恢复被输入打断的绑定
            receivePathField.text = Qt.binding(function () { return AppController.settingsDraftPath })
        }
    }

    Connections {
        target: AppController
        // 清理任务结束后展示存储线程的实际结果
        function onCleanupFinished(instance, message) {
            if (instance < 0)
                settingsDialog.hintText = message.length > 0 ? message : qsTr("缓存已清理，接收文件已保留。")
        }
        function onDeveloperLaunchResult(message) { settingsDialog.hintText = message }
    }
}
