/**
* @file    PeerListView.qml
* @version 1.0.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   手动设备列表
*
* 顶部搜索位、中间的设备卡列表与底部固定添加入口沿用设备列表既有的
* 尺寸与样式。条目只来自本进程内手动添加的端点，搜索只筛这些条目。
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import cqnu.gridyard.client 1.0
import "../utils/Style.js" as Style

Rectangle {
    id: peerListView

    readonly property int kDeviceCardHeight: 68
    readonly property string searchKeyword: searchInput.text.trim().toLowerCase()
    readonly property bool searchActive: searchKeyword.length > 0
    // 两段顺序拼接成单一模型，段字段供 ListView 分组
    readonly property var filteredRows: rebuildRows()
    // 分段标题的台数：本机段取命中数，手填段在非搜索态保持总数
    readonly property int localRowCount: {
        let count = 0
        for (let index = 0; index < filteredRows.length; index++) {
            if (filteredRows[index].section === "local") count++
        }
        return count
    }
    readonly property int manualRowCount: filteredRows.length - localRowCount

    // 搜索只做本地过滤，不触发任何网络查询
    function matchesEntry(entry: var): bool {
        if (!searchActive) return true
        return String(entry.name).toLowerCase().indexOf(searchKeyword) >= 0
            || String(entry.address).toLowerCase().indexOf(searchKeyword) >= 0
            || String(entry.port).indexOf(searchKeyword) >= 0
    }

    // 按搜索词与开发者开关拼出列表行
    function rebuildRows(): var {
        const rows = []
        if (AppController.developerEnabled) {
            const local = AppController.localInstances
            for (let index = 0; index < local.length; index++) {
                const entry = local[index]
                if (!matchesEntry(entry)) continue
                rows.push({
                    key: entry.key,
                    name: entry.name,
                    address: entry.address,
                    port: entry.port,
                    status: entry.status,
                    section: "local"
                })
            }
        }
        const manual = AppController.devices
        for (let index = 0; index < manual.length; index++) {
            const entry = manual[index]
            if (!matchesEntry(entry)) continue
            rows.push({
                key: entry.key,
                name: entry.name,
                address: entry.address,
                port: entry.port,
                status: entry.status,
                section: "manual"
            })
        }
        return rows
    }

    signal deviceSelected(string deviceKey)
    signal addDeviceRequested()

    color: Style.Color.surfaceMid

    // 搜索区：搜索输入框，清空按钮随输入出现
    Item {
        id: searchArea
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Style.Space.sm
        height: 48

        Rectangle {
            id: searchBox
            anchors.fill: parent
            radius: Style.Radius.sm
            color: Style.Color.window
            border.width: searchInput.activeFocus ? 1.5 : 1
            border.color: searchInput.activeFocus ? Style.Color.primary : Style.Color.border

            Behavior on border.color {
                ColorAnimation { duration: Style.Motion.base }
            }

            TextField {
                id: searchInput
                objectName: "deviceSearchInput"
                anchors.fill: parent
                anchors.leftMargin: Style.Space.md
                anchors.rightMargin: Style.Space.md
                // 文本与光标避开清除按钮
                rightPadding: 16
                verticalAlignment: Text.AlignVCenter
                // 原生占位留空：Material 样式会把占位浮成标签，占位改由自绘承载
                placeholderText: ""
                font.pixelSize: 13
                color: Style.Color.textMain
                clip: true
                selectByMouse: true
                background: Item {
                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: searchInput.leftPadding
                        anchors.right: parent.right
                        text: qsTr("搜索地址或端口")
                        color: Style.Color.textWeak
                        font.pixelSize: 13
                        elide: Text.ElideRight
                        visible: searchInput.text.length === 0
                    }
                }
            }

            ToolButton {
                anchors.right: parent.right
                anchors.rightMargin: Style.Space.xs
                anchors.verticalCenter: parent.verticalCenter
                width: 20
                height: 20
                visible: searchInput.text.length > 0
                Accessible.name: qsTr("清空搜索")
                contentItem: GlyphIcon {
                    glyph: "../icons/icon-close.svg"
                    iconColor: Style.Color.textMain
                    implicitWidth: 12
                    implicitHeight: 12
                }
                onClicked: {
                    searchInput.clear()
                    searchInput.forceActiveFocus()
                }
            }
        }
    }

    // 列表：段标题由分段代理给出，条目按搜索词本地过滤
    ListView {
        id: listView
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: searchArea.bottom
        anchors.topMargin: Style.Space.xs
        anchors.bottom: addDeviceBar.top
        clip: true
        model: peerListView.filteredRows
        section.property: "section"
        section.delegate: Item {
            id: sectionRow

            required property string section

            width: listView.width
            // 非开发者模式下本机段不占位
            height: sectionRow.section === "local" && !AppController.developerEnabled ? 0 : 30

            Label {
                id: sectionTitle
                anchors.left: parent.left
                anchors.leftMargin: Style.Space.lg
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Style.Space.xs
                text: sectionRow.section === "local" ? qsTr("本机测试实例") : qsTr("设备")
                font.pixelSize: 13
                font.bold: true
                color: Style.Color.textSecondary
            }

            Label {
                anchors.right: parent.right
                anchors.rightMargin: Style.Space.lg
                anchors.baseline: sectionTitle.baseline
                text: {
                    if (sectionRow.section === "local") return qsTr("%1 台").arg(peerListView.localRowCount)
                    return peerListView.searchActive
                        ? qsTr("%1 台").arg(peerListView.manualRowCount)
                        : qsTr("%1 台").arg(AppController.devices.length)
                }
                font.pixelSize: 12
                color: peerListView.searchActive ? Style.Color.textWeak : Style.Color.textWeakStrong
            }
        }

        delegate: Item {
            id: peerDelegate

            required property var modelData
            required property int index

            width: listView.width
            height: peerListView.kDeviceCardHeight

            DeviceCard {
                anchors.fill: parent
                deviceKey: peerDelegate.modelData.key
                displayName: peerDelegate.modelData.section === "local" ? peerDelegate.modelData.name : ""
                subtitle: peerDelegate.modelData.section === "local"
                          ? qsTr("本机 · TCP 端口 %1").arg(peerDelegate.modelData.port) : ""
                address: peerDelegate.modelData.address
                port: peerDelegate.modelData.port
                statusText: peerDelegate.modelData.status
                isSelected: AppController.selectedKey === peerDelegate.modelData.key

                onCardClicked: function(deviceKey) {
                    peerListView.deviceSelected(deviceKey)
                }
            }
        }

        // 空状态：两段都为空时才提示，搜索无结果与尚未添加分别引导
        ColumnLayout {
            anchors.centerIn: parent
            width: Math.min(parent.width - Style.Space.xl * 2, 230)
            spacing: Style.Space.sm
            visible: peerListView.filteredRows.length === 0

            EmptyState {
                visible: peerListView.searchActive
                Layout.fillWidth: true
                title: qsTr("没有匹配的条目")
                desc: qsTr("换个关键词试试")
            }

            EmptyState {
                visible: !peerListView.searchActive
                Layout.fillWidth: true
                title: qsTr("还没有设备")
                desc: qsTr("点下方「添加设备」，填写对方的 IPv4 地址与端口")
            }
        }
    }

    // 底部固定入口：任何时候都能添加设备
    Rectangle {
        id: addDeviceBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 44
        color: Style.Color.transparent

        Rectangle {
            anchors.top: parent.top
            width: parent.width
            height: 1
            color: Style.Color.border
        }

        ItemDelegate {
            id: addDeviceItem
            objectName: "addDeviceButton"
            anchors.fill: parent
            hoverEnabled: true

            RowLayout {
                anchors.centerIn: parent
                spacing: Style.Space.xs

                GlyphIcon {
                    glyph: "../icons/icon-plus.svg"
                    iconColor: addDeviceItem.hovered ? Style.Color.primary : Style.Color.textSecondary
                    implicitWidth: 15
                    implicitHeight: 15
                }

                Label {
                    text: qsTr("添加设备")
                    font.pixelSize: 13
                    color: addDeviceItem.hovered ? Style.Color.primary : Style.Color.textSecondary
                }
            }

            onClicked: peerListView.addDeviceRequested()
        }
    }
}
