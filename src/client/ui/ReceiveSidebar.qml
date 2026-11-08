/**
* @file    ReceiveSidebar.qml
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   中栏的接收目录入口
*
* 课程版窗口当前只有接收目录一个页面，入口以选中态呈现。目录查询与
* 重新检查的入口在后续步骤加入，这里不预留点击行为。
*/

import QtQuick
import QtQuick.Controls
import "../utils/Style.js" as Style

Rectangle {
    id: sidebar

    width: Style.Layout.sidebarWidth
    color: Style.Color.surfaceMid

    // 右缘分隔线，与完整版列表区和中栏的分界一致
    Rectangle {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: Style.Size.hairline
        color: Style.Color.borderSoft
    }

    Label {
        id: sectionTitle
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: Style.Space.lg
        anchors.leftMargin: Style.Space.md
        anchors.rightMargin: Style.Space.md
        text: qsTr("接收")
        color: Style.Color.textMuted
        font.pixelSize: Style.Type.caption
    }

    // 接收目录入口：全部内容直接列在入口行里，鼠标经过时提亮
    Rectangle {
        id: receiveEntry
        objectName: "receiveEntry"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: sectionTitle.bottom
        anchors.topMargin: Style.Space.sm
        anchors.leftMargin: Style.Space.sm
        anchors.rightMargin: Style.Space.sm
        height: Style.Size.entryHeight
        radius: Style.Radius.sm
        // 悬停提亮一档：入口本身是当前页，悬停只做轻微反馈
        color: receiveEntry.hoverActive ? Style.Color.primarySoftHover : Style.Color.primarySoft

        // 与 HoverHandler 的 hovered 区分开，避免同名属性遮蔽
        property bool hoverActive: false

        // 文件夹标记：接收方向使用紫色系，与发送侧主色区分
        Rectangle {
            id: folderMark
            anchors.left: parent.left
            anchors.leftMargin: Style.Space.md
            anchors.verticalCenter: parent.verticalCenter
            width: Style.Size.folderMark
            height: Style.Size.folderMark
            radius: Style.Radius.sm
            color: Style.Color.receiveAccentSoft

            Image {
                anchors.centerIn: parent
                width: 20
                height: 20
                source: "../icons/folder.svg"
                sourceSize.width: 20
                sourceSize.height: 20
            }
        }

        Column {
            anchors.left: folderMark.right
            anchors.leftMargin: Style.Space.sm
            anchors.right: parent.right
            anchors.rightMargin: Style.Space.md
            anchors.verticalCenter: parent.verticalCenter
            spacing: Style.Space.xxs

            Label {
                text: qsTr("接收目录")
                color: Style.Color.textMain
                font.pixelSize: Style.Type.body
                font.bold: true
            }

            Label {
                width: parent.width
                text: qsTr("文件保存位置")
                color: Style.Color.textWeakStrong
                font.pixelSize: Style.Type.caption
                elide: Text.ElideRight
            }
        }

        HoverHandler {
            onHoveredChanged: receiveEntry.hoverActive = hovered
        }

        Behavior on color {
            ColorAnimation { duration: Style.Motion.base }
        }
    }
}
