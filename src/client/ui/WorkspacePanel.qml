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
import QtQuick.Dialogs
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

    Row {
        anchors.right: header.right
        anchors.verticalCenter: header.verticalCenter
        spacing: Style.Space.sm
        Button {
            objectName: "sendFileButton"
            text: qsTr("发送文件")
            enabled: !AppController.transferBusy
            onClicked: sendDialog.open()
        }
        Button {
            text: qsTr("查询历史")
            onClicked: historyDialog.open()
        }
        Button {
            text: qsTr("设置")
            onClicked: settings.open()
        }
    }

    Toast { id: historyToast; parent: Overlay.overlay }

    Dialog {
        id: historyDialog
        anchors.centerIn: Overlay.overlay
        width: 500
        modal: true
        title: qsTr("查询传输历史")
        standardButtons: Dialog.Close
        contentItem: ColumnLayout {
            TextField { id: historySession; Layout.fillWidth: true; placeholderText: qsTr("会话标识") }
            Button { text: qsTr("查询"); onClicked: AppController.queryHistory(historySession.text) }
            Label { id: historyResult; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere }
        }
    }

    FileDialog {
        id: filePicker
        title: qsTr("选择文件")
        options: FileDialog.DontUseNativeDialog
        fileMode: FileDialog.OpenFile
    }

    Dialog {
        id: sendDialog
        objectName: "sendDialog"
        anchors.centerIn: Overlay.overlay
        width: 520
        modal: true
        title: qsTr("发送文件")
        background: Rectangle {
            color: Style.Color.window
            radius: Style.Radius.md
            border.color: Style.Color.border
        }
        contentItem: ColumnLayout {
            spacing: Style.Space.md
            Label {
                text: qsTr("输入对方地址和端口，选择要发送的文件。")
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Style.Color.textSecondary
            }
            RowLayout {
                spacing: Style.Space.sm
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Style.Space.xs
                    Label { text: qsTr("IP 地址"); font.pixelSize: 12; color: Style.Color.textSecondary }
                    TextField {
                        id: peerAddress
                        objectName: "peerAddressInput"
                        Layout.fillWidth: true
                        placeholderText: qsTr("例如：10.10.10.100")
                        selectByMouse: true
                        Accessible.name: qsTr("IP 地址")
                    }
                }
                ColumnLayout {
                    Layout.preferredWidth: 130
                    spacing: Style.Space.xs
                    Label { text: qsTr("端口"); font.pixelSize: 12; color: Style.Color.textSecondary }
                    SpinBox {
                        id: peerPort
                        objectName: "peerPortInput"
                        Layout.fillWidth: true
                        from: 1024
                        to: 65535
                        value: 35100
                        editable: true
                        locale: Qt.locale("C")
                        Accessible.name: qsTr("端口")
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Button {
                    objectName: "chooseFileButton"
                    text: qsTr("选择文件")
                    onClicked: filePicker.open()
                }
                Label {
                    Layout.fillWidth: true
                    text: filePicker.selectedFile.toString()
                    elide: Text.ElideMiddle
                    color: Style.Color.textSecondary
                }
            }
            Label {
                Layout.fillWidth: true
                text: AppController.sendError
                visible: text.length > 0
                color: Style.Color.error
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Button { text: qsTr("取消"); onClicked: sendDialog.close() }
                Button {
                    objectName: "confirmSendButton"
                    text: qsTr("发送")
                    onClicked: {
                        if (AppController.sendFile(peerAddress.text, peerPort.value, filePicker.selectedFile) === "")
                            sendDialog.close()
                    }
                }
            }
        }
    }

    Dialog {
        id: acceptDialog
        objectName: "acceptDialog"
        anchors.centerIn: Overlay.overlay
        width: 420
        modal: true
        closePolicy: Popup.NoAutoClose
        title: qsTr("接收文件")
        contentItem: ColumnLayout {
            spacing: Style.Space.lg
            Label {
                text: qsTr("来自 %1 的传输请求").arg(AppController.transferPeer)
                font.pixelSize: 16
                font.bold: true
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Style.Color.textMain
            }
            Rectangle {
                objectName: "acceptFileInfoCard"
                Layout.fillWidth: true
                implicitHeight: fileInfo.implicitHeight + 24
                color: Style.Color.surfaceSoft
                radius: Style.Radius.sm
                border.color: Style.Color.border
                border.width: 1
                RowLayout {
                    id: fileInfo
                    anchors.fill: parent
                    anchors.margins: Style.Space.md
                    spacing: Style.Space.sm
                    Label {
                        Layout.fillWidth: true
                        text: AppController.transferName
                        font.pixelSize: 14
                        font.bold: true
                        color: Style.Color.textMain
                        elide: Text.ElideMiddle
                    }
                    Label {
                        text: qsTr("%1 字节").arg(AppController.offerSize)
                        font.pixelSize: 12
                        color: Style.Color.textMuted
                    }
                }
            }
            Label {
                text: qsTr("是否接受此文件？")
                font.pixelSize: 14
                color: Style.Color.textSecondary
                Layout.alignment: Qt.AlignHCenter
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Button {
                    objectName: "rejectTransferButton"
                    text: qsTr("拒绝")
                    onClicked: AppController.decideOffer(false)
                }
                Button {
                    objectName: "acceptTransferButton"
                    text: qsTr("接收")
                    onClicked: AppController.decideOffer(true)
                }
            }
        }
    }

    Connections {
        target: AppController
        function onHistoryWarningChanged() { historyToast.show(AppController.historyWarning, true) }
        function onHistoryQueryResult(message) { historyResult.text = message }
        function onTransferChanged() {
            if (AppController.offerPending && !acceptDialog.visible) acceptDialog.open()
            else if (!AppController.offerPending && acceptDialog.visible) acceptDialog.close()
        }
    }

    FolderDialog {
        id: folderPicker
        objectName: "receiveFolderPicker"
        title: qsTr("选择接收路径")
        options: FolderDialog.DontUseNativeDialog
        currentFolder: AppController.settingsDraftFolder
        onAccepted: AppController.setSettingsDraftFolder(selectedFolder)
    }

    Dialog {
        id: settings
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("设置")
        standardButtons: Dialog.Cancel
        onAboutToShow: AppController.beginSettings()

        Column {
            spacing: Style.Space.md
            width: 420
            SettingsCard {
                width: parent.width

                Label {
                    text: qsTr("接收目录")
                    font.pixelSize: Style.Type.heading
                    font.bold: true
                    color: Style.Color.textMain
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Style.Space.sm
                    TextField {
                        id: receivePathInput
                        objectName: "receivePathInput"
                        Layout.fillWidth: true
                        text: AppController.settingsDraftPath
                        placeholderText: qsTr("输入接收目录的绝对路径")
                        selectByMouse: true
                        onTextEdited: AppController.setSettingsDraftPath(text)
                    }
                    Button {
                        objectName: "chooseReceiveDirectoryButton"
                        Material.elevation: 0
                        text: qsTr("更改目录")
                        onClicked: folderPicker.open()
                    }
                }
            }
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
                onClicked: settingsHint.text = AppController.saveSettings(developerSwitch.checked, receivePathInput.text)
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

    Rectangle {
        id: taskCard
        objectName: "transferTaskCard"
        readonly property bool transferring: AppController.transferState === qsTr("正在发送")
                                             || AppController.transferState === qsTr("正在接收")
        readonly property bool completed: AppController.transferState === qsTr("已完成")
        readonly property bool failed: AppController.transferState === qsTr("传输超时")
                                       || AppController.transferState === qsTr("传输失败")
                                       || AppController.transferState === qsTr("连接中断")
                                       || AppController.transferState === qsTr("已取消")
                                       || AppController.transferState === qsTr("已拒绝")
        readonly property color statusForeground: completed ? Style.Color.statusOkFg
                                                  : failed ? Style.Color.statusErrFg
                                                  : transferring ? Style.Color.primaryStrong : Style.Color.statusWarnFg
        readonly property color statusBackground: completed ? Style.Color.statusOkBg
                                                  : failed ? Style.Color.statusErrBgCard
                                                  : transferring ? Style.Color.primarySoft : Style.Color.statusWarnBg
        anchors.left: infoCard.left
        anchors.right: infoCard.right
        anchors.top: infoCard.bottom
        anchors.topMargin: Style.Space.md
        implicitHeight: taskContent.implicitHeight + Style.Space.md * 2
        visible: AppController.transferName.length > 0
        radius: Style.Radius.sm
        color: failed ? Style.Color.errorSoft : Style.Color.window
        border.color: AppController.transferBusy ? (transferring ? Style.Color.primary : Style.Color.warning)
                                                 : (completed ? Style.Color.borderSoft : Style.Color.border)
        border.width: 1
        Behavior on border.color { ColorAnimation { duration: Style.Motion.base; easing.type: Easing.OutCubic } }
        ColumnLayout {
            id: taskContent
            anchors.fill: parent
            anchors.margins: Style.Space.md
            spacing: Style.Space.xs
            RowLayout {
                Layout.fillWidth: true
                spacing: Style.Space.sm
                Label {
                    text: AppController.transferDirection === qsTr("发送") ? "↑" : "↓"
                    color: taskCard.failed ? Style.Color.error
                           : AppController.transferDirection === qsTr("发送") ? Style.Color.primary : Style.Color.receiveAccent
                    font.pixelSize: 16
                    font.bold: true
                    Layout.alignment: Qt.AlignVCenter
                }
                FileTypeIcon {
                    objectName: "transferFileTypeIcon"
                    fileName: AppController.transferName
                    Layout.preferredWidth: 20
                    Layout.preferredHeight: 20
                }
                Label {
                    Layout.fillWidth: true
                    text: AppController.transferName
                    color: Style.Color.textMain
                    font.pixelSize: 14
                    font.bold: true
                    elide: Text.ElideMiddle
                }
                Rectangle {
                    objectName: "statusBadge"
                    Layout.preferredWidth: statusLabel.implicitWidth + 12
                    Layout.preferredHeight: statusLabel.implicitHeight + 4
                    radius: Style.Radius.badge
                    color: taskCard.statusBackground
                    border.width: 1
                    border.color: taskCard.statusForeground
                    Accessible.role: Accessible.Indicator
                    Accessible.name: qsTr("状态：") + AppController.transferState
                    Behavior on color { ColorAnimation { duration: Style.Motion.base; easing.type: Easing.OutCubic } }
                    Label {
                        id: statusLabel
                        objectName: "transferStateLabel"
                        anchors.centerIn: parent
                        text: AppController.transferState
                        font.pixelSize: Style.Type.badge
                        color: taskCard.statusForeground
                        font.bold: true
                        Accessible.ignored: true
                    }
                }
            }
            Label {
                Layout.fillWidth: true
                text: AppController.transferDirection + " · " + AppController.transferPeer
                color: Style.Color.textMuted
                elide: Text.ElideMiddle
                font.pixelSize: Style.Type.caption
            }
            ProgressBar {
                objectName: "transferProgressBar"
                from: 0
                to: 100
                value: AppController.transferRatio * 100
                Layout.fillWidth: true
                visible: taskCard.transferring || taskCard.completed
                Behavior on value { SmoothedAnimation { duration: Style.Motion.slow } }
            }
            RowLayout {
                Layout.fillWidth: true
                Label {
                    objectName: "transferBytesLabel"
                    text: AppController.transferBytes
                    font.pixelSize: 12
                    color: Style.Color.textSecondary
                }
                Item { Layout.fillWidth: true }
                Button {
                    objectName: "cancelTransferButton"
                    text: qsTr("取消")
                    flat: true
                    visible: AppController.transferBusy && !AppController.offerPending
                    onClicked: AppController.cancelTransfer()
                }
                Label {
                    text: Math.floor(AppController.transferRatio * 100) + "%"
                    visible: taskCard.transferring || taskCard.completed
                    font.pixelSize: 12
                    font.bold: true
                    color: Style.Color.primary
                }
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("会话：%1").arg(AppController.transferSession)
                color: Style.Color.textMuted
                elide: Text.ElideMiddle
                font.pixelSize: Style.Type.caption
            }
            Label {
                Layout.fillWidth: true
                visible: AppController.transferPath.length > 0
                text: AppController.transferPath
                color: Style.Color.textMuted
                elide: Text.ElideMiddle
                font.pixelSize: Style.Type.caption
            }
        }
    }
}
