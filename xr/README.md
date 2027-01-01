# A first OpenXR panel

Can an app on the headset keep a window in place while you turn your head? This experiment gives us an orientation check before we try to send a real window. Both builds use the same [C++ panel](panel/panel.cpp) and [Vulkan upload](panel/vulkan.cpp).

| Build | Where the panel runs | What it can show |
| --- | --- | --- |
| [Android card](#android-card) | On the headset, using its own OpenXR runtime | A locally generated card. No PC connection. |
| [Linux viewer](#linux-viewer) | On a Linux OpenXR runtime, optionally connected to a headset by WiVRn | The same card, a selected window or a virtual output. |

**Status.** The Linux viewer builds on Fedora 45. A simulated OpenXR runtime and Mesa software Vulkan were used to check pixel uploads, skipped frames and session loss. The Android entry point was exercised on Linux with stand-ins for JNI and NativeActivity. Android packaging, live portal capture, WiVRn delivery and physical headset behavior remain unverified.

## What to look for

A white arrow points up inside a mint circle. A mint square is on the left and a coral diamond on the right. Check that the border is complete, the grid cells are square and the circle looks round. Turn your head a little and look back. The card should stay at the same spot relative to the runtime's local origin. Recentring can move that origin.

The 1280 × 720 quad is 1.3 metres wide, 1.5 metres in front of the local origin, visible to both eyes in opaque VR. It has no room anchor, camera, passthrough, audio or remote input. If the panel is outside your field of view, check how the runtime defines its local origin.

## Android card

This is the first source project for a standalone receiver. Its launcher is configured for Quest 3, arm64. The app builds the card in memory. It uses the Android NDK, Khronos OpenXR loader and Vulkan. It requests no network permission. It has no Qt, GStreamer, WiVRn or desktop dependency. The first build needs access to Gradle dependencies unless they are cached.

Use JDK 17 and Gradle 8.9 with Android SDK Platform 34, Build Tools 34.0.0, NDK 27.2.12479018 and Android SDK CMake 3.22.1. Set `ANDROID_HOME` to the SDK location, or open [android](android) in Android Studio. From the repository root with Gradle on PATH, run

```sh
gradle -p xr/android assembleDebug
```

Look for the debug APK under `xr/android/build/outputs/apk/debug/`. This is a development build. No store submission, installation or pairing is automatic.

Launch **Past the Bezel · Card** on the headset. Check the pattern, pause and resume the app, then close and reopen it. The app also logs whether the runtime advertises `XR_KHR_android_surface_swapchain`. On an already authorized debugging connection, the relevant lines can be read with

```sh
adb logcat -d -s PastTheBezel
```

An available extension means we can try a decoder surface. It doesn't establish that a specific codec or stream works.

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

First decode a bundled, moving clip on the headset. Try [MediaCodec](https://developer.android.com/reference/android/media/MediaCodec) with an [OpenXR Android Surface swapchain](https://registry.khronos.org/OpenXR/specs/1.1/man/html/xrCreateSwapchainAndroidSurfaceKHR.html) when available. That path needs a separate image producer because the decoder owns the surface. Keep the CPU upload path for the card.

Then send one encoded window from a paired Linux host to the headset. Keep the window's pose, head tracking and compositing local. Keep application state and capture permission on the host. Require a first-frame acknowledgement before committing a handoff. On host loss, cover the image immediately and expire the grey placeholder as described in the [station lifecycle](../docs/design.md#station-lifecycle). The two builds here do not yet talk to one another.

### References

- [OpenXR quad composition layers](https://registry.khronos.org/OpenXR/specs/1.1/man/html/XrCompositionLayerQuad.html)
- [OpenXR loader for Android](https://central.sonatype.com/artifact/org.khronos.openxr/openxr_loader_for_android) and [Android initialization](https://registry.khronos.org/OpenXR/specs/1.1/man/html/XrLoaderInitInfoAndroidKHR.html)
- [XDG ScreenCast portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html) and [KDE stream metadata](https://github.com/KDE/xdg-desktop-portal-kde/blob/v6.8.4/src/screencasting.cpp)
