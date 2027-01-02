# Relay 0.16

Mirror a single window from a Linux desktop into Past the Bezel on Quest 3. The application stays on the PC. Your keyboard and mouse still work there. Grab, tilt and resize its image on the headset using Orbit’s controls.

This is a view-only debug build for a trusted PC and headset. It uses an already authorized ADB connection, including paired wireless debugging where available. Relay opens no LAN listening port and does not change ADB settings, firewall rules or routes. Use a protected connection. [Legacy ADB over TCP is unencrypted](https://android.googlesource.com/platform/packages/modules/adb/+/refs/heads/main/docs/dev/adb_wifi.md). The ticket described below does not add transport encryption. Use only a synthetic pattern or a disposable test window during evaluation.

## Try it

Download the `ptb-relay` artifact from a successful [Relay workflow](https://github.com/homer1990/past-the-bezel/actions/workflows/quest-relay.yml) while signed into GitHub. Extract the ZIP. It contains a Linux x86-64 sender, a Bash launcher and the arm64 Quest APK. Relay installs alongside Orbit and Room. With one authorized headset available, run the following from the extracted folder.

```sh
sha256sum -c SHA256SUMS &&
chmod +x ptb-send share-window &&
adb install ptb-quest-relay.apk
```

1. Open **Past the Bezel · Relay** from Unknown Sources or run `adb shell am start -n io.github.homer1990.pastthebezel.relay/io.github.homer1990.pastthebezel.room.RoomActivity`. Keep it in focus. Look for **Ready for one window** above the launcher.
2. Run `./share-window --test-card` on the PC. No desktop access is needed. Look for color bars with a moving patch and a first-frame acknowledgement in the terminal.
3. Press **Ctrl+C**. The desktop image should be replaced by a grey card. After 15 seconds it closes. Choose **Receive window** to reopen it if needed.
4. Run `./share-window --window`. Pick one disposable text editor window in the desktop portal. Type in the editor on your PC, move it and cover it with another window. Check that the selected content updates and no other application appears. The original window stays visible on your desktop.
5. Stop with **Ctrl+C**, **Hide window**, or the desktop sharing indicator. Pausing, closing the panel or leaving Relay's foreground also ends the session. After resuming, run the sender again and approve a fresh capture.

The optional spatial data prompt enables [placement near walls](../README.md#placement-near-walls). You can decline and still use the receiver. Room depth stays on the headset.

The [Orbit hand controls](../README.md#hand-controls) and passthrough remain local. Pokes operate launcher and playback buttons only. Wiping the shared panel down stops the share and leaves the original application running. The stream occupies the former Motion panel. This test does not send input or audio, move the original desktop window, or capture a monitor. Keep private information out of any shared application, including child dialogs.

## If it stops

- **No valid Relay session** — check that Relay is in focus and the receiver is open. If multiple devices are connected, set `ANDROID_SERIAL` to the intended serial. A headset that disables Android's debug `run-as` cannot use this test. Never paste the ticket into a report.
- **No first frame** — try the synthetic pattern first. If that works, check the desktop portal and PipeWire. The sender rejects any stream that the portal does not identify as one window. It will never fall back to the full desktop.
- **Disconnected** — rerun the sender. A fast reconnect can reuse the panel position. After expiry choose **Receive window** again. The device must support forwarding to an app's local socket. This build requires a shell UID 2000 peer on Android.
- **Missing library** — the sender needs Qt 6 Core, DBus, Gui and the JPEG plugin, GStreamer with the base plugins and PipeWire support. On Fedora check `qt6-qtbase-gui`, `gstreamer1-plugins-base`, `pipewire-gstreamer` and `android-tools`. For real capture use a current PipeWire plugin with `on-disconnect=error` and a window-capable portal. You can also build locally.

## Build from this branch

For the client use the [Android workflow](../../.github/workflows/quest-relay.yml) toolchain and `gradle --no-daemon -Prelay -p xr/drivers/quest assembleDebug`. Debug signing keys can differ between builds. Build the Linux side independently with CMake, C++20, Qt 6 development files, pkg-config and GStreamer development files. The sender requires no OpenXR installation.

```sh
cmake -S xr/relay -B build/relay -DCMAKE_BUILD_TYPE=Release
cmake --build build/relay --parallel
ctest --test-dir build/relay --output-on-failure
./build/relay/share-window --test-card
```

## How this experiment works

Relay binds a random abstract Unix socket while its panel is active. The APK writes the socket name and an independent 128-bit random ticket to private app storage. The launcher uses `adb exec-out run-as` with this debuggable package to get the record, forwards a Unix socket inside a private temporary directory, and passes the expected ticket to the sender on standard input. It removes its own forward on normal exit and handled interrupts. Anyone authorized to debug the device is inside this trust boundary.

The receiver sends `PTB1` and the 32 ASCII hex characters of its ticket. The sender checks both before sending any image. A four-byte unsigned big-endian size precedes each 1280 × 720 JPEG, capped at 2 MiB. The sender targets at most 20 frames per second with one image in flight. The receiver acknowledges with `V` only after successful OpenXR frame submission. Only the wearer can confirm that the result was visible. An idle sender sends a zero size every half second and expects `K`. A stalled message or acknowledgement times out after two seconds.

The headset covers a disconnected image at the next rendered frame following loss detection. The grey placeholder has its own 15-second deadline. Linux integration tests use a synthetic source, a local socket forwarder, a Qt decoder and simulated frame submission. They do not establish headset compatibility, latency or live portal behavior.
