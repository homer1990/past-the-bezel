// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

import QtQuick
import "Placement.js" as Place

Item {
    id: root

    required property var workspace
    required property int areaOption

    // A window can travel through several displays. Keep its first origin.
    property var history: []
    property var transfers: []
    property int confirmationMs: 1800
    property var drag: null
    property int hovered: -1
    property int armed: -1
    property int dwellMs: 350
    property alias graceMs: registry.graceMs

    Stations {
        id: registry
        // Never shift a different target under a stationary pointer.
        onExpired: root.cancelDrag()
    }

    Component.onCompleted: registry.refresh(screens())

    function screens() {
        const available = Array.from(workspace.screens || [])
        const order = Array.from(workspace.screenOrder || []).filter(o => available.includes(o))
        return order.concat(available.filter(o => !order.includes(o)))
    }

    function desktop(output) {
        return workspace.currentDesktopForScreen
             ? workspace.currentDesktopForScreen(output) : workspace.currentDesktop
    }

    function area(output) {
        return workspace.clientArea(areaOption, output, desktop(output))
    }

    function allowedHere(w, output) {
        return (!w.desktops.length || w.desktops.includes(desktop(output))) &&
               (!w.activities.length || w.activities.includes(workspace.currentActivity))
    }

    function live(id) {
        const windows = workspace.windows
        for (let i = 0; i < windows.length; ++i) {
            if (String(windows[i].internalId) === id) return windows[i]
        }
        return null
    }

    function forget(id) {
        history = history.filter(entry => entry.id !== id)
    }

    function notify(message) {
        const output = workspace.activeScreen
        if (output) overlay.showMessage(message, area(output))
    }

    function begin(w) {
        cancelDrag()
        if (w) cancelTransfer(String(w.internalId))
        if (!Place.floating(w) || !w.move || !w.output) return
        const outputs = screens()
        if (Place.resolve(outputs, Place.key(w.output)) !== w.output) return
        registry.refresh(outputs)
        const destinations = registry.entries.filter(entry => {
            if (entry.offline) return true
            const output = Place.resolve(outputs, entry.id)
            return output && output !== w.output && allowedHere(w, output)
        })
        const bounds = area(w.output)
        const layout = Place.grid(bounds, destinations.length)
        if (!layout) return
        overlay.dismiss()
        drag = {
            saved: Place.remember(w, bounds),
            targets: destinations,
            layout: layout,
            lastStep: null
        }
        trackPointer()
    }

    function trackPointer() {
        if (!drag) return
        const hit = Place.hit(drag.layout, workspace.cursorPos)
        const candidate = hit >= 0 && !drag.targets[hit].offline ? hit : -1
        if (candidate === hovered) return
        dwell.stop()
        hovered = candidate
        armed = -1
        if (hovered >= 0) dwell.restart()
    }

    function cancelDrag() {
        dwell.stop()
        hovered = -1
        armed = -1
        drag = null
    }

    function finish(w) {
        discardManualMove(w)
        if (!drag) return
        const session = drag
        const index = armed
        cancelDrag()
        // KWin also emits "finished" on Escape. A cancelled move restores the
        // initial frame. Only accept the last actual move over an armed tile.
        if (index < 0 || index !== Place.hit(session.layout, workspace.cursorPos) ||
            !session.lastStep || !w || String(w.internalId) !== session.saved.id ||
            Place.samePosition(session.saved.frame, w.frameGeometry) ||
            !Place.samePosition(session.lastStep, w.frameGeometry)) return
        const target = session.targets[index].id
        // Leave KWin's interactive-move signal handler before sending.
        Qt.callLater(function() {
            const client = live(session.saved.id)
            if (!client || client !== workspace.activeWindow || client.move ||
                !Place.samePosition(client.frameGeometry, session.lastStep)) return
            send(client, session.saved, target)
        })
    }

    function sendNext() {
        const w = workspace.activeWindow
        if (drag || (w && (w.move || w.resize))) return
        if (!Place.floating(w) || !w.output) {
            notify("Select a floating application window")
            return
        }
        const outputs = screens()
        const index = outputs.indexOf(w.output)
        if (index < 0 || outputs.length < 2) {
            notify("Connect a second display to send a window")
            return
        }
        send(w, Place.remember(w, area(w.output)), Place.key(outputs[(index + 1) % outputs.length]))
    }

    function send(w, saved, targetId) {
        const outputs = screens()
        const target = Place.resolve(outputs, targetId)
        if (!target || !Place.floating(w) || w.move || !w.output ||
            Place.resolve(outputs, saved.origin) !== w.output || w.output === target) return
        if (!allowedHere(w, target)) {
            notify("The target is showing another desktop")
            return
        }
        const previous = history.find(entry => entry.id === saved.id)
        if (previous && previous.origin === targetId) {
            restore(previous, false)
            return
        }
        const entry = Object.assign({}, previous || saved, { destination: targetId })
        moveTo(w, target, entry, false, false)
    }

    function recall() {
        if (drag) return
        if (!history.length) {
            notify("No window to return")
            return
        }
        restore(history[history.length - 1], false)
    }

    function restore(entry, automatic) {
        const w = live(entry.id)
        const origin = Place.resolve(screens(), entry.origin)
        if (!w || !origin) {
            // KWin chooses a surviving display. Never guess a missing origin.
            forget(entry.id)
            if (!automatic) notify("Original display unavailable")
            return
        }
        if (w.move || w.resize || !w.moveableAcrossScreens || !allowedHere(w, origin)) {
            if (!automatic) notify("Window is busy, pinned or on another desktop")
            return
        }
        moveTo(w, origin, entry, true, automatic)
    }

    function cancelTransfer(id) {
        transfers = transfers.filter(t => t.entry.id !== id)
    }

    function moveTo(w, output, entry, returning, automatic) {
        if (transfers.some(t => t.entry.id === entry.id)) return
        const active = workspace.activeWindow
        const transfer = {
            entry: entry, returning: returning, automatic: automatic,
            focus: active ? String(active.internalId) : "",
            target: Place.key(output), deadline: Date.now() + confirmationMs
        }
        transfers = transfers.concat([transfer])
        if (w.output !== output) workspace.sendClientToScreen(w, output)
        checkTransfers()
    }

    // On Wayland a resize on a smaller output can require a later client
    // commit. Poll only while a move is pending, including background returns.
    function checkTransfers() {
        const outputs = screens()
        for (const t of transfers.slice()) {
            const w = live(t.entry.id)
            const target = Place.resolve(outputs, t.target)
            if (w && target && w.output !== target && Date.now() < t.deadline) continue
            cancelTransfer(t.entry.id)
            if (!w || !target || w.output !== target) {
                if (!t.automatic) notify("KWin did not confirm the move")
                continue
            }
            forget(t.entry.id)
            if (t.returning) finishReturn(w, target, t)
            else {
                history = history.concat([t.entry])
                notify("Sent to " + target.name)
            }
        }
    }

    function finishReturn(w, origin, transfer) {
        if (Place.floating(w)) {
            const r = Place.restoredFrame(transfer.entry, area(origin))
            w.frameGeometry = Qt.rect(r.x, r.y, r.width, r.height)
        }
        if (!transfer.automatic) {
            const active = workspace.activeWindow
            if (active && String(active.internalId) === transfer.focus && allowedHere(w, origin))
                workspace.activeWindow = w
            notify("Returned to " + origin.name)
        }
    }

    // A normal move to a third monitor supersedes the earlier handoff.
    // During hotplug KWin can evacuate a window before screensChanged.
    function discardManualMove(w) {
        if (!w || w.move || !w.output) return
        const id = String(w.internalId)
        const entry = history.find(e => e.id === id)
        if (entry && Place.key(w.output) !== entry.destination &&
            Place.resolve(screens(), entry.destination)) forget(id)
    }

    function recover() {
        checkTransfers()
        const outputs = screens()
        if (!outputs.length) return
        for (const entry of history.slice()) {
            if (!Place.resolve(outputs, entry.destination)) restore(entry, true)
        }
    }

    Timer {
        interval: 50
        repeat: true
        running: root.transfers.length > 0
        onTriggered: root.checkTransfers()
    }

    Timer {
        id: dwell
        interval: root.dwellMs
        onTriggered: {
            if (root.drag && root.hovered === Place.hit(root.drag.layout, root.workspace.cursorPos))
                root.armed = root.hovered
        }
    }

    Connections {
        target: root.workspace
        function onWindowActivated() { root.cancelDrag() }
        function onWindowRemoved(window) {
            const id = String(window.internalId)
            if (root.drag && root.drag.saved.id === id) root.cancelDrag()
            root.cancelTransfer(id)
            root.forget(id)
        }
        function onScreensChanged() {
            root.cancelDrag()
            root.transfers = root.transfers.filter(t => Place.resolve(root.screens(), t.target))
            registry.refresh(root.screens())
            overlay.dismiss()
            Qt.callLater(root.recover)
        }
        function onScreenOrderChanged() { root.cancelDrag() }
    }

    Connections {
        target: root.drag ? root.workspace : null
        function onCursorPosChanged() { root.trackPointer() }
    }

    Connections {
        target: root.workspace.activeWindow || null
        function onOutputChanged() {
            const id = String(target.internalId)
            Qt.callLater(function() { root.discardManualMove(root.live(id)) })
        }
        function onInteractiveMoveResizeStarted() { root.begin(target) }
        function onInteractiveMoveResizeStepped(geometry) {
            if (root.drag) {
                root.drag.lastStep = Place.copy(geometry)
                root.trackPointer()
            }
        }
        function onInteractiveMoveResizeFinished() { root.finish(target) }
    }

    CloudStrip {
        id: overlay
        session: root.drag
        hovered: root.hovered
        armed: root.armed
    }
}
