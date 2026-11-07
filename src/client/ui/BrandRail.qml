/**
* @file    BrandRail.qml
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   左侧窄栏的产品标识
*
* 只承担品牌呈现，不承载导航：课程版窗口只有接收目录一个页面，
* 入口由中栏承担。宽度沿用完整版工具栏的 62 像素。
*/

import QtQuick
import QtQuick.Controls
import "../utils/Style.js" as Style

Rectangle {
    id: rail

    width: Style.Layout.railWidth
    color: Style.Color.surfaceLeft

    // 品牌印记：主色圆角方块内放首字，替代完整版的头像位
    Rectangle {
        id: brandMark
        objectName: "brandMark"
        anchors.top: parent.top
        anchors.topMargin: Style.Space.lg
        anchors.horizontalCenter: parent.horizontalCenter
        width: Style.Size.brandMark
        height: Style.Size.brandMark
        radius: Style.Radius.md
        // 悬停只做一档压深，表明这里是产品的视觉锚点，不承担点击语义
        color: brandMark.hoverActive ? Style.Color.primaryStrong : Style.Color.primary

        // 与 HoverHandler 的 hovered 区分开，避免同名属性遮蔽
        property bool hoverActive: false

        Label {
            anchors.centerIn: parent
            text: qsTr("鸽")
            color: Style.Color.textOnAccent
            font.pixelSize: Style.Type.heading
            font.bold: true
        }

        // 悬停只做轻微提亮，表明这里是产品的视觉锚点
        HoverHandler {
            onHoveredChanged: brandMark.hoverActive = hovered
        }

        Behavior on color {
            ColorAnimation { duration: Style.Motion.base }
        }
    }

    // 竖排产品名：窄栏里横向放不下完整名称
    Label {
        anchors.top: brandMark.bottom
        anchors.topMargin: Style.Space.sm
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - Style.Space.sm
        text: qsTr("鸽邮")
        color: Style.Color.textMuted
        font.pixelSize: Style.Type.badge
        horizontalAlignment: Text.AlignHCenter
    }
}
