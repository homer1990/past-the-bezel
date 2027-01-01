// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.trio;

/** Main-thread state for the three activities in this process. Stores no Activity after onStop. */
final class PanelBoard {
    enum Slot { A, B, C }

    interface Panel {
        int task();
        void refresh();
    }

    private final Panel[] started = new Panel[Slot.values().length];
    private final long[] pendingUntil = new long[started.length];

    void started(Slot slot, Panel panel) {
        started[slot.ordinal()] = panel;
        pendingUntil[slot.ordinal()] = 0;
        notifyPanels();
    }

    void stopped(Slot slot, Panel panel) {
        if (started[slot.ordinal()] != panel) return;
        started[slot.ordinal()] = null;
        notifyPanels();
    }

    int task(Slot slot) {
        Panel panel = started[slot.ordinal()];
        return panel == null ? -1 : panel.task();
    }

    boolean sharesTask(Slot slot) {
        int id = task(slot);
        if (id < 0) return false;
        for (Slot other : Slot.values())
            if (other != slot && task(other) == id) return true;
        return false;
    }

    // Two currently visible panels might request the same missing card.
    boolean beginLaunch(Slot slot, long now) {
        int index = slot.ordinal();
        if (started[index] != null || pendingUntil[index] > now) return false;
        pendingUntil[index] = now + 2500;
        return true;
    }

    void failed(Slot slot) {
        pendingUntil[slot.ordinal()] = 0;
    }

    private void notifyPanels() {
        for (Panel panel : started) if (panel != null) panel.refresh();
    }
}
