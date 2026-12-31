/**
* @file    InstanceManagerDialog.qml
* @version 1.1.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   实例管理弹窗
*
* 列出存在数据目录的实例与运行状态，按编号重开或删除；运行中的条目禁用删除，
* 删除前一律二次确认。数据概览来自控制器，弹窗只上报操作意图。
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import cqnu.gridyard.client 1.0
import "../utils/Style.js" as Style
import "../utils/FormatUtils.js" as FormatUtils

Dialog {
    id: instanceManagerDialog

    title: qsTr("实例管理")
    modal: true
    anchors.centerIn: parent
    width: Math.min(640, parent ? parent.width - 32 : 640)
    height: Math.min(560, parent ? parent.height - 32 : 560)
    padding: 0

    // 页内反馈：操作结果或失败原因
    property string hintText: ""
    // 等待确认删除的编号，-1 表示没有
    property int pendingRemoveInstance: -1
    property string pendingDirectory: ""

    Connections {
        target: AppController
        // 只处理由实例管理窗口发起的清理
        function onCleanupFinished(instance, message) {
            if (instance >= 0)
                instanceManagerDialog.hintText = message
        }
    }

    onAboutToShow: {
        hintText = ""
        AppController.refreshInstanceList()
    }

    background: Rectangle {
        color: Style.Color.pageBg
        radius: Style.Radius.md
        border.color: Style.Color.border
    }

    header: DialogHeader {
        title: qsTr("实例管理")
        subtitle: qsTr("按编号查看、重开或删除本机实例；运行中的实例不可删除。")
        onCloseClicked: instanceManagerDialog.reject()
    }

    contentItem: ColumnLayout {
        spacing: Style.Space.md

        Label {
            objectName: "instanceManagerHintLabel"
            Layout.fillWidth: true
            Layout.leftMargin: Style.Space.lg
            Layout.rightMargin: Style.Space.lg
            Layout.topMargin: Style.Space.md
            visible: text.length > 0
            text: instanceManagerDialog.hintText.length > 0
                  ? instanceManagerDialog.hintText
                  : AppController.instanceLimitReason
            color: Style.Color.warning
            font.pixelSize: Style.Type.caption
            wrapMode: Text.Wrap
        }

        ListView {
            id: instanceView
            objectName: "instanceListView"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: Style.Space.lg
            Layout.rightMargin: Style.Space.lg
            clip: true
            spacing: Style.Space.sm
            model: AppController.instanceList

            delegate: Rectangle {
                id: instanceRow

                required property var modelData

                width: instanceView.width
                height: 68
                radius: Style.Radius.sm
                color: Style.Color.window
                border.color: Style.Color.border
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Style.Space.md
                    spacing: Style.Space.md

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Label {
                            text: instanceRow.modelData.name
                            font.pixelSize: Style.Type.body
                            font.bold: true
                            color: Style.Color.textMain
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Label {
                            text: qsTr("TCP %1 · %2 个文件 · %3")
                                  .arg(instanceRow.modelData.port)
                                  .arg(instanceRow.modelData.fileCount)
                                  .arg(FormatUtils.formatTime(instanceRow.modelData.lastUsedAt))
                            font.pixelSize: Style.Type.caption
                            color: Style.Color.textWeakStrong
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    Label {
                        text: instanceRow.modelData.status
                        font.pixelSize: Style.Type.caption
                        color: instanceRow.modelData.running ? Style.Color.success : Style.Color.textMuted
                    }

                    Button {
                        // 名字带编号：同一 delegate 反复实例化时不会互相覆盖
                        objectName: "reopenInstanceButton_" + instanceRow.modelData.instance
                        Material.elevation: 0
                        text: qsTr("重开")
                        enabled: instanceRow.modelData.stopped && !AppController.cleanupPending
                        onClicked: {
                            const error = AppController.reopenInstance(instanceRow.modelData.instance)
                            instanceManagerDialog.hintText = error
                        }
                    }

                    Button {
                        objectName: "removeInstanceButton_" + instanceRow.modelData.instance
                        Material.elevation: 0
                        text: qsTr("删除")
                        enabled: instanceRow.modelData.stopped && !AppController.cleanupPending
                        onClicked: {
                            instanceManagerDialog.pendingRemoveInstance = instanceRow.modelData.instance
                            instanceManagerDialog.pendingDirectory =
                                AppController.removableDirectory(instanceRow.modelData.instance)
                            removeConfirm.open()
                        }
                    }
                }
            }
        }

        Item { Layout.preferredHeight: Style.Space.xs }
    }

    footer: Rectangle {
        implicitHeight: 64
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
            anchors.margins: Style.Space.lg

            Label {
                Layout.fillWidth: true
                text: qsTr("删除会清理历史、设置和日志。自选或共享的接收目录始终保留。")
                color: Style.Color.textWeakStrong
                font.pixelSize: Style.Type.caption
                wrapMode: Text.Wrap
            }

            Button {
                objectName: "instanceManagerCloseButton"
                flat: true
                text: qsTr("关闭")
                onClicked: instanceManagerDialog.reject()
            }
        }
    }

    // 删除前二次确认，确认后才动数据
    Dialog {
        id: removeConfirm
        objectName: "instanceRemoveConfirmDialog"
        anchors.centerIn: Overlay.overlay
        width: 420
        modal: true
        title: qsTr("删除实例数据")

        contentItem: Label {
            objectName: "instanceRemoveConfirmText"
            width: removeConfirm.availableWidth
            textFormat: Text.PlainText
            text: instanceManagerDialog.pendingDirectory.length > 0
                  ? qsTr("删除实例 #%1 的历史、设置、日志及以下默认目录内的所有文件？此操作无法撤销。\n%2")
                      .arg(instanceManagerDialog.pendingRemoveInstance).arg(instanceManagerDialog.pendingDirectory)
                  : qsTr("删除实例 #%1 的历史、设置和日志？接收目录将保留。此操作无法撤销。")
                      .arg(instanceManagerDialog.pendingRemoveInstance)
            wrapMode: Text.WrapAnywhere
            color: Style.Color.textMain
        }

        footer: DialogButtonBox {
            Button {
                objectName: "instanceRemoveConfirmButton"
                text: qsTr("删除")
                onClicked: {
                    instanceManagerDialog.hintText =
                        AppController.removeInstance(instanceManagerDialog.pendingRemoveInstance,
                                                     instanceManagerDialog.pendingDirectory)
                    instanceManagerDialog.pendingRemoveInstance = -1
                    removeConfirm.close()
                }
            }

            Button {
                objectName: "instanceRemoveCancelButton"
                text: qsTr("取消")
                onClicked: {
                    instanceManagerDialog.pendingRemoveInstance = -1
                    removeConfirm.close()
                }
            }
        }
    }
}
