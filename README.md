# Past the Bezel

**What if you could drag a running window off your monitor, hang it above your desk, then throw it onto another screen?**

You're laying out a circuit board. You pull the schematic into the space above your soldering mat. Someone wearing a different headset joins you. You let them see the schematic, then pass them control. When you need both hands, you flick the window onto a monitor across the bench. Your editor is still running on the original computer, unsaved changes and all.

![A window moves from a desk monitor to a headset and then to a wall display. The application stays on its host.](docs/handoff.svg)

## First prototype · KDE Plasma 6

The [KWin script](kwin/README.md) moves an already-open floating window between displays on one Linux desktop. Drag the title bar toward a cloud, hold until it says **Release to send**, then let go. Use **Meta+Alt+Shift+B** to bring it back, even after another application gets focus.

![The KWin strip shows an available display, a highlighted Virtual-1 ready to receive the window and an offline display in grey.](docs/kwin-targets.png)

*The QML strip rendered offscreen with example display names.* The package and controller have been tested in isolation. Verification on a live Wayland desktop is pending. The script needs two existing outputs. It doesn't create a virtual monitor, capture pixels or connect to a headset.

**[Build and try the KWin script](kwin/README.md)** · [Source archive](https://github.com/homer1990/past-the-bezel/archive/refs/heads/main.zip)

## Headset experiments

[Past the Bezel · Trio](xr/README.md#separate-home-panels) opens regular Quest Home panels with their own Android tasks. Open B from A and C from B. Can you drag B away, close A and still use both remaining panels? The [debug APK](https://github.com/homer1990/past-the-bezel/actions/runs/53182724659) installs alongside earlier builds. The headset test is pending.

[Home Check](xr/README.md#quest-home-window-test) requests angles for child windows. The Quest 3 reported a limit of two tethered children. Trio explores independent movement and closing. Home chooses the angles of its panels.

[Past the Bezel · Pivot](xr/README.md#android-card) opens a resizable Quest Home window beside other apps. Tilt and rotate the video inside the window, or choose **Open in 3D** to grab and turn the entire panel with [hands](xr/README.md#hand-controls) or [Touch controllers](xr/README.md#touch-controls). Both views play the same local four-second clip. The moving dot and frame counter make playback failures visible.

The earlier Motion and Controls builds ran on a physical Quest 3. The [Pivot build](https://github.com/homer1990/past-the-bezel/actions/runs/53177613097) adds two-hand controls in 3D. Hold a point with one hand and use the other to rotate a corner, tilt an edge or resize from inside the video. In Home, a Quest 3 tester saw the image turn inside a level rectangle. The two-hand gestures still need a headset test.

The [Linux viewer](xr/README.md#linux-viewer) can request a window or virtual output from the desktop and submit frames to a Linux OpenXR runtime such as WiVRn. Live capture is unverified. The Android app and Linux viewer run independently. Direct streaming between them is still ahead.

## Browser simulation

Download the [source archive](https://github.com/homer1990/past-the-bezel/archive/refs/heads/main.zip), extract it and open [`demo/index.html`](demo/index.html) in a browser. Everything runs locally. No build, account or server is needed.

1. Edit the note on the desk monitor. Drag its title bar to the headset or select the destination with a click, tap or keyboard.
2. Move the note to the wall display. Check that the edit came with it.
3. Choose **Hide after** and disconnect the desk. A grey placeholder replaces the note on the wall. Reconnect before the countdown ends, then repeat and let it expire.
4. With the desk connected, try **Hold first frame** and send the note to the headset. Disconnect the headset before it accepts the move. Repeat with the headset already showing the note.

The demo moves one text editor within a page. It models who has control while the next display gets ready. It doesn't capture your desktop, stream pixels or track a room. Edits last until you reload.

## When a station drops

The station turns grey immediately and disappears after 15 seconds by default. A disconnected target cannot receive input, even during the countdown. What happens to a window depends on which machine went away.

| Lost connection | Immediate response | When the timer ends |
| --- | --- | --- |
| A display presenting an app | Disable the target. An available host can recover the live window immediately. | Remove the grey target. |
| The computer running an app | Pause input and cover the content with a grey placeholder. | Remove the placeholder. The original process may still be running on the host. |

The KWin script observes display changes. The browser simulates both cases. [Connection behavior](docs/design.md#station-lifecycle) explains reconnection and the limits of each experiment.

## What we want to explore

- **Named destinations.** While you drag a window, small glowing clouds offer paired devices. Give a window to a headset by name, even if nobody has mapped the room.
- **Physical placement.** Once the screens are calibrated, point or throw at a real monitor. The receiving desktop should place the window where you aimed.
- **Shared space with private windows.** Two people can see the same schematic in the same place. Each decides what to share. Viewing and control are separate permissions.
- **More than one computer.** A display connected to another machine could present a remote window. The application keeps running on its host. A camera feed could become another surface, with its own start and stop controls.

[Read the design notes](docs/design.md) for the proposed division of work between hosts, displays and the room server, including what happens when they disagree.

## Next experiment · a separate receiver

Take **one already-open editor** on Linux, present it to a second client on a regular screen, then bring it back. Kill the client halfway through. Can we recover the same editor with its unsaved text, keyboard focus and dialogs intact, without exposing another window?

That's useful evidence even if it fails. A new compositor, a particular codec and a network protocol are all open questions.

## Further out — Unrealnet

What if two people a thousand kilometres apart could point at the same component on a schematic, each hanging it in a different place? [Unrealnet](docs/unrealnet.md) explores how independent rooms might share windows, live instruments and camera views across fibre, Wi-Fi and cellular links while keeping their physical layouts private.

Take it outside and the question changes. [Who gets to put something in a public square?](docs/unrealnet.md#a-public-square-with-more-than-one-layer) What about [spaces visible only to software](docs/unrealnet.md#darkplaces)?

## Development

The first hardware target is a Linux workstation and a Quest 3. The aim is to support other headsets and ordinary displays with the same handoff behavior. [Development notes](CONTRIBUTING.md) cover the tests and open experiments.

## License

[Mozilla Public License 2.0](LICENSE) (MPL-2.0).
