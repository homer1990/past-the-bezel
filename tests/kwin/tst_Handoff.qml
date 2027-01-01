// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

import QtQuick
import QtTest
import "../../kwin/contents/ui" as Bezel
import "../../kwin/contents/ui/Placement.js" as Place

TestCase {
    id: test
    name: "KWinHandoff"
    when: windowShown

    readonly property var desk: ({ name: "DP-1", serialNumber: "left", geometry: Qt.rect(-1600, 0, 1600, 900) })
    readonly property var wall: ({ name: "HDMI-A-1", serialNumber: "right", geometry: Qt.rect(0, 40, 1280, 720) })
    readonly property var other: ({ name: "Virtual-1", geometry: Qt.rect(1280, 40, 1000, 860) })
    readonly property rect initial: Qt.rect(-1312, 101, 600, 510)

    component Client: QtObject {
        required property string internalId
        property var output
        property rect frameGeometry
        property bool normalWindow: true
        property bool moveable: true
        property bool moveableAcrossScreens: true
        property bool transientFor: false
        property var desktops: []
        property var activities: []
        property bool fullScreen: false
        property var tile: null
        property int maximizeMode: 0
        property bool move: false
        property bool resize: false
        signal interactiveMoveResizeStarted()
        signal interactiveMoveResizeStepped(rect geometry)
        signal interactiveMoveResizeFinished()
    }
    Client { id: editor; internalId: "editor" }
    Client { id: browser; internalId: "browser" }

    QtObject {
        id: wm
        property var activeWindow
        property var activeScreen: activeWindow ? activeWindow.output : test.desk
        property var windows
        property var screens
        property var screenOrder: screens
        property point cursorPos
        property int currentDesktop: 1
        property bool pinned: false
        property int calls: 0
        signal windowActivated(var window)
        signal windowRemoved(var window)
        onActiveWindowChanged: windowActivated(activeWindow)
        function clientArea(option, output, desktop) { return output.geometry }
        function sendClientToScreen(w, target) {
            calls++
            if (pinned) return
            w.output = target
            w.frameGeometry = Qt.rect(target.geometry.x + 30, target.geometry.y + 44, 500, 300)
        }
    }

    property var control
    Component {
        id: controllerFactory
        Bezel.Handoff { workspace: wm; areaOption: 1; dwellMs: 15 }
    }

    function init() {
        wm.calls = 0
        wm.windows = [editor, browser]
        wm.screens = [desk, wall, other]
        wm.activeWindow = editor
        wm.cursorPos = Qt.point(-1300, 101)
        wm.pinned = false
        for (const w of wm.windows) {
            w.output = desk
            w.frameGeometry = initial
            w.move = w.resize = w.fullScreen = w.transientFor = false
            w.moveableAcrossScreens = w.normalWindow = true
            w.maximizeMode = 0
            w.tile = null
            w.desktops = []
            w.activities = []
        }
        control = createTemporaryObject(controllerFactory, test)
        verify(control !== null)
    }

    function startDrag(index) {
        editor.move = true
        editor.interactiveMoveResizeStarted()
        verify(control.drag !== null)
        const box = control.drag.layout
        const x = box.x + index * (box.cellWidth + box.gap) + 35
        wm.cursorPos = Qt.point(x, box.y + 30)
        editor.frameGeometry = Qt.rect(x - 100, box.y + 20, 600, 510)
        editor.interactiveMoveResizeStepped(editor.frameGeometry)
        compare(control.hovered, index)
    }

    function finishDrag() {
        editor.move = false
        editor.interactiveMoveResizeFinished()
        compare(control.drag, null)
    }

    function test_dwellAndReturn() {
        startDrag(1)
        tryCompare(control, "armed", 1)
        finishDrag()
        tryCompare(editor, "output", other)
        compare(control.history.length, 1)
        wm.activeWindow = browser
        control.recall()
        compare(editor.output, desk)
        compare(editor.frameGeometry, initial)
        compare(wm.activeWindow, editor)
        compare(control.history.length, 0)
    }

    function test_escapeRestoresInitialGeometry() {
        startDrag(0)
        tryCompare(control, "armed", 0)
        editor.frameGeometry = initial
        finishDrag()
        wait(5)
        compare(wm.calls, 0)
    }

    function test_quickCrossingAndLeaving() {
        startDrag(0)
        finishDrag()
        wait(5)
        compare(wm.calls, 0)
        startDrag(1)
        tryCompare(control, "armed", 1)
        wm.cursorPos = Qt.point(-10, 800)
        compare(control.armed, -1)
        finishDrag()
        wait(5)
        compare(wm.calls, 0)
    }

    function test_abortOnFocusOrTopologyChange() {
        startDrag(0)
        wm.activeWindow = browser
        compare(control.drag, null)
        wm.activeWindow = editor
        startDrag(0)
        wm.screens = [desk]
        compare(control.drag, null)
        finishDrag()
        control.sendNext()
        compare(wm.calls, 0)
    }

    function test_dropFollowedByRemovalBeforeDeferredSend() {
        startDrag(0)
        tryCompare(control, "armed", 0)
        finishDrag()
        wm.windows = [browser]
        wm.windowRemoved(editor)
        wait(5)
        compare(wm.calls, 0)
    }

    function test_sendTwiceKeepFirstOrigin() {
        control.sendNext()
        compare(editor.output, wall)
        control.sendNext()
        compare(editor.output, other)
        compare(control.history.length, 1)
        control.recall()
        compare(editor.output, desk)
        compare(editor.frameGeometry, initial)
    }

    function test_unplugRestoresAfterCompositorEvacuationWithoutFocusTheft() {
        control.sendNext()
        wm.activeWindow = browser
        editor.output = other
        wm.screens = [desk, other]
        tryCompare(editor, "output", desk)
        compare(editor.frameGeometry, initial)
        compare(control.history.length, 0)
        compare(wm.activeWindow, browser)
        wm.screens = [desk, wall, other]
        wait(5)
        compare(editor.output, desk)
    }

    function test_missingOriginAndReusedName() {
        control.sendNext()
        wm.screens = [wall, {name: "DP-1", serialNumber: "different", geometry: desk.geometry}]
        control.recall()
        compare(editor.output, wall)
        compare(control.history.length, 0)
        compare(wm.calls, 1)
    }

    function test_respectLaterManualMoves() {
        control.sendNext()
        editor.move = true
        editor.interactiveMoveResizeStarted()
        editor.output = other
        finishDrag()
        compare(control.history.length, 0)
        wm.screens = [desk, other]
        wait(10)
        compare(editor.output, other)
        compare(wm.calls, 1)
    }

    function test_otherDesktopOrActivity() {
        editor.desktops = [2]
        control.sendNext()
        compare(wm.calls, 0)
        editor.desktops = [1]
        control.sendNext()
        compare(wm.calls, 1)
        wm.activeWindow = browser
        editor.activities = ["another activity"]
        control.recall()
        compare(wm.calls, 1)
        compare(wm.activeWindow, browser)
    }

    function test_closedWindowAndLifo() {
        control.sendNext()
        wm.activeWindow = browser
        control.sendNext()
        control.recall()
        compare(browser.output, desk)
        compare(editor.output, wall)
        wm.windows = [browser]
        wm.windowRemoved(editor)
        control.recall()
        compare(control.history.length, 0)
        compare(wm.calls, 3)
    }

    function test_ruleRefusalAndUnsupportedWindows() {
        for (const field of ["fullScreen", "transientFor", "resize", "move"]) {
            editor[field] = true
            control.sendNext()
            editor[field] = false
        }
        editor.maximizeMode = 3
        control.sendNext()
        editor.maximizeMode = 0
        editor.tile = {}
        control.sendNext()
        editor.tile = null
        editor.normalWindow = false
        control.sendNext()
        editor.normalWindow = true
        compare(wm.calls, 0)
        wm.pinned = true
        control.confirmationMs = 80
        control.sendNext()
        compare(wm.calls, 1)
        compare(control.history.length, 0)
        tryVerify(() => !control.transfers.length, 600)
        compare(control.history.length, 0)
    }

    function test_delayedWaylandAcknowledgement() {
        wm.pinned = true
        control.sendNext()
        control.sendNext()
        compare(wm.calls, 1)
        compare(control.history.length, 0)
        editor.output = wall
        tryVerify(() => control.history.length === 1, 600)
        control.recall()
        wm.activeWindow = browser
        editor.output = desk
        tryVerify(() => !control.transfers.length, 600)
        compare(editor.frameGeometry, initial)
        compare(wm.activeWindow, browser)
    }

    function test_dropWhileWaitingForWayland() {
        wm.pinned = true
        control.sendNext()
        compare(control.transfers.length, 1)
        wm.screens = [desk, other]
        compare(control.transfers.length, 0)
        wm.screens = [desk, wall, other]
        wait(80)
        compare(control.history.length, 0)
        compare(editor.output, desk)
    }

    function test_clampingAndTargetGaps() {
        const saved = Place.remember(editor, desk.geometry)
        compare(Place.restoredFrame(saved, Qt.rect(50, -900, 520, 400)),
                {x: 50, y: -900, width: 520, height: 400})
        const g = Place.grid(Qt.rect(-500, 120, 400, 480), 3)
        compare(Place.hit(g, Qt.point(g.x + g.cellWidth, g.y + 10)), -1)
        compare(Place.hit(g, Qt.point(g.x + 10, g.y + g.cellHeight + g.gap)), 2)
        compare(Place.hit(g, Qt.point(g.x + g.width - 1, g.y + g.height - 1)), -1)
        compare(Place.resolve([desk, desk], Place.key(desk)), null)
    }

    function test_disconnectedCloudIsDisabledAndExpires() {
        control.graceMs = 170
        wm.screens = [desk, other]
        editor.move = true
        editor.interactiveMoveResizeStarted()
        compare(control.drag.targets.length, 2)
        const offline = control.drag.targets[1]
        compare(offline.name, wall.name)
        verify(offline.offline)
        const g = control.drag.layout
        wm.cursorPos = Qt.point(g.x + g.width - 25, g.y + 20)
        wait(40)
        compare(control.hovered, -1)
        compare(control.armed, -1)
        tryCompare(control, "drag", null, 800)
        finishDrag()
        editor.move = true
        editor.interactiveMoveResizeStarted()
        compare(control.drag.targets.length, 1)
        compare(control.drag.targets[0].name, other.name)
        compare(wm.calls, 0)
    }

    function test_reconnectAbandonsOldDeadlineWithoutTakingWindow() {
        control.graceMs = 80
        control.sendNext()
        wm.screens = [desk, other]
        tryCompare(editor, "output", desk)
        wm.screens = [desk, wall, other]
        startDrag(0)
        compare(control.drag.targets.length, 2)
        verify(!control.drag.targets[0].offline)
        wait(130)
        verify(control.drag !== null)
        compare(editor.output, desk)
        compare(control.history.length, 0)
    }

    function test_eachStationHasAnIndependentGracePeriod() {
        control.graceMs = 150
        wm.screens = [desk, other]
        editor.move = true
        editor.interactiveMoveResizeStarted()
        const firstDeadline = control.drag.targets[1].until
        control.graceMs = 2000
        wm.screens = [desk]
        editor.interactiveMoveResizeStarted()
        const byName = name => control.drag.targets.find(t => t.name === name)
        compare(byName(wall.name).until, firstDeadline)
        verify(byName(other.name).until > firstDeadline)
        tryCompare(control, "drag", null, 800)
        editor.interactiveMoveResizeStarted()
        compare(control.drag.targets.length, 1)
        verify(byName(other.name).offline)
    }
}
