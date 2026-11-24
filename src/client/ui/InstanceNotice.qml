/**
* @file    InstanceNotice.qml
* @version 1.1.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   重复启动时的最小提示窗口
*
* 只说明已有一个 GridYard 在本机运行，不读任何业务状态，也不装配控制器；
* 关窗或点「退出」都结束本次启动，已运行的窗口由请求文件唤起。
*/

import QtQuick
import QtQuick.Controls

ApplicationWindow {
    id: noticeWindow

    width: 400
    height: 180
    visible: true
    title: qsTr("GridYard 已在运行")
    color: "#F5F7FA"

    onClosing: Qt.quit()

    Column {
        anchors.centerIn: parent
        width: parent.width - 48
        spacing: 14

        Label {
            objectName: "instanceNoticeText"
            width: parent.width
            text: qsTr("已有一个 GridYard 在本机运行。")
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            font.pixelSize: 15
            color: "#111827"
        }

        Label {
            width: parent.width
            text: qsTr("已请求把已运行的窗口显示到前台，请查看该窗口。")
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            font.pixelSize: 12
            color: "#6B7280"
        }

        Button {
            objectName: "instanceNoticeCloseButton"
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("退出")
            onClicked: Qt.quit()
        }
    }
}
