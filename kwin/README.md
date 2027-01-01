# Moving a window across displays

**Experimental KWin script for Plasma 6 on Wayland.** The script runs in KWin and uses the compositor's window and output objects. It doesn't need a daemon, administrator privileges, screen capture or network access. Select a display only if you're comfortable showing the window there.

The target environment is Fedora KDE with KWin 6.8.4. Packaging and the offscreen Qt tests have passed. A live compositor test is pending. The script is designed for two or more extended displays in one session, including any virtual outputs already provided by other software. A second Plasma virtual desktop alone won't add a target.

## Install

From the repository root, as your desktop user, run these two commands. If you already have the packaged file, run only the second command with the path to your copy.

```sh
python3 tools/package-kwin.py
kpackagetool6 --type KWin/Script --install build/past-the-bezel-0.1.0.kwinscript
```

Open **System Settings**, search for **KWin Scripts**, enable **Past the Bezel** and apply. Alternatively, import the packaged file in the KWin Scripts settings and enable it there. Use just one installation method.

## Try it

1. Open a disposable note in KWrite. Type a sentence and leave it unsaved. Use a normal floating window with its title bar visible.
2. Drag the title bar. The strip near the top of the original display lists the other eligible outputs by connector name. Keep the pointer over one cloud for 350 ms until it turns mint and says **Release to send**. Release the mouse.
3. Edit the same note on its new display. Press **Meta+Alt+Shift+B** to return it to its original location. Check the text and the window placement.

| Action | Behavior |
| --- | --- |
| Meta+Alt+B | Send the active floating window to the next output in KWin's display order. |
| Meta+Alt+Shift+B | Recall the most recently sent window. Repeated recalls work backwards through other windows. |
| Escape during a drag | KWin cancels the move. The script checks for restored geometry before sending. |
| Leave the cloud or release early | Continue an ordinary KWin move. |
| Remove the receiving output | Request a return to the original output if still available. Avoid activating the window automatically. |

If a shortcut conflicts with your setup, look for **Past the Bezel** under **Shortcuts** in System Settings. The visible clouds are passive. They track the pointer during a drag and don't take focus.

## Disconnected displays

Drag again just after removing a display. Its cloud stays grey, marked **Offline**, and can't be selected. After 15 seconds the cloud disappears. If the device returns earlier its old deadline is discarded. Reconnecting doesn't automatically send any windows back. If the list changes during a drag the strip closes, so a different target won't slide underneath the pointer.

To change the default, set `GraceSeconds` to an integer from 3 to 60 in the `[Script-past-the-bezel]` group in `kwinrc`. For example, the following sets it to ten seconds. Disable and re-enable the script to reload it.

```sh
kwriteconfig6 --file kwinrc --group Script-past-the-bezel --key GraceSeconds 10
```

Only a change in KWin's output list counts as a disconnect. If a separate streaming program keeps a virtual output alive after its headset goes offline, KWin cannot see that network loss.

## What to expect

- The script deals with placement only. The Linux application continues to own its data. It doesn't save the document, create a second copy, transfer a process or wait for a video frame.
- The initial send skips maximized, tiled, fullscreen, transient and immovable windows. Unmaximize and untile before dragging. KWin handles attached dialogs and window rules. A display showing an incompatible virtual desktop is excluded.
- The script waits up to 1.8 seconds for KWin to confirm which output owns a window. A late move beyond that limit can complete without a recall entry.
- A window can visit several displays. Recall keeps the original location, adjusts for a changed work area and asks KWin to focus the window. A later manual drag to another display supersedes the earlier handoff.
- History stays in memory and ends when the window closes or the script unloads. Output lookup uses connector name and serial number when supplied. If the origin disappears, KWin chooses the surviving placement. Screen layout changes and manual recovery can override each other, especially with identical or unnamed outputs.
- The browser demo models a separate receiver. This script has no receiver, headset client or streaming service.

## Tests

From the repository root, run the Qt Quick suite offscreen. On Fedora the runner is supplied by `qt6-qtdeclarative-devel`.

```sh
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software qmltestrunner-qt6 -input tests/kwin
```

This loads the real controller and strip with simulated windows and outputs. The tests cover the dwell timer, cancellation, stale drops, display removal, manual overrides, recall order and work area changes. They cannot verify actual compositor events.

The optional integration check starts a separate KWin, a private D-Bus session and a small PyQt6 editor. It needs `kwin_wayland`, `dbus-run-session`, `qdbus-qt6`, `python3-qt6`, Qt Wayland and `timeout`. It can run without a second physical display. It checks window identity, output changes, focus on return and unsaved editor contents. It does not exercise a physical unplug or pointer gestures.

```sh
bash tests/kwin-session.sh
```

On a real extended desktop, also try Escape after arming a target, a short pass through a cloud, moving the editor manually after sending, and switching off the receiving display while a different window has focus. Confirm which window keeps focus and where the note ends up. Use throwaway content while testing.

## Remove

Return any windows you want to recall. Disable **Past the Bezel** in **KWin Scripts**, apply, then run the following as the same user.

```sh
kpackagetool6 --type KWin/Script --remove past-the-bezel
```
