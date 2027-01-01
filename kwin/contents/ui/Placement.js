// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Store values, never a live output object. KWin can destroy it on hotplug.
function key(screen) {
    return screen && screen.name ? JSON.stringify([screen.name, screen.serialNumber || ""]) : ""
}

function resolve(screens, id) {
    if (!id) return null
    const matches = screens.filter(screen => key(screen) === id)
    return matches.length === 1 ? matches[0] : null
}

function floating(w) {
    return !!w && w.normalWindow && !w.transientFor && !w.fullScreen && !w.tile &&
        !w.maximizeMode && w.moveable && w.moveableAcrossScreens && !w.resize
}

function copy(r) {
    return { x: r.x, y: r.y, width: r.width, height: r.height }
}

function samePosition(a, b) {
    return Math.abs(a.x - b.x) < 1 && Math.abs(a.y - b.y) < 1
}

function remember(w, area) {
    return { id: String(w.internalId), origin: key(w.output),
             frame: copy(w.frameGeometry), area: copy(area) }
}

// Preserve the exact position when possible. Keep the title bar reachable
// after changes to panel height, logical resolution or output placement.
function restoredFrame(saved, area) {
    const frame = saved.frame
    const width = Math.min(frame.width, area.width)
    const height = Math.min(frame.height, area.height)
    return {
        x: area.x + Math.max(0, Math.min(frame.x - saved.area.x, area.width - width)),
        y: area.y + Math.max(0, Math.min(frame.y - saved.area.y, area.height - height)),
        width: width,
        height: height
    }
}

// One logical-pixel grid supplies both the overlay's positions and its hit test.
function grid(area, count) {
    if (!count) return null
    const gap = 12
    const columns = Math.min(count, Math.max(1, Math.floor((area.width - 24) / 160)))
    const width = Math.min(196, Math.floor((area.width - 24 - (columns - 1) * gap) / columns))
    const height = 68
    const rows = Math.ceil(count / columns)
    const totalWidth = columns * (width + gap) - gap
    const totalHeight = rows * (height + gap) - gap
    if (width < 108 || totalHeight + 60 > area.height) return null
    return {
        x: Math.round(area.x + (area.width - totalWidth) / 2),
        y: Math.round(area.y + Math.min(58, (area.height - totalHeight) / 4)),
        width: totalWidth, height: totalHeight, cellWidth: width,
        cellHeight: height, gap: gap, columns: columns, count: count
    }
}

function hit(layout, point) {
    if (!layout) return -1
    const x = point.x - layout.x
    const y = point.y - layout.y
    if (x < 0 || y < 0 || x >= layout.width || y >= layout.height) return -1
    const dx = layout.cellWidth + layout.gap
    const dy = layout.cellHeight + layout.gap
    if (x % dx >= layout.cellWidth || y % dy >= layout.cellHeight) return -1
    const index = Math.floor(y / dy) * layout.columns + Math.floor(x / dx)
    return index < layout.count ? index : -1
}
