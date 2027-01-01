#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Run as a regular user on Fedora KDE. Only the private compositor gets a script.
set -euo pipefail
export PATH=/usr/bin:/bin
umask 077
ulimit -c 0
for tool in kwin_wayland dbus-run-session qdbus-qt6 python3 timeout; do
    command -v "$tool" >/dev/null || { echo "Missing $tool" >&2; exit 1; }
done

ui=$(cd -- "$(dirname -- "$0")/../kwin/contents/ui" && pwd)
tmp=$(mktemp -d /tmp/ptb-kwin.XXXXXXXX)
cleanup() {
    if (( $? != 0 )) && [[ -f "$tmp/kwin.log" ]]; then tail -n 40 "$tmp/kwin.log" >&2; fi
    rm -rf -- "$tmp"
}
trap cleanup EXIT
cd "$tmp"
mkdir home config data cache state run tmp
cp "$ui"/*.qml "$ui"/*.js .

# A private socket and no service activation directories prevent desktop autostart.
cat >bus.conf <<BUS
<busconfig>
  <type>session</type><listen>unix:path=$tmp/bus</listen><auth>EXTERNAL</auth>
  <policy context="default">
    <allow own="*"/><allow send_destination="*"/><allow receive_sender="*"/>
  </policy>
</busconfig>
BUS

cat >Smoke.qml <<'QML'
import QtQuick
import org.kde.kwin as WM

Handoff {
    id: controller
    workspace: WM.Workspace
    areaOption: KWin.MaximizeArea
    property var subject
    property string originalId
    property string origin
    property string destination
    property int phase: 0

    Component.onCompleted: check.start()
    Timer {
        id: check
        interval: 200
        repeat: true
        onTriggered: {
            const w = controller.workspace.activeWindow
            if (controller.phase === 0) {
                if (!w || w.captionNormal !== "PTB smoke editor" || !w.output) return
                const names = controller.screens().map(o => o.name)
                if (names.length !== 2 || !names[0] || !names[1] || names[0] === names[1])
                    throw Error("Expected two uniquely named virtual outputs")
                controller.subject = w
                controller.originalId = String(w.internalId)
                controller.origin = w.output.name
                controller.destination = names.find(name => name !== controller.origin)
                if (!names.includes(controller.origin) || !controller.originalId)
                    throw Error("Missing editor identity or original output")
                controller.phase = 1
                console.warn("PTB sending", controller.originalId, controller.origin, controller.destination)
                controller.sendNext()
                return
            }
            const editor = controller.subject
            if (!editor || String(editor.internalId) !== controller.originalId)
                throw Error("Editor identity changed")
            if (controller.phase === 1 && editor.output.name === controller.destination) {
                controller.phase = 2
                console.warn("PTB recalling", editor.output.name)
                controller.recall()
            } else if (controller.phase === 2 && editor.output.name === controller.origin && w === editor) {
                check.stop()
                console.warn("PTB_ROUNDTRIP_OK", controller.originalId, editor.output.name)
            }
        }
    }
}
QML

env -i PATH="$PATH" LANG=C.UTF-8 HOME="$tmp/home" TMPDIR="$tmp/tmp" \
    XDG_RUNTIME_DIR="$tmp/run" XDG_CONFIG_HOME="$tmp/config" XDG_DATA_HOME="$tmp/data" \
    XDG_CACHE_HOME="$tmp/cache" XDG_STATE_HOME="$tmp/state" XDG_SESSION_TYPE=wayland \
    DBUS_SYSTEM_BUS_ADDRESS="unix:path=$tmp/no-system-bus" LIBGL_ALWAYS_SOFTWARE=1 \
    QT_QUICK_BACKEND=software QT_FORCE_STDERR_LOGGING=1 KWIN_COMPOSE=Q \
    timeout --kill-after=3s 30s dbus-run-session --config-file="$tmp/bus.conf" -- bash -seu <<'SESSION'
[[ "$DBUS_SESSION_BUS_ADDRESS" == "unix:path=$PWD/bus"* && -S "$PWD/bus" ]]
kwin_wayland --virtual --width 960 --height 640 --output-count 2 --socket ptb \
    --no-lockscreen --no-global-shortcuts --no-kactivities >kwin.log 2>&1 &
wm=$!
trap 'kill "$wm" 2>/dev/null || true; wait "$wm" 2>/dev/null || true' EXIT
export WAYLAND_DISPLAY=ptb
for i in {1..100}; do
    kill -0 "$wm"
    if [[ -S "$XDG_RUNTIME_DIR/ptb" ]] && qdbus-qt6 org.kde.KWin /Scripting >/dev/null 2>&1; then
        break
    fi
    sleep 0.1
done
[[ -S "$XDG_RUNTIME_DIR/ptb" ]]
id=$(qdbus-qt6 org.kde.KWin /Scripting org.kde.kwin.Scripting.loadDeclarativeScript "$PWD/Smoke.qml" ptb-smoke)
[[ "$id" =~ ^[0-9]+$ ]]
qdbus-qt6 org.kde.KWin "/Scripting/Script$id" org.kde.kwin.Script.run

QT_QPA_PLATFORM=wayland python3 -I - <<'PY'
from pathlib import Path
from PyQt6.QtCore import QTimer
from PyQt6.QtWidgets import QApplication, QTextEdit

app = QApplication([])
editor = QTextEdit()
editor.setWindowTitle("PTB smoke editor")
editor.resize(420, 230)
text = "Unsaved text from the private Wayland session"
editor.insertPlainText(text)
editor.show()

def poll():
    if "PTB_ROUNDTRIP_OK" in Path("kwin.log").read_text(errors="replace"):
        app.exit(0)

timer = QTimer()
timer.timeout.connect(poll)
timer.start(100)
QTimer.singleShot(12000, lambda: app.exit(1))
if app.exec() or not editor.isVisible() or editor.toPlainText() != text or not editor.document().isModified():
    raise SystemExit("FAIL: round trip timed out or the editor lost its unsaved text")
PY
grep -F PTB_ROUNDTRIP_OK kwin.log
qdbus-qt6 org.kde.KWin /Scripting org.kde.kwin.Scripting.unloadScript ptb-smoke
echo "PASS: same KWin window returned with its unsaved text"
SESSION
