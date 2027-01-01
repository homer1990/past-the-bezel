# Past the Bezel

**What if you could drag a running window off your monitor, hang it above your desk, then throw it onto another screen?**

You're laying out a circuit board. You pull the schematic into the space above your soldering mat. Someone wearing a different headset joins you. You let them see the schematic, then pass them control. When you need both hands, you flick the window onto a monitor across the bench. Your editor is still running on the original computer, unsaved changes and all.

![A window moves from a desk monitor to a headset and then to a wall display. The application stays on its host.](docs/handoff.svg)

**Project stage — design and an interactive simulation.** No headset client, desktop integration or network service exists yet. The initial test setup is KDE Plasma on Linux and a Quest 3. Other headsets, desktops and ordinary displays are part of the design from the start.

## Try it without a headset

Download the [source archive](https://github.com/homer1990/past-the-bezel/archive/refs/heads/main.zip), extract it and open [`demo/index.html`](demo/index.html) in a browser. Everything runs locally. No build, account or server is needed.

1. Edit the note on the desk monitor. Drag its title bar to the headset or select the destination with a click, tap or keyboard.
2. Move the note to the wall display. Check that the edit came with it.
3. Turn on **Hold first frame**, send the note to the headset again and disconnect it. Which display should keep the window? Now repeat with the headset already showing it.

The demo moves one text editor within a page. It models who has control while the next display gets ready. It doesn't capture your desktop, stream pixels or track a room. Edits last until you reload.

## What we want to explore

- **Named destinations.** While you drag a window, small glowing clouds offer paired devices. Give a window to a headset by name, even if nobody has mapped the room.
- **Physical placement.** Once the screens are calibrated, point or throw at a real monitor. The receiving desktop should place the window where you aimed.
- **Shared space with private windows.** Two people can see the same schematic in the same place. Each decides what to share. Viewing and control are separate permissions.
- **More than one computer.** A display connected to another machine could present a remote window. The application keeps running on its host. A camera feed could become another surface, with its own start and stop controls.

[Read the design notes](docs/design.md) for the proposed division of work between hosts, displays and the room server, including what happens when they disagree.

## The first real experiment

Take **one already-open editor** on Linux, present it to a second client on a regular screen, then bring it back. Kill the client halfway through. Can we recover the same editor with its unsaved text, keyboard focus and dialogs intact, without exposing another window?

That's useful evidence even if it fails. A new compositor, a particular codec and a network protocol are all open questions.

## Further out — Unrealnet

What if two people a thousand kilometres apart could point at the same component on a schematic, each hanging it in a different place? [Unrealnet](docs/unrealnet.md) explores how independent rooms might share windows, live instruments and camera views across fibre, Wi-Fi and cellular links while keeping their physical layouts private.

Take it outside and the question changes. [Who gets to put something in a public square?](docs/unrealnet.md#a-public-square-with-more-than-one-layer) What about [spaces visible only to software](docs/unrealnet.md#darkplaces)?

## Join in

This is a spare-time project. [Open an issue](https://github.com/homer1990/past-the-bezel/issues/new) with a sketch, a counterexample or a result from your hardware. If you have a headset other than a Quest, we'd especially like to hear how you'd identify a physical screen and measure alignment drift.

[Contributing](CONTRIBUTING.md) has a few small experiments, a test command and a suggested format for sharing results.

## License

[Mozilla Public License 2.0](LICENSE) (MPL-2.0).
