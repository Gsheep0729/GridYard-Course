/**
* @file    Main.qml
* @version 1.0.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   课程版三栏主窗口
*
* 左栏是本机工具栏，中栏是手动添加的设备列表，右栏是选中会话或未选择时的
* 品牌空态。窗口只读控制器属性并上报界面意图，弹窗实例统一挂在这里。
*/

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Dialogs
import cqnu.gridyard.client 1.0
import "utils/Style.js" as Style

ApplicationWindow {
    id: mainWindow

    width: Style.Layout.defaultWindowWidth
    height: Style.Layout.defaultWindowHeight
    minimumWidth: Style.Layout.minimumWindowWidth
    minimumHeight: Style.Layout.minimumWindowHeight
    visible: true
    title: "%1 v%2%3".arg(AppController.applicationName)
                      .arg(AppController.applicationVersion)
                      .arg(AppController.instanceNumber > 0 ? " #" + AppController.instanceNumber : "")
    color: Style.Color.pageBg

    // 主题色与配色表同源，控件层与自绘面板保持同一支主色
    Material.theme: Qt.styleHints.colorScheme === Qt.Dark ? Material.Dark : Material.Light
    Material.primary: Style.Color.primary
    Material.accent: Style.Color.primary

    // 未选择会话时右栏显示品牌空态
    readonly property bool hasSelection: AppController.selectedKey.length > 0

    onClosing: function(close) {
        if (!AppController.beginCloseIfIdle()) {
            close.accepted = false
            closeConfirm.open()
        }
    }

    // 关窗确认：空闲时直接退出，有任务时询问
    Dialog {
        id: closeConfirm
        objectName: "closeConfirmDialog"
        anchors.centerIn: Overlay.overlay
        width: Math.min(420, parent ? parent.width - 48 : 420)
        modal: true
        title: qsTr("关闭 GridYard")
        background: Rectangle {
            color: Style.Color.window
            radius: Style.Radius.md
            border.color: Style.Color.border
        }
        contentItem: Label {
            objectName: "closeConfirmActiveTransfersText"
            text: qsTr("有传输任务正在进行，退出将中断它。")
            wrapMode: Text.Wrap
            color: Style.Color.warning
        }
        // 用 Esc 关掉确认框时同样作废待执行的重启
        onRejected: AppController.cancelRestart()

        footer: DialogButtonBox {
            Button {
                objectName: "confirmQuitButton"
                text: qsTr("退出程序")
                onClicked: {
                    AppController.beginClose()
                    Qt.quit()
                }
            }
            Button {
                objectName: "cancelQuitButton"
                text: qsTr("取消")
                onClicked: {
                    // 取消关窗即作废关闭开发者模式触发的重启
                    AppController.cancelRestart()
                    closeConfirm.close()
                }
            }
        }
    }

    // 左栏：工具栏与设备列表，菜单里可打开偏好设置与历史查询
    Sidebar {
        id: sidebar
        objectName: "sidebar"
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom

        onDeviceSelected: function(deviceKey) {
            AppController.selectDevice(deviceKey)
        }
        onAddDeviceRequested: addDeviceDialog.open()
        onSettingsRequested: settingsDialog.open()
        onInstanceManagerRequested: instanceManagerDialog.open()
        onHistoryRequested: mainWindow.openHistory()
        onActiveTaskRequested: AppController.selectActiveTask()
    }

    // 右栏：会话页或品牌空态
    Rectangle {
        anchors.left: sidebar.right
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        color: Style.Color.surfaceLeft

        HomePlaceholder {
            objectName: "homePlaceholder"
            anchors.fill: parent
            visible: !mainWindow.hasSelection
        }

        DeviceSessionView {
            id: sessionView
            objectName: "sessionView"
            anchors.fill: parent
            visible: mainWindow.hasSelection

            onFilePickRequested: {
                // 打开选择器前冻结当前端点，之后切换设备不影响本次发送目标
                if (!AppController.beginPickFile()) return
                filePicker.open()
            }
            onHistoryRequested: mainWindow.openHistory()
            onConfirmRequested: mainWindow.openReceiveConfirm()
        }
    }

    // 底部轻提示：错误与成功共用
    Toast {
        id: toastPopup
        parent: Overlay.overlay
        bottomClearance: sessionView.visible ? sessionView.composerHeight : 0
    }

    // 文件选择器：结果只写入暂存，发送目标保持冻结
    FileDialog {
        id: filePicker
        objectName: "filePicker"
        title: qsTr("选择要发送的文件")
        // 沿用课程既有做法：自绘选择器不依赖桌面环境的原生对话框
        options: FileDialog.DontUseNativeDialog
        fileMode: FileDialog.OpenFile
        onAccepted: {
            const error = AppController.setPendingFile(selectedFile)
            if (error.length > 0) toastPopup.show(error, true)
        }
    }

    AddDeviceDialog {
        id: addDeviceDialog
        objectName: "addDeviceDialog"
    }

    SettingsDialog {
        id: settingsDialog
        objectName: "settingsDialog"

        onInstanceManagerRequested: {
            settingsDialog.reject()
            instanceManagerDialog.open()
        }
    }

    InstanceManagerDialog {
        id: instanceManagerDialog
        objectName: "instanceManagerDialog"
    }

    HistoryDialog {
        id: historyDialog
        objectName: "historyDialog"
    }

    // 全局接收确认：无选择时同样可达
    AcceptDialog {
        id: acceptDialog
        objectName: "acceptDialog"

        onAcceptRequested: {
            AppController.decideOffer(true)
            acceptDialog.close()
        }
        onRejectRequested: {
            AppController.decideOffer(false)
            acceptDialog.close()
        }
    }

    // 按会话标识查询：选中任务时预填该标识
    function openHistory(): void {
        historyDialog.presetSession = AppController.transferSession
        historyDialog.open()
    }

    // 打开接收确认，字段取自控制器发布的来件信息
    function openReceiveConfirm(): void {
        if (!AppController.offerPending) return
        acceptDialog.senderName = AppController.transferPeer
        acceptDialog.fileName = AppController.transferName
        acceptDialog.fileSizeText = AppController.offerSize
        acceptDialog.open()
    }

    // 来件出现即弹出确认；在途状态变化时同步弹窗的开合
    Connections {
        target: AppController
        function onTransferChanged() {
            if (AppController.offerPending && !acceptDialog.visible) mainWindow.openReceiveConfirm()
            else if (!AppController.offerPending && acceptDialog.visible) acceptDialog.close()
        }
        function onHistoryWarningChanged() {
            if (AppController.historyWarning.length > 0) toastPopup.show(AppController.historyWarning, true)
        }
        // 另一进程请求打开窗口时把本窗口拉到前台
        function onOpenRequestHandled() {
            mainWindow.raise()
            mainWindow.requestActivate()
        }
    }
}
