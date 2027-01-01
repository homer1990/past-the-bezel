# A window, two rooms and a lost connection

This is a proposal. Only the single-window handoff in the [browser simulation](../demo/index.html) is implemented. The terms below describe responsibilities. They can share a process in a small prototype.

## What moves?

Imagine an editor running on a laptop. A headset presents its window, a wall display mirrors it, and the laptop keyboard still types into it. These are three decisions.

| Question | Authority in the proposed design |
| --- | --- |
| Is the editor alive? Which dialogs belong to it? | Its host owns the application process, window lifetime and content. |
| Where does each view appear? | A room service records placements. Each terminal renders its own view. |
| Who may see or control the editor? | The host checks the owner's grants and enforces a single active input controller for the window. |

A **terminal** is a client that can display content, provide input or both. The client driving a monitor can run on a different computer from the editor. A headset has a moving viewpoint. A monitor has a bounded plane. A terminal advertises the capabilities it actually has.

Keep the room service small. It needs a list of terminals, their capabilities, permitted placements and a revision for each change. The running application and its pixels can stay on the host until an authorized viewer needs them. For the first experiment the host can also run the room service.

## Moving without losing work

1. **Offer.** A user starts dragging. Eligible destinations appear by name. Releasing outside them or pressing Escape leaves the window where it was.
2. **Prepare.** The host checks the selected destination and viewer permissions. It gives the transfer a fresh ID. The old view stays usable while the receiver prepares a frame. A receiver must be allowed to see the content before receiving any pixels.
3. **Commit.** The receiver acknowledges the first displayed frame for that transfer. The host checks the ID and permissions again, changes the active view and grants control if requested. Stale input from the old controller must stop working.
4. **Recover.** Cancel, timeout or receiver loss before commit leaves a surviving source in place. If the active receiver disappears, the host reclaims input and brings the editor back to a safe local display. If the host is locked, keep it hidden until unlock. Reconnecting never takes control automatically.

The demo couples presentation and input for one user. **Hold first frame** keeps the transfer pending indefinitely so you can interrupt it. It has no real authorization, timeout or media stream. Its IDs last for one page session. Real peers would also need a session identity and an expiry so that a delayed message from an earlier connection cannot change state.

Hard cases worth reproducing include a dialog opening as the window moves, a disappearing source monitor, a stuck modifier key, and a lock event between approval and first frame. If the application host goes away, a room server cannot recover its unsaved process state.

## Where is the monitor?

A named handoff works before calibration. For a physical throw, record each screen's center, horizontal and vertical axes, physical dimensions and pixel extent in a room coordinate system. Each headset estimates its own transform into that room. Head tracking and rendering stay local.

One experiment is to display a known calibration pattern per screen, register it against a fixed room reference and compare the estimated corners with the real ones. Screen identification alone doesn't establish the room layout. A marker is also a poor credential. Pair devices separately.

For a first targeting experiment, project a pointing ray onto the front of each eligible screen, discard misses and highlight the nearest valid hit. Convert the hit to normalized screen coordinates, then let the desktop handle scale, rotation and its usable area. Require release to confirm. If alignment is stale or the target ambiguous, fall back to a named destination.

Three placements should behave differently when a monitor moves.

- A window pinned to the bezel follows the monitor after recalibration.
- A window left above the bench stays above the bench.
- A private panel attached to a user's view travels with them.

## Portability and privacy

Keep vendor-specific tracking, pairing and capture calls behind adapters. A client with no spatial tracking can still be a named destination. OpenXR is a candidate for headset clients. The first desktop experiment can use existing compositor facilities. Replacing the whole desktop would be a separate decision.

Expose the smallest surface the user agreed to share. A monitor stream can include other windows and notifications. If only full-output capture or unrestricted desktop input is available, make that limitation explicit and decline a request for isolated window access. A viewer can be read-only. Camera and microphone access need separate opt-in, a visible active indicator and a local stop control.

## Questions to settle with experiments

- Can we keep a covered editor rendering and include its menus without capturing another app?
- How much drift causes someone to hit the wrong monitor? Does previewing the target fix it?
- When two users grab a shared window, do they expect to move their own view or everyone's?
- If a public screen is the target of a private window, what confirmation would prevent an accidental reveal?

## Prior work and starting points

- [Augmented Surfaces, Rekimoto and Saitoh, CHI 1999](https://www2.sonycsl.co.jp/person/rekimoto/as/) explores dragging objects across physical display boundaries.
- [Stardust XR](https://stardustxr.org/docs/dive-deeper/brief-overview) explores Linux spatial display management and Wayland clients.
- [KWin scripting API](https://develop.kde.org/docs/plasma/kwin/api/) and the [ScreenCast portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html) are starting points for the Linux experiment.
- [OpenXR](https://www.khronos.org/openxr/) is a candidate application interface for multiple XR runtimes. [Quest QR tracking](https://developers.meta.com/vr/documentation/unity/unity-mr-utility-kit-qrcode-detection/) is one possible calibration experiment.

For the longer-term question of connecting independent rooms, see [Unrealnet](unrealnet.md).
