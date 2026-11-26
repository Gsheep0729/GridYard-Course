/**
* @file    HistoryDialog.qml
* @version 1.0.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   按会话标识查询历史
*
* 沿用历史弹窗既有的外壳、页眉与内边距，查询结果由控制器信号回填。
* 会话标识可在打开时预填当前会话，也可手动输入。
*/

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import cqnu.gridyard.client 1.0
import "../utils/Style.js" as Style

Dialog {
    id: historyDialog

    title: qsTr("查询传输历史")
    modal: true
    anchors.centerIn: Overlay.overlay
    // 弹窗宽度三档：历史类归宽档，窗口过窄时随父收
    width: Math.min(680, parent ? parent.width - 48 : 680)
    leftPadding: Style.Space.lg
    rightPadding: Style.Space.lg
    bottomPadding: Style.Space.lg

    // 打开时预填的会话标识，空串表示由用户输入
    property string presetSession: ""
    // 查询结果文字
    property string queryResult: ""

    onAboutToShow: {
        queryResult = ""
        sessionField.text = presetSession
    }

    background: Rectangle {
        color: Style.Color.window
        radius: Style.Radius.md
        border.color: Style.Color.border
    }

    header: DialogHeader {
        title: historyDialog.title
        subtitle: qsTr("历史保存在本机，按文件会话标识查询，重启后仍可检索。")
        onCloseClicked: historyDialog.close()
    }

    contentItem: ColumnLayout {
        spacing: Style.Space.md

        Label {
            text: qsTr("会话标识")
            font.pixelSize: Style.Type.body
            color: Style.Color.textSecondary
        }

        TextField {
            id: sessionField
            objectName: "historySessionInput"
            Layout.fillWidth: true
            placeholderText: qsTr("输入会话标识")
            selectByMouse: true
            onAccepted: historyDialog.query()
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Style.Space.sm

            Button {
                objectName: "historyQueryButton"
                Material.elevation: 0
                text: qsTr("查询")
                onClicked: historyDialog.query()
            }

            Item { Layout.fillWidth: true }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: historyResultLabel.implicitHeight + Style.Space.md * 2
            visible: historyDialog.queryResult.length > 0
            color: Style.Color.surfaceSoft
            radius: Style.Radius.sm
            border.color: Style.Color.border
            border.width: 1

            Label {
                id: historyResultLabel
                objectName: "historyResultLabel"
                anchors.fill: parent
                anchors.margins: Style.Space.md
                text: historyDialog.queryResult
                color: Style.Color.textSecondary
                font.pixelSize: Style.Type.body
                wrapMode: Text.WrapAnywhere
            }
        }
    }

    // 提交查询，结果由控制器信号返回
    function query(): void {
        if (sessionField.text.trim().length === 0) {
            historyDialog.queryResult = qsTr("请输入会话标识。")
            return
        }
        historyDialog.queryResult = qsTr("正在查询…")
        AppController.queryHistory(sessionField.text.trim())
    }

    Connections {
        target: AppController
        function onHistoryQueryResult(message) {
            historyDialog.queryResult = message
        }
    }
}
