/**
* @file    TransferTaskCard.qml
* @version 1.0.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   传输任务卡片
*
* 沿用任务卡既有的尺寸、成对状态徽标、进度条与取消动作，数据改为课程控制器
* 发布的当前会话属性。取消与移除只上抛信号，不在这里直调业务接口。
*/

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "../utils/FormatUtils.js" as FormatUtils
import "../utils/Style.js" as Style

Frame {
    id: taskCard

    required property string taskType     // send 或 receive
    required property string taskName
    required property string phase        // preparing/connecting/waiting_confirm/transferring/completed/failed/rejected/cancelled
    required property string statusText
    required property string peerName
    required property string sessionId
    required property string savedPath
    required property int progress        // 0-100
    required property double bytesTransferred
    required property double totalBytes
    required property bool canCancel
    required property bool offerPending
    property double prepareProcessed: 0
    property double prepareRatio: 0

    signal cancelRequested()
    signal confirmRequested()

    readonly property color kRunningColor: Style.Color.primary
    readonly property color kSuccessColor: Style.Color.success
    readonly property color kFailedColor: Style.Color.error
    readonly property color kWaitingColor: Style.Color.warning
    readonly property color kFileBgColor: Style.Color.window
    readonly property color kFailedBgColor: Style.Color.errorSoft
    readonly property int kColorDuration: Style.Motion.base
    readonly property int kProgressDuration: Style.Motion.slow
    readonly property bool isPreparing: phase === "preparing"
    readonly property bool isConnecting: phase === "connecting"
    readonly property bool isFinished: phase === "completed" || phase === "failed"
                                       || phase === "rejected" || phase === "cancelled"

    implicitHeight: contentColumn.implicitHeight + Style.Space.md * 2
    Layout.preferredHeight: implicitHeight

    // 阶段色：准备与连接用主色，等待用警告色，在途用主色，完成用成功色，失败族用错误色
    function statusColor(): color {
        switch (phase) {
        case "preparing":
        case "connecting":      return kRunningColor
        case "waiting_confirm": return kWaitingColor
        case "transferring":    return kRunningColor
        case "completed":       return kSuccessColor
        case "failed":
        case "rejected":
        case "cancelled":       return kFailedColor
        default:                return Style.Color.textWeak
        }
    }

    // 卡片底色：失败族用错误浅底，其余用比时间线底亮一档的窗口色
    function backgroundColor(): color {
        return (phase === "failed" || phase === "rejected" || phase === "cancelled")
                ? kFailedBgColor : kFileBgColor
    }

    // 卡片描边：在途随状态色引导注意力，已结束的普通卡改用更浅的细边
    function borderColor(): color {
        if (!isFinished) return statusColor()
        return phase === "completed" ? Style.Color.borderSoft : Style.Color.border
    }

    // 方向标识颜色：失败族随状态转红，其余保持发送蓝与接收紫
    function directionColor(): color {
        if (phase === "failed" || phase === "rejected" || phase === "cancelled") return kFailedColor
        return taskType === "send" ? Style.Color.primary : Style.Color.receiveAccent
    }

    // 状态徽标底色：浅底深字，失败族走专用键从卡底上圈出来
    function statusBg(): color {
        switch (phase) {
        case "completed":    return Style.Color.statusOkBg
        case "failed":
        case "rejected":
        case "cancelled":    return Style.Color.statusErrBgCard
        case "preparing":
        case "connecting":
        case "transferring": return Style.Color.primarySoft
        default:             return Style.Color.statusWarnBg
        }
    }

    // 状态徽标字色：与底色成对
    function statusFg(): color {
        switch (phase) {
        case "completed":    return Style.Color.statusOkFg
        case "failed":
        case "rejected":
        case "cancelled":    return Style.Color.statusErrFg
        case "preparing":
        case "connecting":
        case "transferring": return Style.Color.primaryStrong
        default:             return Style.Color.statusWarnFg
        }
    }

    background: Rectangle {
        radius: Style.Radius.sm
        color: taskCard.backgroundColor()
        border.color: taskCard.borderColor()
        border.width: 1

        // 状态切换时边框颜色带过渡动画，避免视觉跳变
        Behavior on border.color {
            ColorAnimation {
                duration: taskCard.kColorDuration
                easing.type: Easing.OutCubic
            }
        }
    }

    ColumnLayout {
        id: contentColumn
        anchors.fill: parent
        anchors.margins: Style.Space.md
        spacing: Style.Space.xs

        // 第一行：方向标识 + 文件名 + 状态徽标
        RowLayout {
            Layout.fillWidth: true
            spacing: Style.Space.sm

            Label {
                objectName: "transferDirectionLabel"
                text: taskCard.taskType === "send" ? "↑" : "↓"
                color: taskCard.directionColor()
                font.pixelSize: 16
                font.bold: true
                Layout.alignment: Qt.AlignVCenter
            }

            FileTypeIcon {
                objectName: "transferFileTypeIcon"
                fileName: taskCard.taskName
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
            }

            Label {
                objectName: "transferNameLabel"
                textFormat: Text.PlainText
                text: taskCard.taskName
                font.pixelSize: 14
                font.bold: true
                color: Style.Color.textMain
                elide: Text.ElideMiddle
                Layout.fillWidth: true
            }

            Rectangle {
                objectName: "statusBadge"
                Layout.preferredWidth: statusLabel.implicitWidth + 12
                Layout.preferredHeight: statusLabel.implicitHeight + 4
                radius: Style.Radius.badge
                color: taskCard.statusBg()
                border.width: 1
                border.color: taskCard.statusFg()
                Accessible.role: Accessible.Indicator
                Accessible.name: qsTr("状态：") + taskCard.statusText

                Behavior on color {
                    ColorAnimation {
                        duration: taskCard.kColorDuration
                        easing.type: Easing.OutCubic
                    }
                }

                Label {
                    id: statusLabel
                    objectName: "transferStateLabel"
                    anchors.centerIn: parent
                    text: taskCard.statusText
                    font.pixelSize: Style.Type.badge
                    color: taskCard.statusFg()
                    font.bold: true
                    Accessible.ignored: true
                }
            }
        }

        // 第二行：收发对象与文件体积
        RowLayout {
            Layout.fillWidth: true
            spacing: Style.Space.md

            Label {
                objectName: "transferPeerLabel"
                text: taskCard.taskType === "send"
                      ? qsTr("发送给 %1").arg(taskCard.peerName || qsTr("未知设备"))
                      : qsTr("来自 %1").arg(taskCard.peerName || qsTr("未知设备"))
                font.pixelSize: 12
                color: Style.Color.textMuted
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            Label {
                objectName: "transferSizeLabel"
                text: FormatUtils.formatBytes(taskCard.totalBytes)
                font.pixelSize: 12
                color: Style.Color.textMuted
                visible: taskCard.totalBytes > 0
            }
        }

        // 第三行：准备阶段展示摘要校验进度，连接阶段用不定态动画，传输中与完成态展示发送进度
        ProgressBar {
            objectName: "transferProgressBar"
            from: 0
            to: 100
            value: taskCard.isPreparing ? Math.round(taskCard.prepareRatio * 100) : taskCard.progress
            indeterminate: taskCard.isConnecting || (taskCard.isPreparing && taskCard.totalBytes <= 0)
            // 进度条强调色取配色主色，避免控件样式的默认强调色介入
            Material.accent: Style.Color.primary
            Layout.fillWidth: true
            visible: taskCard.isPreparing || taskCard.isConnecting
                     || taskCard.phase === "transferring" || taskCard.phase === "completed"

            Behavior on value {
                enabled: taskCard.isPreparing || taskCard.phase === "transferring"
                SmoothedAnimation {
                    duration: taskCard.kProgressDuration
                }
            }
        }

        // 第四行：阶段提示/字节数、百分比、去确认与取消
        RowLayout {
            Layout.fillWidth: true
            spacing: Style.Space.sm

            Label {
                objectName: "transferBytesLabel"
                text: taskCard.isPreparing
                      ? (taskCard.totalBytes > 0
                         ? qsTr("正在校验 · %1 / %2").arg(FormatUtils.formatBytes(taskCard.prepareProcessed))
                                                     .arg(FormatUtils.formatBytes(taskCard.totalBytes))
                         : qsTr("正在读取文件信息…"))
                      : taskCard.isConnecting
                        ? qsTr("正在连接对端…")
                        : taskCard.phase === "waiting_confirm" && taskCard.taskType === "send"
                          ? qsTr("请求已发出，等待确认…")
                          : FormatUtils.formatBytes(taskCard.bytesTransferred) + " / "
                            + FormatUtils.formatBytes(taskCard.totalBytes)
                font.pixelSize: 12
                color: Style.Color.textSecondary
                elide: Text.ElideRight
                visible: taskCard.isPreparing || taskCard.isConnecting
                         || (taskCard.phase === "waiting_confirm" && taskCard.taskType === "send")
                         || taskCard.phase === "transferring" || taskCard.isFinished
            }

            Item { Layout.fillWidth: true }

            Label {
                objectName: "transferPercentLabel"
                text: (taskCard.isPreparing ? Math.round(taskCard.prepareRatio * 100) : taskCard.progress) + "%"
                font.pixelSize: 12
                font.bold: true
                color: taskCard.kRunningColor
                visible: (taskCard.isPreparing && taskCard.totalBytes > 0) || taskCard.phase === "transferring"
            }

            Button {
                objectName: "confirmReceiveButton"
                text: qsTr("去确认")
                flat: true
                visible: taskCard.offerPending
                onClicked: taskCard.confirmRequested()
            }

            Button {
                objectName: "cancelTransferButton"
                text: qsTr("取消")
                flat: true
                visible: taskCard.canCancel
                onClicked: taskCard.cancelRequested()
            }
        }

        // 同名避让后以实际发布路径为准，悬停可读完整地址
        Label {
            objectName: "transferSavedPathLabel"
            Layout.fillWidth: true
            visible: taskCard.taskType === "receive" && taskCard.phase === "completed" && taskCard.savedPath.length > 0
            text: qsTr("已保存到 %1").arg(taskCard.savedPath)
            textFormat: Text.PlainText
            color: Style.Color.textSecondary
            elide: Text.ElideMiddle
            font.pixelSize: Style.Type.caption
            HoverHandler { id: savedPathHover }
            ToolTip.visible: savedPathHover.hovered && truncated
            ToolTip.delay: 400
            ToolTip.text: taskCard.savedPath
        }

        // 会话标识行：历史查询按此标识检索
        Label {
            Layout.fillWidth: true
            text: qsTr("会话：%1").arg(taskCard.sessionId)
            color: Style.Color.textMuted
            elide: Text.ElideMiddle
            font.pixelSize: Style.Type.caption
        }
    }
}
