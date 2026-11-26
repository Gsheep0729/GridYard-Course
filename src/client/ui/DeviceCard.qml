/**
* @file    DeviceCard.qml
* @version 1.0.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   设备列表项 delegate
*
* 沿用设备卡既有的尺寸、选中竖线与悬停底色，数据源改为运行内手动
* 添加的端点条目。端点尚未验证，状态列固定展示未验证。
*/

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../utils/Style.js" as Style

ItemDelegate {
    id: deviceCard
    hoverEnabled: true
    // 键盘可达：显式开 Tab 聚焦后 Return/Enter/Space 激活与焦点环才成立
    activeFocusOnTab: true

    required property string deviceKey
    required property string address
    required property int port
    required property bool isSelected
    required property string statusText
    // 本机实例的标题与副行不走地址，留空时按手动条目的旧写法显示
    property string displayName: ""
    property string subtitle: ""

    readonly property int kCardHeight: 68
    readonly property int kStatusDuration: Style.Motion.slow

    signal cardClicked(string deviceKey)

    height: kCardHeight
    background: Rectangle {
        radius: Style.Radius.sm
        // 选中底色必须重于悬停底色，否则点了设备会以为没点上
        color: deviceCard.isSelected ? Style.Color.primarySoftSelected
             : (deviceCard.hovered ? Style.Color.hoverSoft : Style.Color.transparent)
        // 键盘焦点环：沿用搜索框 primary 描边约定，仅键盘或程序聚焦时出现
        border.width: deviceCard.visualFocus ? 1.5 : 0
        border.color: Style.Color.primary

        // 左侧选中指示条：明确标识当前会话设备
        Rectangle {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.margins: Style.Space.sm
            width: 3
            radius: Style.Radius.xs
            color: Style.Color.primary
            visible: deviceCard.isSelected
        }
    }

    onClicked: deviceCard.activate()

    // 键盘激活与左键点击共用同一条 cardClicked 路径
    function activate() {
        deviceCard.cardClicked(deviceCard.deviceKey)
    }
    Keys.onReturnPressed: function(event) {
        event.accepted = true
        deviceCard.activate()
    }
    Keys.onEnterPressed: function(event) {
        event.accepted = true
        deviceCard.activate()
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: Style.Space.md
        anchors.leftMargin: Style.Space.lg
        spacing: Style.Space.md

        // 设备头像：取地址首字符作为标识
        Rectangle {
            Layout.alignment: Qt.AlignVCenter
            Layout.preferredWidth: 36
            Layout.preferredHeight: 36
            radius: width / 2
            color: Style.Color.primary
            Label {
                anchors.centerIn: parent
                text: deviceCard.displayName.length > 0
                      ? deviceCard.displayName.charAt(0)
                      : (deviceCard.address.length > 0
                         ? deviceCard.address.charAt(0).toUpperCase() : "?")
                color: Style.Color.textOnAccent
                font.pixelSize: Style.Type.body
                font.bold: true
            }
        }

        // 设备信息区域
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Label {
                text: deviceCard.displayName.length > 0 ? deviceCard.displayName : deviceCard.address
                font.pixelSize: Style.Type.body
                font.bold: true
                color: Style.Color.textMain
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            Label {
                text: deviceCard.subtitle.length > 0
                      ? deviceCard.subtitle
                      : qsTr("TCP 端口 %1").arg(deviceCard.port)
                color: Style.Color.textWeakStrong
                font.pixelSize: Style.Type.caption
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
        }

        ColumnLayout {
            Layout.alignment: Qt.AlignVCenter
            spacing: Style.Space.xs

            // 状态圆点：端点未经探测，固定用弱化色
            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 8
                Layout.preferredHeight: 8
                radius: width / 2
                color: Style.Color.textWeak
                opacity: 0.7

                Behavior on color {
                    ColorAnimation {
                        duration: deviceCard.kStatusDuration
                        easing.type: Easing.OutCubic
                    }
                }
            }

            Label {
                text: deviceCard.statusText
                color: Style.Color.textWeakStrong
                font.pixelSize: Style.Type.caption
            }
        }
    }
}
