/**
* @file    GlyphIcon.qml
* @version 1.0.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   单色矢量符号图标
*
* 加载 icons/ 下的白色符号 SVG，经 MultiEffect 全量着色为 iconColor；
* 换肤与深浅切换只需改 iconColor 绑定，无需多套色稿。
*/

import QtQuick
import QtQuick.Effects
import "../utils/Style.js" as Style

Item {
    id: glyphIcon

    property url glyph: ""
    // 目标着色色：绑深浅双表即自动跟随系统深浅切换
    property color iconColor: Style.Color.textSecondary

    implicitWidth: 16
    implicitHeight: 16

    // 着色源：隐藏的白色符号位图，按显示尺寸重新栅格化保证锐利
    Image {
        id: glyphSource
        anchors.centerIn: parent
        width: glyphIcon.width
        height: glyphIcon.height
        source: glyphIcon.glyph
        sourceSize.width: width
        sourceSize.height: height
        fillMode: Image.Stretch
        visible: false
    }

    MultiEffect {
        anchors.fill: glyphSource
        source: glyphSource
        colorization: 1.0
        colorizationColor: glyphIcon.iconColor
    }
}
