/**
* @file    DeviceSessionView.qml
* @version 1.0.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   选中会话页
*
* 顶部展示会话标题、副行与历史入口，中部承载当前会话的文件任务卡，
* 底部沿用附件区既有布局：加号选择文件、待发送文件名与发送动作。
* 数据一律经控制器属性读取，操作以信号或控制器意图上报。
*/

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import cqnu.gridyard.client 1.0
import "../utils/Style.js" as Style

Frame {
    id: deviceSessionView

    // 会话所属的任务是否就是当前在途任务
    readonly property bool taskVisible: AppController.transferName.length > 0
                                        && AppController.taskOwnerKey === AppController.selectedKey
    // 当前选中是否为设备条目；接收会话不提供发送入口
    readonly property bool deviceSelected: AppController.selectionIsDevice
    // 输入区逻辑最大宽度：大窗下整行居中收敛
    readonly property int kComposerMaxWidth: 860
    // 待发送文件只在冻结目标所属的会话里展示，切到别处须先回到原会话
    readonly property bool pendingVisible: AppController.pendingFileReady
                                           && AppController.pendingTargetKey === AppController.selectedKey
    // 接收任务的标题与任务卡使用同一状态，失败时不显示成功色
    readonly property color sessionColor: {
        if (deviceSelected) return Style.Color.textWeakStrong
        switch (AppController.transferPhase) {
        case "completed": return Style.Color.success
        case "failed":
        case "rejected":
        case "cancelled": return Style.Color.error
        case "waiting_confirm": return Style.Color.warning
        default: return Style.Color.primary
        }
    }
    // 输入区实际高度，供 Toast 底部让位
    readonly property real composerHeight: composerBar.height

    signal filePickRequested()
    signal historyRequested()
    // 任务卡上的去确认入口，由主窗口打开全局确认弹窗
    signal confirmRequested()

    background: Rectangle { color: "transparent" }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 标题栏：设备或接收会话的名称、副行与动作入口
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 58
            color: Style.Color.surface

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Style.Space.lg
                anchors.rightMargin: Style.Space.md
                anchors.topMargin: Style.Space.sm
                anchors.bottomMargin: Style.Space.sm
                spacing: Style.Space.md

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        objectName: "sessionTitleLabel"
                        text: AppController.selectedName
                        font.pixelSize: Style.Type.heading
                        font.bold: true
                        color: Style.Color.textMain
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }

                    RowLayout {
                        spacing: Style.Space.xs

                        // 状态圆点：设备条目尚未验证，接收会话随任务在途变化
                        Rectangle {
                            Layout.preferredWidth: 7
                            Layout.preferredHeight: 7
                            radius: width / 2
                            color: deviceSessionView.deviceSelected ? Style.Color.textWeak : deviceSessionView.sessionColor
                        }

                        Label {
                            objectName: "sessionSubtitleLabel"
                            text: AppController.selectedSubtitle
                            color: Style.Color.textMuted
                            font.pixelSize: Style.Type.caption
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Label {
                            objectName: "sessionStatusLabel"
                            text: AppController.selectedStatus
                            color: deviceSessionView.sessionColor
                            font.pixelSize: Style.Type.caption
                            font.bold: true
                        }
                    }
                }

                // 历史入口：白底圆形图标按钮，边框与悬停底色沿用既有形制
                ToolButton {
                    id: historyButton
                    objectName: "sessionHistoryButton"
                    Accessible.name: qsTr("历史")
                    Layout.preferredHeight: 32
                    leftPadding: 8
                    rightPadding: 8
                    ToolTip.text: qsTr("查看该会话的历史记录")
                    ToolTip.delay: 500
                    ToolTip.visible: hovered
                    onClicked: deviceSessionView.historyRequested()
                    contentItem: GlyphIcon {
                        glyph: "../icons/icon-history.svg"
                        iconColor: historyButton.hovered ? Style.Color.primaryStrong
                                                         : Style.Color.textSecondary
                        implicitWidth: 16
                        implicitHeight: 16
                    }
                    background: Rectangle {
                        radius: historyButton.height / 2
                        color: historyButton.hovered ? Style.Color.primarySoft : Style.Color.window
                        border.color: Style.Color.border
                        border.width: 1
                    }
                }
            }
        }

        // 分隔线
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Style.Color.border
        }

        // 会话中部：当前任务的卡片，或本会话尚无任务的说明
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Flickable {
                id: taskArea
                anchors.fill: parent
                anchors.margins: Style.Space.lg
                clip: true
                contentHeight: taskColumn.implicitHeight

                // 卡片宽度与靠右位置取自时间线的侧向排列公式
                ColumnLayout {
                    id: taskColumn
                    width: Math.min(taskArea.width * 0.86,
                                    Math.max(280, taskArea.width * 0.76))
                    x: Math.max(Style.Space.sm, taskArea.width - width)
                    spacing: Style.Space.md

                    TransferTaskCard {
                        visible: deviceSessionView.taskVisible
                        Layout.fillWidth: true
                        taskType: AppController.transferTaskType
                        taskName: AppController.transferName
                        phase: AppController.transferPhase
                        statusText: AppController.transferState
                        peerName: AppController.transferPeer
                        sessionId: AppController.transferSession
                        savedPath: AppController.transferPath
                        progress: Math.round(AppController.transferRatio * 100)
                        bytesTransferred: AppController.transferProcessed
                        totalBytes: AppController.transferTotal
                        prepareProcessed: AppController.prepareProcessed
                        prepareRatio: AppController.prepareRatio
                        canCancel: AppController.transferBusy
                        offerPending: AppController.offerPending

                        onCancelRequested: AppController.cancelTransfer()
                        onConfirmRequested: deviceSessionView.confirmRequested()
                    }

                    EmptyState {
                        objectName: "sessionEmptyState"
                        visible: !deviceSessionView.taskVisible
                        Layout.fillWidth: true
                        title: qsTr("还没有会话记录")
                        desc: qsTr("选择文件并确认发送后，任务会显示在这里")
                    }
                }
            }
        }

        // 分隔线
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Style.Color.border
        }

        // 底部附件区：加号选择文件、待发送文件名与发送动作
        Rectangle {
            id: composerBar
            Layout.fillWidth: true
            // 错误行可见时额外让出一行，避免压住单行盒
            Layout.preferredHeight: composerRow.height + Style.Space.sm * 2
                                    + (sendErrorLabel.visible ? sendErrorLabel.implicitHeight + 2 : 0)
            color: Style.Color.surface

            RowLayout {
                id: composerRow
                anchors.top: parent.top
                anchors.topMargin: Style.Space.sm
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(parent.width - Style.Space.sm * 2,
                                deviceSessionView.kComposerMaxWidth)
                height: 44
                spacing: Style.Space.sm

                // 输入槽：加号在左，待发送文件名占据原输入位置
                Rectangle {
                    id: inputBox
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: Style.Radius.sm
                    color: deviceSessionView.deviceSelected ? Style.Color.window : Style.Color.surfaceSoft
                    border.color: Style.Color.border
                    border.width: 1

                    ToolButton {
                        id: attachButton
                        objectName: "attachFileButton"
                        anchors.left: parent.left
                        anchors.leftMargin: Style.Space.xs
                        anchors.verticalCenter: parent.verticalCenter
                        width: 44
                        height: 44
                        enabled: deviceSessionView.deviceSelected
                        Accessible.name: qsTr("选择文件")
                        contentItem: GlyphIcon {
                            glyph: "../icons/icon-plus.svg"
                            iconColor: Style.Color.textMain
                            implicitWidth: 20
                            implicitHeight: 20
                        }
                        ToolTip.text: deviceSessionView.deviceSelected
                                      ? qsTr("选择要发送的文件")
                                      : qsTr("接收会话不提供发送入口")
                        ToolTip.delay: 500
                        ToolTip.visible: attachButton.hovered
                        onClicked: deviceSessionView.filePickRequested()
                    }

                    // 待发送文件：选择器返回后才出现，目标为冻结时的端点
                    RowLayout {
                        id: pendingRow
                        anchors.left: attachButton.right
                        anchors.leftMargin: Style.Space.xs
                        anchors.right: parent.right
                        anchors.rightMargin: Style.Space.sm
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Style.Space.xs
                        visible: deviceSessionView.pendingVisible

                        FileTypeIcon {
                            objectName: "pendingFileIcon"
                            fileName: AppController.pendingFileName
                            Layout.preferredWidth: 16
                            Layout.preferredHeight: 16
                        }

                        Label {
                            objectName: "pendingFileLabel"
                            Layout.fillWidth: true
                            text: AppController.pendingFileName
                            color: Style.Color.textMain
                            font.pixelSize: Style.Type.body
                            elide: Text.ElideMiddle
                        }

                        ToolButton {
                            objectName: "clearPendingFileButton"
                            Accessible.name: qsTr("放弃待发送文件")
                            contentItem: GlyphIcon {
                                glyph: "../icons/icon-close.svg"
                                iconColor: Style.Color.textSecondary
                                implicitWidth: 12
                                implicitHeight: 12
                            }
                            onClicked: AppController.cancelPendingFile()
                        }
                    }

                    // 占位提示：没有待发送文件时显示，按冻结目标说明去向
                    Label {
                        objectName: "composerPlaceholderLabel"
                        anchors.left: attachButton.right
                        anchors.leftMargin: Style.Space.sm
                        anchors.right: parent.right
                        anchors.rightMargin: Style.Space.sm
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !deviceSessionView.pendingVisible
                        text: deviceSessionView.deviceSelected
                              ? qsTr("点「＋」选择文件，确认后发送给 %1").arg(AppController.selectedName)
                              : qsTr("接收会话，暂无待发送文件")
                        color: Style.Color.textWeak
                        font.pixelSize: Style.Type.body
                        elide: Text.ElideRight
                    }
                }

                // 发送按钮：只对暂存文件有效，高度与加号统一 44
                Button {
                    id: sendFileButton
                    objectName: "sendFileButton"
                    Material.elevation: 0
                    text: qsTr("发送文件")
                    highlighted: true
                    enabled: deviceSessionView.pendingVisible && !AppController.transferBusy
                    Layout.preferredHeight: 44
                    Layout.alignment: Qt.AlignVCenter
                    onClicked: AppController.sendPendingFile()
                    ToolTip.text: deviceSessionView.pendingVisible
                                  ? qsTr("发送给 %1").arg(AppController.pendingTargetLabel)
                                  : qsTr("请先选择文件")
                    ToolTip.delay: 500
                    ToolTip.visible: sendFileButton.hovered
                }
            }

            // 发送入口错误提示：仅在有内容时显示
            Label {
                id: sendErrorLabel
                objectName: "sendErrorLabel"
                anchors.left: parent.left
                anchors.leftMargin: Style.Space.md
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 2
                text: AppController.sendError
                color: Style.Color.error
                font.pixelSize: Style.Type.caption
                visible: text.length > 0
            }
        }
    }
}
