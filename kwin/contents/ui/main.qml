// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

import QtQuick
import org.kde.kwin as WM

Handoff {
    id: controller

    workspace: WM.Workspace
    areaOption: KWin.MaximizeArea
    graceMs: Math.max(3, Math.min(60, Number(KWin.readConfig("GraceSeconds", 15)) || 15)) * 1000

    WM.ShortcutHandler {
        name: "PastTheBezelSend"
        text: "Past the Bezel — Send active window to next display"
        sequence: "Meta+Alt+B"
        onActivated: controller.sendNext()
    }

    WM.ShortcutHandler {
        name: "PastTheBezelRecall"
        text: "Past the Bezel — Return last window to its original display"
        sequence: "Meta+Alt+Shift+B"
        onActivated: controller.recall()
    }
}
