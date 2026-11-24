/**
* @file    EmptyState.qml
* @version 1.0.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   统一空态
*
* 图标、标题、说明与补充行收敛为同一套语言；调用方必须给定宽度，
* 否则子行按 parent.width 绑定会塌缩为 0。
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import "../utils/Style.js" as Style

Column {
    id: emptyState

    property Component icon
    property string title: ""
    property string desc: ""
    property Component action
    // desc 之外的补充说明行：调用方直接写子 Label，落入 notesCol
    default property alias notes: notesCol.data

    spacing: Style.Space.sm

    Loader {
        id: iconLoader
        active: emptyState.icon !== null
        sourceComponent: emptyState.icon
        anchors.horizontalCenter: parent.horizontalCenter
    }

    Label {
        width: parent.width
        visible: emptyState.title.length > 0
        text: emptyState.title
        color: Style.Color.textMuted
        font.pixelSize: Style.Type.body
        font.bold: true
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
    }

    Label {
        width: parent.width
        visible: emptyState.desc.length > 0
        text: emptyState.desc
        color: Style.Color.textMuted
        font.pixelSize: Style.Type.caption
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
    }

    Column {
        id: notesCol
        width: parent.width
        spacing: Style.Space.xs
    }

    Loader {
        id: actionLoader
        active: emptyState.action !== null
        sourceComponent: emptyState.action
        anchors.horizontalCenter: parent.horizontalCenter
    }
}
