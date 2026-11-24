/**
* @file    AddDeviceDialog.qml
* @version 1.0.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   手动添加设备对话框
*
* 只录入 IPv4 与端口，端口范围沿用现有输入校验。条目本身不做联网探测，
* 添加后固定显示未验证；重复端点由控制器定位原条目。
*/

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import cqnu.gridyard.client 1.0
import "../utils/Style.js" as Style

Dialog {
    id: addDeviceDialog

    title: qsTr("添加设备")
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 520
    leftPadding: Style.Space.xl
    rightPadding: Style.Space.xl
    bottomPadding: Style.Space.lg

    // 行内错误：地址或端口不合法时的原因
    property string _manualError: ""

    signal deviceAdded()

    onAboutToShow: {
        _manualError = ""
        manualHostField.text = ""
        manualPortSpin.value = 35100
        manualHostField.forceActiveFocus()
    }

    background: Rectangle {
        color: Style.Color.window
        radius: Style.Radius.md
        border.color: Style.Color.border
    }

    header: DialogHeader {
        title: qsTr("添加设备")
        subtitle: qsTr("填写对方电脑的 IPv4 地址与端口，添加后在右侧会话发送文件。")
        onCloseClicked: addDeviceDialog.close()
    }

    contentItem: ColumnLayout {
        spacing: Style.Space.sm

        // 读屏语义：弹窗本体不是 Item，由内容根承载 Dialog 角色
        Accessible.role: Accessible.Dialog
        Accessible.name: addDeviceDialog.title

        Label {
            objectName: "addManualHintText"
            text: qsTr("同一 IP 的不同端口视为不同设备，可用于本机多实例。")
            font.pixelSize: 13
            color: Style.Color.textSecondary
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Style.Space.sm

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Style.Space.xs

                Label {
                    text: qsTr("IP 地址")
                    font.pixelSize: 12
                    color: Style.Color.textSecondary
                }

                TextField {
                    id: manualHostField
                    objectName: "manualHostField"
                    Layout.fillWidth: true
                    placeholderText: qsTr("例如：10.10.10.100")
                    selectByMouse: true
                    Accessible.name: qsTr("IP 地址")
                    onAccepted: addDeviceDialog.submit()
                }
            }

            ColumnLayout {
                Layout.preferredWidth: 130
                spacing: Style.Space.xs

                Label {
                    text: qsTr("端口")
                    font.pixelSize: 12
                    color: Style.Color.textSecondary
                }

                SpinBox {
                    id: manualPortSpin
                    objectName: "manualPortSpin"
                    Layout.fillWidth: true
                    from: 1024
                    to: 65535
                    value: 35100
                    editable: true
                    // C 区域无千分位，端口不显示逗号分组
                    locale: Qt.locale("C")
                    Accessible.name: qsTr("端口")
                    onValueModified: addDeviceDialog._manualError = ""
                }
            }
        }

        Label {
            objectName: "addManualErrorText"
            Layout.fillWidth: true
            visible: addDeviceDialog._manualError.length > 0
            text: addDeviceDialog._manualError
            color: Style.Color.error
            font.pixelSize: 12
            wrapMode: Text.Wrap
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }

        Button {
            objectName: "addManualConfirmButton"
            Material.elevation: 0
            highlighted: true
            implicitHeight: 32
            font.pixelSize: Style.Type.body
            Layout.alignment: Qt.AlignRight
            text: qsTr("添加")
            Accessible.name: text
            onClicked: addDeviceDialog.submit()
        }
    }

    // 校验并提交，失败保留弹窗与行内提示
    function submit(): void {
        const error = AppController.addDevice(manualHostField.text, manualPortSpin.value)
        if (error.length > 0) {
            addDeviceDialog._manualError = error
            return
        }
        addDeviceDialog._manualError = ""
        addDeviceDialog.close()
        addDeviceDialog.deviceAdded()
    }
}
