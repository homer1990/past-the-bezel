// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

import QtQuick
import "Placement.js" as Place

// Snapshot live outputs as values. No reference to a destroyed QScreen or
// KWin output survives disconnection. A missing station is never selectable.
QtObject {
    id: registry

    property int graceMs: 15000
    property var entries: []
    signal expired()

    function refresh(outputs) {
        const now = Date.now()
        const next = []
        const seen = new Set()
        for (const output of outputs) {
            const id = Place.key(output)
            if (!id || seen.has(id)) continue
            seen.add(id)
            next.push({ id: id, name: output.name, offline: false })
        }
        for (const entry of entries) {
            if (seen.has(entry.id)) continue
            // A second disconnect notification must not restart the grace period.
            const until = entry.offline ? entry.until : now + graceMs
            if (until > now)
                next.push({ id: entry.id, name: entry.name, offline: true, until: until })
        }
        entries = next
        schedule()
    }

    function schedule() {
        expiry.stop()
        let next = Infinity
        for (const entry of entries) {
            if (entry.offline) next = Math.min(next, entry.until)
        }
        if (Number.isFinite(next)) {
            expiry.interval = Math.max(1, next - Date.now())
            expiry.start()
        }
    }

    readonly property Timer expiry: Timer {
        onTriggered: {
            const now = Date.now()
            const kept = registry.entries.filter(entry => !entry.offline || entry.until > now)
            if (kept.length !== registry.entries.length) {
                registry.entries = kept
                registry.expired()
            }
            registry.schedule()
        }
    }
}
