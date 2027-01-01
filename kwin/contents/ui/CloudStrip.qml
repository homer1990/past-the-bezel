// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window

// KWin owns the move. The strip never takes the mouse grab or keyboard focus.
Window {
    id: strip

    required property var session
    required property int hovered
    required property int armed
    property string message: ""
    property var noticeBounds: null
    readonly property var bounds: session ? session.layout : noticeBounds

    flags: Qt.BypassWindowManagerHint | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
           | Qt.WindowDoesNotAcceptFocus | Qt.WindowTransparentForInput
    color: "transparent"
    visible: !!bounds
    x: bounds ? bounds.x - 6 : 0
    y: bounds ? bounds.y - 6 : 0
    width: bounds ? bounds.width + 12 : 1
    height: bounds ? bounds.height + 12 : 1

    function showMessage(text, area) {
        message = text
        const w = Math.min(area.width - 12, Math.ceil(label.implicitWidth) + 52)
        noticeBounds = { x: Math.round(area.x + (area.width - w) / 2),
                         y: Math.round(area.y + 42), width: w, height: 46 }
        hideNotice.restart()
    }

    function dismiss() {
        hideNotice.stop()
        noticeBounds = null
    }

    Timer {
        id: hideNotice
        interval: 1700
        onTriggered: strip.dismiss()
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 6
        visible: !strip.session && !!strip.noticeBounds
        radius: 14
        color: "#f00c1520"
        border.color: "#74e6c1"
        Text {
            id: label
            anchors.centerIn: parent
            width: Math.max(0, parent.width - 24)
            text: strip.message
            textFormat: Text.PlainText
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            font.pixelSize: 15
            color: "#eef8ff"
        }
    }

    Repeater {
        model: strip.session ? strip.session.targets : []
        delegate: Rectangle {
            id: card

            required property int index
            required property var modelData
            readonly property var grid: strip.session ? strip.session.layout : null
            readonly property bool offline: modelData.offline === true
            readonly property bool ready: strip.armed === index
            readonly property bool over: strip.hovered === index
            readonly property color ink: offline ? "#b6bdc5" : ready ? "#0c2c2a" : "#eef8ff"

            x: grid ? 6 + (index % grid.columns) * (grid.cellWidth + grid.gap) : 0
            y: grid ? 6 + Math.floor(index / grid.columns) * (grid.cellHeight + grid.gap) : 0
            width: grid ? grid.cellWidth : 0
            height: grid ? grid.cellHeight : 0
            radius: 15
            color: offline ? "#ed272a2f" : ready ? "#74e6c1" : over ? "#172f3d" : "#f50c1520"
            border.width: 2
            border.color: offline ? "#737982" : over ? "#74e6c1" : "#abb7ff"

            Rectangle {
                anchors.fill: parent
                anchors.margins: -4
                radius: 19
                color: "transparent"
                border.width: 4
                border.color: card.offline ? "#22737982" : card.over ? "#6674e6c1" : "#22abb7ff"
            }

            Canvas {
                id: cloud
                width: 40
                height: 32
                x: 11
                anchors.verticalCenter: parent.verticalCenter
                visible: card.width >= 150
                property color stroke: card.ink
                onStrokeChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    ctx.lineWidth = 2
                    ctx.strokeStyle = stroke
                    ctx.lineCap = "round"
                    ctx.beginPath()
                    ctx.moveTo(10, 26)
                    ctx.bezierCurveTo(0, 26, 0, 12, 10, 12)
                    ctx.bezierCurveTo(12, 0, 29, 0, 30, 13)
                    ctx.bezierCurveTo(40, 12, 40, 26, 30, 26)
                    ctx.closePath()
                    ctx.moveTo(20, 20)
                    ctx.lineTo(20, 11)
                    ctx.moveTo(16, 15)
                    ctx.lineTo(20, 11)
                    ctx.lineTo(24, 15)
                    ctx.stroke()
                }
            }

            Column {
                anchors.verticalCenter: parent.verticalCenter
                x: cloud.visible ? 60 : 10
                width: parent.width - x - 10
                spacing: 2
                Text {
                    width: parent.width
                    text: card.modelData.name
                    textFormat: Text.PlainText
                    color: card.ink
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    elide: Text.ElideMiddle
                }
                Text {
                    text: card.offline ? "Offline" : card.ready ? "Release to send" : card.over ? "Hold here…" : "Move here"
                    font.pixelSize: 12
                    color: card.offline || card.ready ? card.ink : "#c2cfde"
                }
            }
        }
    }
}
