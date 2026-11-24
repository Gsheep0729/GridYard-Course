/**
* @file    Sidebar.qml
* @version 1.0.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   左侧工具栏与设备列表
*
* 工具栏沿用主仓的头像、本机名与底部菜单几何；中栏是手动添加的设备列表。
* 设备选择、添加入口、设置与历史查询都以信号上抛，由主窗口装配。
*/

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import cqnu.gridyard.client 1.0
import "../utils/Style.js" as Style

Rectangle {
    id: sidebar

    // 设备选择与添加入口上抛
    signal deviceSelected(string deviceKey)
    signal addDeviceRequested()
    // 菜单里的设置、历史、实例管理与活动任务入口
    signal settingsRequested()
    signal historyRequested()
    signal instanceManagerRequested()
    signal activeTaskRequested()

    anchors.left: parent.left
    anchors.top: parent.top
    anchors.bottom: parent.bottom
    width: Style.Layout.railWidth + Style.Layout.sidebarWidth
    color: Style.Color.surfaceLeft

    // 工具栏：本机头像、本机名与底部菜单
    Rectangle {
        id: toolbar
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: Style.Layout.railWidth
        color: Style.Color.surfaceLeft

        // 本机头像：内容为固定字「我」，键盘可聚焦后打开本机信息
        Rectangle {
            id: avatarBtn
            objectName: "avatarButton"
            anchors.top: parent.top
            anchors.topMargin: 16
            anchors.horizontalCenter: parent.horizontalCenter
            width: 36
            height: 36
            radius: width / 2
            color: Style.Color.primary
            activeFocusOnTab: true
            Keys.onReturnPressed: function(event) { event.accepted = true; deviceInfoPopup.open() }
            Keys.onEnterPressed: function(event) { event.accepted = true; deviceInfoPopup.open() }
            Keys.onSpacePressed: function(event) { event.accepted = true; deviceInfoPopup.open() }
            // 键盘焦点环：primary 底上用白描边才可辨
            border.color: avatarBtn.activeFocus ? Style.Color.textOnAccent : Style.Color.transparent
            border.width: avatarBtn.activeFocus ? 2 : 0

            Label {
                anchors.centerIn: parent
                text: qsTr("我")
                color: Style.Color.textOnAccent
                font.pixelSize: Style.Type.caption
                font.bold: true
            }

            TapHandler {
                onTapped: deviceInfoPopup.open()
            }
        }

        // 本机名：与发送侧自报名同一来源
        Label {
            id: localNameLabel
            objectName: "localNameLabel"
            anchors.top: avatarBtn.bottom
            anchors.topMargin: 8
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width - 10
            text: AppController.localDeviceName
            font.pixelSize: Style.Type.badge
            color: Style.Color.textSecondary
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
        }

        // 实例身份：无实例号时展示监听端口，避免与默认实例混淆
        Label {
            id: localInstanceLabel
            objectName: "localInstanceLabel"
            anchors.top: localNameLabel.bottom
            anchors.topMargin: 2
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width - 10
            text: AppController.instanceNumber > 0
                  ? qsTr("实例 #%1").arg(AppController.instanceNumber)
                  : qsTr("TCP %1").arg(AppController.listenPort)
            font.pixelSize: Style.Type.badge
            color: Style.Color.textWeakStrong
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
        }

        // 菜单按钮（底部）
        Rectangle {
            id: menuBtn
            objectName: "menuButton"
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16
            anchors.horizontalCenter: parent.horizontalCenter
            width: 41
            height: 41
            radius: Style.Radius.xs
            activeFocusOnTab: true
            Keys.onReturnPressed: function(event) { event.accepted = true; menuPopup.open() }
            Keys.onEnterPressed: function(event) { event.accepted = true; menuPopup.open() }
            Keys.onSpacePressed: function(event) { event.accepted = true; menuPopup.open() }
            border.color: menuBtn.activeFocus ? Style.Color.primary : Style.Color.transparent
            border.width: menuBtn.activeFocus ? 1.5 : 0

            property bool _hovered: false
            property bool _pressed: false

            color: _pressed
                   ? Style.Color.menubarClicked
                   : (_hovered ? Style.Color.menubarSelect : Style.Color.surfaceLeft)

            Behavior on color { ColorAnimation { duration: Style.Motion.base } }

            // 三横线
            Item {
                anchors.centerIn: parent
                width: 16
                height: 13

                Rectangle {
                    anchors.top: parent.top
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 16
                    height: 2
                    radius: Style.Radius.xs
                    color: Style.Color.menubar
                }

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 16
                    height: 2
                    radius: Style.Radius.xs
                    color: Style.Color.menubar
                }

                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 16
                    height: 2
                    radius: Style.Radius.xs
                    color: Style.Color.menubar
                }
            }

            HoverHandler {
                onHoveredChanged: {
                    menuBtn._hovered = hovered
                    if (!hovered) {
                        menuBtn._pressed = false
                    }
                }
            }

            TapHandler {
                onPressedChanged: menuBtn._pressed = pressed
                onTapped: menuPopup.open()
            }
        }
    }

    // 设备列表
    PeerListView {
        id: peerList
        anchors.left: toolbar.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: Style.Layout.sidebarWidth

        onDeviceSelected: function(deviceKey) {
            sidebar.deviceSelected(deviceKey)
        }
        onAddDeviceRequested: sidebar.addDeviceRequested()
    }

    // 本机信息弹窗：与本仓头像、名称、实例与监听端口同源
    Popup {
        id: deviceInfoPopup
        objectName: "deviceInfoPopup"
        x: 70
        y: 10
        width: 282
        height: 110
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        // 浮层材质：白底 + borderSoft 细边 + 菜单同款阴影
        background: Item {
            id: infoShell

            MultiEffect {
                anchors.fill: parent
                source: infoPanel
                autoPaddingEnabled: true
                shadowEnabled: true
                shadowBlur: 0.85
                shadowVerticalOffset: 4
                shadowColor: Style.Color.menuShadow
            }

            Rectangle {
                id: infoPanel
                anchors.fill: parent
                color: Style.Color.window
                border.color: Style.Color.borderSoft
                border.width: 1
                radius: Style.Radius.lg
            }
        }

        contentItem: RowLayout {
            anchors.fill: parent
            spacing: Style.Space.lg

            Rectangle {
                Layout.alignment: Qt.AlignVCenter
                Layout.preferredWidth: 56
                Layout.preferredHeight: 56
                radius: width / 2
                color: Style.Color.primary
                Label {
                    anchors.centerIn: parent
                    text: qsTr("我")
                    color: Style.Color.textOnAccent
                    font.pixelSize: Style.Type.body
                    font.bold: true
                }
            }

            ColumnLayout {
                Layout.alignment: Qt.AlignVCenter
                Layout.fillWidth: true
                spacing: 2

                Label {
                    Layout.fillWidth: true
                    text: AppController.localDeviceName
                    color: Style.Color.textMain
                    font.pixelSize: Style.Type.body
                    font.bold: true
                    elide: Text.ElideRight
                }

                Label {
                    text: AppController.localEndpointText
                    color: Style.Color.textMuted
                    font.pixelSize: Style.Type.caption
                }

                Label {
                    text: "%1 v%2".arg(AppController.applicationName)
                                  .arg(AppController.applicationVersion)
                    color: Style.Color.textWeakStrong
                    font.pixelSize: Style.Type.caption
                }
            }
        }
    }

    // 菜单弹出窗口：设置、历史查询与回到活动任务
    Popup {
        id: menuPopup
        objectName: "menuPopup"
        x: 70
        y: sidebar.height - height - 10
        width: 160
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Item {
            id: menuShell

            MultiEffect {
                anchors.fill: parent
                source: menuPanel
                autoPaddingEnabled: true
                shadowEnabled: true
                shadowBlur: 0.85
                shadowVerticalOffset: 4
                shadowColor: Style.Color.menuShadow
            }

            Rectangle {
                id: menuPanel
                anchors.fill: parent
                color: Style.Color.window
                radius: Style.Radius.md
                border.color: Style.Color.borderSoft
                border.width: 1
            }
        }

        contentItem: ColumnLayout {
            anchors.fill: parent
            anchors.margins: 4
            spacing: 2

            // 回到活动任务：仅在途任务不属于当前会话时可用
            ItemDelegate {
                id: activeTaskItem
                objectName: "activeTaskMenuItem"
                Layout.fillWidth: true
                text: AppController.activeTaskLabel
                enabled: AppController.activeTaskReachable
                contentItem: Label {
                    text: activeTaskItem.text
                    font.pixelSize: Style.Type.body
                    color: !activeTaskItem.enabled ? Style.Color.textWeak
                         : (activeTaskItem.hovered ? Style.Color.primary : Style.Color.textMain)
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: Style.Space.sm
                }
                background: Rectangle {
                    color: activeTaskItem.enabled && activeTaskItem.hovered
                           ? Style.Color.surfaceSoft : Style.Color.transparent
                    radius: Style.Radius.sm
                }
                onClicked: {
                    menuPopup.close()
                    sidebar.activeTaskRequested()
                }
            }

            ItemDelegate {
                id: historyItem
                objectName: "historyMenuItem"
                Layout.fillWidth: true
                text: qsTr("查询历史")
                contentItem: Label {
                    text: historyItem.text
                    font.pixelSize: Style.Type.body
                    color: historyItem.hovered ? Style.Color.primary : Style.Color.textMain
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: Style.Space.sm
                }
                background: Rectangle {
                    color: historyItem.hovered ? Style.Color.surfaceSoft : Style.Color.transparent
                    radius: Style.Radius.sm
                }
                onClicked: {
                    menuPopup.close()
                    sidebar.historyRequested()
                }
            }

            ItemDelegate {
                id: instanceItem
                objectName: "instanceManagerMenuItem"
                Layout.fillWidth: true
                text: qsTr("实例管理")
                contentItem: Label {
                    text: instanceItem.text
                    font.pixelSize: Style.Type.body
                    color: instanceItem.hovered ? Style.Color.primary : Style.Color.textMain
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: Style.Space.sm
                }
                background: Rectangle {
                    color: instanceItem.hovered ? Style.Color.surfaceSoft : Style.Color.transparent
                    radius: Style.Radius.sm
                }
                onClicked: {
                    menuPopup.close()
                    sidebar.instanceManagerRequested()
                }
            }

            ItemDelegate {
                id: settingsItem
                objectName: "settingsMenuItem"
                Layout.fillWidth: true
                text: qsTr("偏好设置")
                contentItem: Label {
                    text: settingsItem.text
                    font.pixelSize: Style.Type.body
                    color: settingsItem.hovered ? Style.Color.primary : Style.Color.textMain
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: Style.Space.sm
                }
                background: Rectangle {
                    color: settingsItem.hovered ? Style.Color.surfaceSoft : Style.Color.transparent
                    radius: Style.Radius.sm
                }
                onClicked: {
                    menuPopup.close()
                    sidebar.settingsRequested()
                }
            }
        }
    }
}
