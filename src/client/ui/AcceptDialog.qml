/**
* @file    AcceptDialog.qml
* @version 1.0.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   接收确认弹窗
*
* 沿用接收确认弹窗既有的外壳、文件信息卡与页脚动作。来件信息由控制器
* 属性提供，接受或拒绝经控制器投递；弹窗在任意会话下都可打开。
*/

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

import "../utils/Style.js" as Style

Dialog {
    id: acceptDialog

    title: qsTr("接收文件")
    modal: true
    anchors.centerIn: Overlay.overlay
    // 弹窗宽度三档：确认类归窄档
    width: 420

    // 来件信息始终跟随控制器，按下按钮时记住用户看到的那一代请求
    property string senderName: ""
    property string fileName: ""
    property string fileSizeText: ""

    required property double generation

    signal acceptRequested(double generation)
    signal rejectRequested(double generation)

    contentItem: ColumnLayout {
        spacing: Style.Space.lg

        // 读屏语义：弹窗本体不是 Item，由内容根承载 Dialog 角色
        Accessible.role: Accessible.Dialog
        Accessible.name: acceptDialog.title
        Accessible.description: qsTr("来自 ") + acceptDialog.senderName + qsTr(" 的传输请求")

        Label {
            objectName: "acceptSenderLabel"
            textFormat: Text.PlainText
            text: qsTr("来自 ") + acceptDialog.senderName + qsTr(" 的传输请求")
            font.pixelSize: 16
            font.bold: true
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Style.Color.textMain
        }

        Rectangle {
            objectName: "acceptFileInfoCard"
            Layout.fillWidth: true
            implicitHeight: fileInfoLayout.implicitHeight + 24
            color: Style.Color.surfaceSoft
            radius: Style.Radius.sm
            border.color: Style.Color.border
            border.width: 1

            RowLayout {
                id: fileInfoLayout
                anchors.fill: parent
                anchors.margins: Style.Space.md
                spacing: Style.Space.sm

                FileTypeIcon {
                    objectName: "acceptFileTypeIcon"
                    fileName: acceptDialog.fileName
                    Layout.preferredWidth: 16
                    Layout.preferredHeight: 16
                }

                Label {
                    objectName: "acceptFileNameLabel"
                    textFormat: Text.PlainText
                    text: acceptDialog.fileName
                    font.pixelSize: 14
                    font.bold: true
                    color: Style.Color.textMain
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }

                Label {
                    objectName: "acceptFileSizeLabel"
                    text: qsTr("%1 字节").arg(acceptDialog.fileSizeText)
                    font.pixelSize: 12
                    color: Style.Color.textMuted
                }
            }
        }

        Label {
            objectName: "acceptQuestionText"
            text: qsTr("是否接受此文件？")
            font.pixelSize: 14
            color: Style.Color.textSecondary
            Layout.alignment: Qt.AlignHCenter
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
    }

    footer: DialogButtonBox {
        background: Rectangle { color: "transparent" }
        alignment: Qt.AlignRight
        topPadding: 4
        bottomPadding: 16
        rightPadding: 16

        // 拒绝不挂 RejectRole：Esc 等直接关闭与明确拒绝的语义必须分开
        Button {
            objectName: "rejectTransferButton"
            text: qsTr("拒绝")
            Accessible.name: text
            flat: true
            property double pressedGeneration: 0
            onPressed: pressedGeneration = acceptDialog.generation
            onCanceled: pressedGeneration = 0
            onClicked: {
                acceptDialog.rejectRequested(pressedGeneration || acceptDialog.generation)
                pressedGeneration = 0
            }
        }

        Button {
            objectName: "acceptTransferButton"
            text: qsTr("接收")
            Accessible.name: text
            highlighted: true
            Material.elevation: 0
            property double pressedGeneration: 0
            onPressed: pressedGeneration = acceptDialog.generation
            onCanceled: pressedGeneration = 0
            onClicked: {
                acceptDialog.acceptRequested(pressedGeneration || acceptDialog.generation)
                pressedGeneration = 0
            }
        }
    }
}
