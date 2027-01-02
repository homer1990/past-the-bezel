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

[Relay 0.16](xr/relay/README.md) connects a Linux sender to Orbit’s workspace on Quest 3. Start with a test pattern, then share a disposable window through the desktop picker. The headset controls placement while keyboard and mouse input stay on the PC. [Get the sender and Relay APK](https://github.com/homer1990/past-the-bezel/actions/workflows/quest-relay.yml?query=branch%3Aexperiment%2Fopenxr-panel).

[Orbit Reach 0.18](xr/README.md#orbit-and-room) puts miniature 3D objects between two floating control bars. Point at a target, briefly curl and straighten your index to select it, or add your middle finger and swipe to turn the window around its center. Reach with an open hand and close your thumb, index and middle fingers to grab the window. **Tune** adjusts hand sensitivity inside Orbit. With optional spatial data, a blocked window becomes a grabbable outline. It installs alongside Reach 0.13 through 0.17. [Get the Orbit test build](https://github.com/homer1990/past-the-bezel/actions/workflows/quest-orbit.yml?query=branch%3Aexperiment%2Fopenxr-panel).

![Orbit at an angle with two curved rows of sculpted shortcuts between its controls](docs/quest-orbit.png)

*One eye rendered on a desktop with a simulated app list. On Quest the space between objects is intended to show the room through passthrough.*

[Hinge 0.9](xr/README.md#hinge-window-controls) keeps the three movable Quest Home panels from [Trio](xr/README.md#separate-home-panels). On Quest 3, **Angle pad** opened a separate grid. It stayed level and in place in both modes, with no error on screen. [Get the Home build](https://github.com/homer1990/past-the-bezel/actions/runs/53216949309).

[Hinge 3D 0.9](xr/README.md#android-card) lets you grab the whole panel with [hands](xr/README.md#hand-controls) or [Touch controllers](xr/README.md#touch-controls) after selecting **Open in 3D**. The first hand moves the center. The second can rotate a corner, tilt an edge or resize from inside the video. The regular Home sliders adjust the image inside the frame. Both views play the same local four-second clip. [Get the 3D build](https://github.com/homer1990/past-the-bezel/actions/runs/53217025508).

On Quest 3, Trio’s panels appeared and could be moved. [Home Check](xr/README.md#quest-home-window-test) encountered a two-child limit. The tester reported that Hinge 3D’s window controls worked in the immersive session. [Quest 3 test results](xr/README.md#what-has-been-tested).

The [Linux viewer](xr/README.md#linux-viewer) can request a window or virtual output from the desktop and submit frames to a Linux OpenXR runtime such as WiVRn. Live capture is unverified. The Linux viewer and Relay are separate experiments. Relay’s Linux sender needs no OpenXR installation.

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
