/**
* @file    Main.qml
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   课程版三栏主窗口
*
* 左窄栏是产品标识，中栏是接收目录入口，右侧工作区展示版本、默认接收路径
* 与初始检查状态。窗口只读控制器发布的属性，本身不判断业务。
*/

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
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

    onClosing: function(close) {
        if (!AppController.beginCloseIfIdle()) {
            close.accepted = false
            closeConfirm.open()
        }
    }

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
                onClicked: closeConfirm.close()
            }
        }
    }

    BrandRail {
        id: brandRail
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
    }

    ReceiveSidebar {
        id: receiveSidebar
        anchors.left: brandRail.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
    }

    WorkspacePanel {
        id: workspace
        anchors.left: receiveSidebar.right
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
    }
}
