# A first OpenXR panel

Can an app on the headset keep a window in place while you turn your head? This experiment gives us an orientation check before we try to send a real window. Both builds use the same [C++ panel](panel/panel.cpp) and [Vulkan upload](panel/vulkan.cpp).

| Build | Where the panel runs | What it can show |
| --- | --- | --- |
| [Android card](#android-card) | On the headset, using its own OpenXR runtime | A bundled video with a static fallback. No PC connection. |
| [Linux viewer](#linux-viewer) | On a Linux OpenXR runtime, optionally connected to a headset by WiVRn | The static card, a selected window or a virtual output. |

**Status.** The Linux viewer built on Fedora 45. The [arm64 debug build](https://github.com/homer1990/past-the-bezel/actions/runs/53170664204) passed the Android toolchain, APK signature, library, permission and movie packaging checks. The host simulations used Mesa software Vulkan and stand-ins for OpenXR, Android and the decoder. Physical Quest playback, live portal capture and WiVRn delivery still need verification.

## What to look for

A white arrow points up inside a mint circle. A mint square is on the left and a coral diamond on the right. Check that the border is complete, the grid cells are square and the circle looks round. Turn your head a little and look back. The card should stay at the same spot relative to the runtime's local origin. Recentring can move that origin.

The 1280 × 720 quad is 1.3 metres wide, 1.5 metres in front of the local origin, visible to both eyes in opaque VR. It has no room anchor, camera, passthrough, audio or remote input. If the panel is outside your field of view, check how the runtime defines its local origin.

## Android card

**Past the Bezel · Motion** runs locally on Quest 3. It first submits a static card through Vulkan. Once the panel is visible, the app asks the Android decoder to play a [four-second clip](android/src/main/assets/motion.mp4) directly into an OpenXR Surface. The app requests no network permission. It runs without a PC, WiVRn or desktop sharing.

### Try it on the headset

1. Download the `ptb-quest-debug` artifact from a successful [Quest debug APK run](https://github.com/homer1990/past-the-bezel/actions). GitHub requires sign-in for artifact downloads. Artifacts expire after seven days. Extract the ZIP and open a terminal in the extracted directory.
2. On Fedora, run `sha256sum -c ptb-quest-debug.apk.sha256`. With one already authorized headset connected through ADB, run `adb install ptb-quest-debug.apk`. Each clean CI runner generates its own debug signing key. An older installation signed with another key can prevent an update.
3. Launch **Past the Bezel · Motion** from the headset's Unknown Sources list. Check the left and right markers, then slowly turn your head and look back.
4. Watch two full laps. The coral dot should move clockwise and cross the top as the frame counter rolls from 120 to 001. Pause and resume the app. A new visible session should start a fresh decoder. If the runtime ends the session, relaunch the app.

If the arrow stays still **and there is no moving dot or counter**, the static fallback is showing. Capture the reason on an authorized debugging connection.

```sh
adb logcat -d -s PastTheBezel
```

| Log message | What it tells us |
| --- | --- |
| First H.264 frame released to the OpenXR surface | The decoder handed a frame to the surface. Check both eyes for actual playback. |
| Static card fallback | The following text identifies the failed step. Examples include an unavailable extension, codec setup failure or a three-second stall. |
| An error before the card appears | Check the OpenXR loader, Vulkan support and runtime session. |

A frozen frame with a counter is different from the plain static card. Record the visible frame number and the last app log line. Keep device identifiers and unrelated logs private.

### Build and test

For a local APK, use JDK 17, Gradle 8.9, Android SDK Platform 34, Build Tools 34.0.0, NDK 27.2.12479018 and Android SDK CMake 3.22.1. Set `ANDROID_HOME` to the SDK location, or open [android](android) in Android Studio. The first build needs access to Gradle dependencies unless they are cached. Run from the repository root.

```sh
gradle -p xr/android assembleDebug
```

The development APK goes under `xr/android/build/outputs/apk/debug/`. The [branch workflow](../.github/workflows/quest-debug.yml) builds this target when the Android project, panel, CMake configuration or workflow changes. It checks that the packaged movie is uncompressed so the extractor can open a file descriptor. It never deploys the app.

To check the asset on Linux, run `python3 tests/xr-motion.py` with FFmpeg and ffprobe on PATH. The test decodes all 120 frames, checks the timestamps and follows the marker. To regenerate the clip, run `python3 tools/make-motion.py` with Pycairo, DejaVu Sans Mono and FFmpeg with libx264. The generated clip already lives in the repository.

The [decoder](android/clip.cpp) uses [MediaCodec](https://developer.android.com/ndk/reference/group/media) with an [Android Surface swapchain](https://registry.khronos.org/OpenXR/specs/1.1/man/html/xrCreateSwapchainAndroidSurfaceKHR.html). The runtime owns the video images. The separate Vulkan swapchain retains the original card while the decoder starts. Losing Android or OpenXR visibility stops playback. The app releases the decoder and native window before closing the surface and ending the session.

## Linux viewer

Use a Linux desktop with a Vulkan driver and an OpenXR runtime that provides `XR_KHR_vulkan_enable2`, opaque stereo VR and an sRGB RGBA or BGRA swapchain supporting transfer uploads. For a Quest, [WiVRn](https://github.com/WiVRn/WiVRn#usage) is one way to provide the runtime. In that case the headset runs the matching WiVRn client. The Android card above runs separately.

Build dependencies on Fedora include `gcc-c++`, `cmake`, `pkgconf-pkg-config`, `openxr-devel`, `vulkan-headers`, `vulkan-loader-devel`, `qt6-qtbase-devel`, `gstreamer1-devel` and `gstreamer1-plugins-base-devel`. Runtime plugins include `gstreamer1-plugins-base` and, for sharing, `pipewire-gstreamer` 1.6 or newer with `on-disconnect=error`. Screen sharing also needs a running desktop portal with the requested source type.

From the repository root, build and run the offline tests.

```sh
cmake -S xr -B build/xr -DCMAKE_BUILD_TYPE=Release
cmake --build build/xr --parallel
ctest --test-dir build/xr --output-on-failure
```

The tests cover portal selections, card orientation, synthetic video and CLI options. They do not start an OpenXR runtime or ask for desktop access. To build just the C++ panel without Qt or GStreamer, configure a separate build directory with `-DPTB_DESKTOP=OFF`.

### Try the card first

Connect the headset to your chosen runtime. For an existing WiVRn setup, check the connection in `wivrn-dashboard`. The app uses the active runtime and makes no firewall changes. It opens no network listener of its own.

```sh
./build/xr/ptb-xr --test-card
```

This is also the default with no arguments. **First panel submitted** means OpenXR accepted the frame. Only the person in the headset can confirm what arrived. Use Ctrl+C to stop the viewer before trying another mode.

### Share one window

```sh
./build/xr/ptb-xr --window
```

Pick a disposable note, edit it and cover it with another window. Check what happens when you minimize it or open a dialog. Input stays on the PC. This mode mirrors the selected window and adds no display to KWin.

### Try a KWin destination

```sh
./build/xr/ptb-xr --virtual
```

**Everything on the new virtual display can be seen**, including messages, dialogs and other applications that land there. Use a test desktop with harmless content. The viewer requests a virtual source only. Both sharing modes reject a missing or mismatched source type, a physical monitor or multiple streams.

1. Approve a new virtual display if the portal offers one. Check whether a new output appears in Plasma and in the [KWin strip](../kwin/README.md).
2. Send a floating note to that output. Verify the text in the headset. Press **Meta+Alt+Shift+B** to recall it.
3. Send it again. Stop sharing in the desktop portal. Check that the viewer exits and the virtual display is removed. If KWin sees removal, the script should recover the window and grey out the target for 15 seconds by default.

The viewer ends on a portal close, capture error, end of stream or reported OpenXR session stop or loss. The initial frame has a 30-second deadline between calls. A blocked runtime call can delay shutdown. A wireless outage may leave the runtime alive. KWin observes the output list and has no independent headset heartbeat. Stop sharing locally if the output persists. No automatic reconnect or transfer of input is implemented.

## Next Android experiment

Confirm local playback on a Quest 3. Then send one encoded window from a paired Linux host to the headset. Keep the window's pose, head tracking and compositing local. Keep application state and capture permission on the host. Require a first-frame acknowledgement before committing a handoff. On host loss, cover the image immediately and expire the grey placeholder as described in the [station lifecycle](../docs/design.md#station-lifecycle). The two builds here do not yet talk to one another.

### References

- [OpenXR quad composition layers](https://registry.khronos.org/OpenXR/specs/1.1/man/html/XrCompositionLayerQuad.html)
- [OpenXR loader for Android](https://central.sonatype.com/artifact/org.khronos.openxr/openxr_loader_for_android) and [Android initialization](https://registry.khronos.org/OpenXR/specs/1.1/man/html/XrLoaderInitInfoAndroidKHR.html)
- [XDG ScreenCast portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html) and [KDE stream metadata](https://github.com/KDE/xdg-desktop-portal-kde/blob/v6.8.4/src/screencasting.cpp)
