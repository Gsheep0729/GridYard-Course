/**
* @file    HomePlaceholder.qml
* @version 1.0.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   未选中会话时的空状态占位
*
* 会话区没有选中设备时展示的品牌占位与引导文案，纯视觉组件。
*/

import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import "../utils/Style.js" as Style

Item {
    id: homePlaceholder

    // 品牌徽标与字标走图标槽，标题与说明收敛到统一档式
    EmptyState {
        objectName: "homePlaceholderState"
        anchors.centerIn: parent
        width: Math.min(parent.width - 80, 420)
        spacing: Style.Space.lg
        icon: Column {
            spacing: Style.Space.sm
            width: Math.max(brandMark.width, brandWordmark.implicitWidth)

            Item {
                id: brandMark
                anchors.horizontalCenter: parent.horizontalCenter
                width: 96
                height: 96
                opacity: 0.34

                Image {
                    id: brandMarkSource
                    anchors.fill: parent
                    source: "../icons/gridyard-mono.svg"
                    sourceSize.width: width
                    sourceSize.height: height
                    visible: false
                }

                MultiEffect {
                    anchors.fill: brandMarkSource
                    source: brandMarkSource
                    // 单色母版使用 currentColor，Qt 默认按黑色栅格化，先提亮再着色为品牌主色
                    brightness: 1.0
                    colorization: 1.0
                    colorizationColor: Style.Color.primary
                }
            }

            Label {
                id: brandWordmark
                anchors.horizontalCenter: parent.horizontalCenter
                text: "GridYard"
                color: Style.Color.primary
                font.pixelSize: Style.Type.title
                font.bold: true
                opacity: 0.34
            }
        }
        title: qsTr("选择一台设备开始会话")
        desc: qsTr("在设备列表中添加一台设备，即可在右侧发送文件")
    }
}
