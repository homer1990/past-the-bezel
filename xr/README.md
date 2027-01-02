# Headset experiments

Can an app on the headset keep a window in place while you turn your head? This experiment gives us an orientation check before we try to send a real window. The immersive viewers use the same [C++ panel](panel/panel.cpp) and [Vulkan upload](panel/vulkan.cpp).

| Build | Where the panel runs | What it can show |
| --- | --- | --- |
| [Relay](relay/README.md) | OpenXR with passthrough | A test pattern or one window sent by a Linux host over an existing ADB connection. |
| [Orbit](#orbit-and-room) | OpenXR with passthrough | A stereo launcher with sculpted shortcuts, remote pokes and one-handed window controls. |
| [Room](#orbit-and-room) | OpenXR with passthrough | A flat launcher, a movable local video and a wrist shortcut to recall the launcher. |
| [Hinge](#hinge-window-controls) | Quest Home | Three movable panels and an optional linked grid for testing center position, tilt and roll. |
| [Trio](#separate-home-panels) | Quest Home | Three Android activities with separate tasks and controls on each card. |
| [Home Check](#quest-home-window-test) | Quest Home | Child windows with requested angles. The test headset limits this app to two tethered children. |
| [Hinge 3D](#android-card) | Quest Home or the headset’s OpenXR runtime | A local video in a Home window or a 3D panel controlled with hands or Touch. |
| [Linux viewer](#linux-viewer) | On a Linux OpenXR runtime, optionally connected to a headset by WiVRn | The static card, a selected window or a virtual output. |

### What has been tested

On January 1, 2027, the [Motion build](https://github.com/homer1990/past-the-bezel/actions/runs/53170664204) ran on a physical Quest 3. The tester saw movement and both orientation markers. The panel stayed put during head turns. The 30 FPS label describes the encoded clip. No frame rate, latency or tracking error was measured.

The [Controls build](https://github.com/homer1990/past-the-bezel/actions/runs/53174280361) received a positive headset report. The [Spatial build](https://github.com/homer1990/past-the-bezel/actions/runs/53176529847) introduced Home and hand input. [Pivot](https://github.com/homer1990/past-the-bezel/actions/runs/53177613097) replaced the hand controls while keeping the Touch controller gestures. Host tests exercised the input, geometry, playback and return callback with simulated devices and software Vulkan. On Quest 3, the Pivot sliders rotated the image inside the Home window. The physical window remained level. The Linux viewer built on Fedora 45. Live portal capture and WiVRn delivery are unverified.

The Quest 3 tester confirmed that Trio’s windows appeared and could be moved. Closing and reopening tasks independently still needs verification. Both Hinge builds passed automated tests.

**Quest 3 field test · January 2, 2027**

| Build | Observation |
| --- | --- |
| Hinge 0.9 in Quest Home | The linked grid appeared. It stayed level and in place in both **Pose only** and **Right edge**. The app showed no error. |
| Hinge 3D 0.9 in OpenXR | The tester reported that the window controls worked well in the app’s immersive space. |
| Room 0.10 in OpenXR | The tester tried the launcher and suggested 3D icons and an open-palm grab. Individual app launches, hosting and tracking quality remain unmeasured. |
| Orbit 0.11 in OpenXR | One twist succeeded. Closing the hand could register as a pinch. A leftward cursor offset after Palm, visible aliasing, hands showing behind the window and an exit on headset removal were reported. The causes have not been verified on hardware. |

## Orbit and Room

**Orbit Reach 0.18** is a Quest test build. The launcher contains eight 3D objects between two control bars. **Show Motion** adds a second window with an offline test clip. Follow starts off. The video, controls and launcher share depth testing in the stereo renderer.

![Orbit with sculpted shortcuts and the Files pedestal highlighted](../docs/quest-orbit.png)

*Desktop Vulkan preview of the earlier launcher with simulated apps. The dark blue background stands in for passthrough.*

### Try it on Quest 3

Sign in to GitHub and download the `ptb-quest-orbit` artifact from the latest successful [Orbit build](https://github.com/homer1990/past-the-bezel/actions/workflows/quest-orbit.yml?query=branch%3Aexperiment%2Fopenxr-panel). Extract it and run these commands from the extracted folder with one authorized headset connected.

```sh
sha256sum -c ptb-quest-orbit.apk.sha256 &&
adb install ptb-quest-orbit.apk &&
adb shell am start -n io.github.homer1990.pastthebezel.reach18/io.github.homer1990.pastthebezel.room.RoomActivity
```

Open **Past the Bezel · Orbit Reach 0.18** in **Unknown Sources**. Check for **0.18** under **Orbit** in the top left. It installs alongside [Reach 0.17](https://github.com/homer1990/past-the-bezel/actions/runs/53339332995), [Reach 0.16](https://github.com/homer1990/past-the-bezel/actions/runs/53332878879), [Reach 0.15](https://github.com/homer1990/past-the-bezel/actions/runs/53252623195), [Reach 0.14](https://github.com/homer1990/past-the-bezel/actions/runs/53251000445), [Orbit Reach 0.13](https://github.com/homer1990/past-the-bezel/actions/runs/53249512642), [Orbit 0.11](https://github.com/homer1990/past-the-bezel/actions/runs/53234089324) and [Room 0.10](https://github.com/homer1990/past-the-bezel/actions/runs/53234089259). If the header says Room and shows a clock, the 3D renderer fell back. Check `adb logcat -d -s PastTheBezel | grep "Orbit unavailable"`.

### Tune the hand controls

Open **Tune** above the exit button. It opens on the active mode. Changing tabs lets you edit other modes while leaving the active one alone. Each press changes one setting by 10 percentage points between 50% and 200%. The settings take effect immediately and persist in this app on the headset. **Reset tab** restores only that tab to 100%. **Done** brings the launcher and any open media window back.

| Tab | What to try |
| --- | --- |
| **Point & tap** | In Reach mode, poke **Test tap** five times. Each selection adds one to the counter. If small pokes are missed, increase **Index tap**. If the ring jitters, increase **Aim smoothing**. Lower it if the ring trails behind. Higher **Wipe down** sensitivity needs a shorter stroke. |
| **Reach** | Change **Move**, **Tilt**, **Roll** and **Two-finger swipe** independently. Try 120% roll if a small wrist twist feels insufficient. |
| **Palm** | Set the amount of movement and rotation for the palm-facing grab. |
| **Pinch** | Set movement, two-hand resizing, edge tilt and corner roll. Controller movement stays unchanged. |

At 100% the movement gains and tap and wipe thresholds match 0.17. The new open-hand grab applies at every setting. Recenter clears alignment and keeps these percentages. The tap and wipe controls reduce the required motion gradually, so doubling the setting still requires a deliberate stroke.

### Placement near walls

On a supported headset, allow the optional **Spatial data** prompt to try room depth. Declining keeps the normal launcher and hand controls. Orbit asks once per install. To change your choice later, adjust the app permission in the headset settings. The [Quest Depth API](https://developers.meta.com/vr/documentation/native/android/mobile-depth/) supplies stereo depth during focused passthrough. The app samples it locally and does not save or transmit a room map.

1. Face a clear wall roughly a metre away and choose **Recenter**. With a stable depth reading, Orbit tries to leave about 12 cm between the new window and the wall. It keeps the window’s size and avoids moving the center closer than 50 cm.
2. Move an already placed panel behind a broad obstacle. Its contents should give way to a hollow **aqua** frame for the launcher or **gold** for Motion and Relay. Buttons inside a hidden window are inactive.
3. Reach with your open hand toward a thick edge or corner. Once the ring grows, close your thumb, index and middle fingers to retrieve the window. Keep holding to move it. If space is tight, pull the frame sideways into open space.

This test checks 45 locations on each panel in both eyes. It responds to broad obstructions covering at least a third of the samples. Small objects and individual edges can still intersect a window. A brief loss of depth preserves the last outline. If depth stays unavailable, ordinary windows return. Test these behaviors on hardware before relying on them.

### Check pointing stability

Aim near the edge of a model, move slowly down onto its name, then point at the neighboring model. The same base should stay lit on the model and label. A small margin keeps a selected model highlighted through a slight miss. While aiming, a direct hit on another object wins. A short index curl temporarily holds the original target. Then open Motion and reach with an open hand from its picture to the launcher. Wait for the ring to grow over the new window before closing your hand.

The ring snaps to the front of a model or the middle of a recognized control. An open-hand reach can grab the blank space between models. The optional **Close panels** button uses the ordinary cursor. Orbit measures side-to-side pointing motion on a plane through each model in the launcher's coordinates. It smooths small changes in finger direction while keeping the fingertip and wrist positions for a poke unfiltered. A short gap in essential joint data freezes the previous pointer or grip for up to 80 ms. A tracking gap cannot start a press or grab.

To check a stutter, keep pointing for at least five seconds and then run the following command.

```sh
adb logcat -d -s PastTheBezel | grep 'Reach frames=' | tail -5
```

To check whether depth started and which Motion path ran, use this command.

```sh
adb logcat -d -s PastTheBezel | grep -E 'Environment depth|Motion surface fallback|First H.264 frame|Orbit unavailable' | tail -10
```

Each `Reach` line counts frames in a five-second interval. `longIntervals` counts gaps over 1.5 predicted display periods. `pointing` counts frames with a recognized pointing hand, `onModel` records frames with a model highlighted, `holding` counts active fist grabs and `frozen` counts frames held during brief tracking gaps. `pair` counts frames with two parallel pointing fingers and `swipe` counts frames with a window captured for rotation. `curl` counts frames spent preparing an index tap. `flashes` counts the starts of visible tap flashes, which can merge on closely spaced taps or clear when a command changes the layout. For the new grab, compare `openHand` (extended hand), `grabReady` (settled on a window), `closed` (thumb, index and middle curled) and `holding` (captured). These counters contain no hand coordinates or app names. They do not measure display latency.

### Hand controls

| Reach gesture | Result |
| --- | --- |
| Point with your index and curl your middle, ring and little fingers. Aim at a model or button. | A mint ring appears. The model’s base lights up. |
| Let the ring settle on **Follow**. Briefly curl the index, then point back at the same switch. Repeat three times. | The ring should stay on Follow through the bend. A coral flash confirms a tap. Each tap should toggle Follow once, even with your arm resting. |
| After a short steady index point, extend your middle finger beside your index. Keep the two fingers together and swipe. | A coral dot marks the window center. Swipe left or right to turn the window and up or down to tilt it. Fold the middle finger or open the hand to leave the window at that angle. |
| Start with a relaxed pointing finger. Let the ring settle. Straighten the index slightly as you tip your hand down. Your wrist can stay in place. | One press. Return to your relaxed pointing pose to repeat. Try switching **Follow** on and off. A rigid forward push sends no click. Holding a tap sends no repeats. The app launcher separately guards against duplicate launches for 650 ms. |
| Extend your arm with all fingers open. Aim your arm at the window. Once the ring grows, curl your thumb, index and middle fingers inward. | The coral marker shows the center of the captured window. Move or turn your hand. Open it again to release. The ring and little fingers can stay relaxed during closure. |
| Cover the intended window with your open palm, fingers up and palm facing away. Wait for the ring above its top edge to grow and wipe down about 20 cm in half a second. | Motion or Relay closes its panel. A wipe on the launcher opens **Wanna exit?**. Poke **Stay** or **Exit**. The first target stays selected throughout the stroke. |

**Arm aim.** The Quest driver estimates the shoulder from headset position and horizontal facing, then aims from the shoulder through the tracked wrist. You can reach with a sideways palm and relaxed fingers. One pointing finger alone cannot arm a grab. An upright, outward-facing palm is reserved for wiping. The estimated shoulder can be off if you turn your head independently of your torso. No elbow or body tracking is used.

**Index taps.** Reach measures the angle between the wrist-to-knuckle and knuckle-to-tip directions. A bent finger can sweep across another row during a tap. The launcher holds its original selection for up to 700 ms and checks the target again on return. A distinct curl and return can work with the wrist still. A smaller curl needs a downward hand motion. A tracking gap, sideways turn, fist or page change cancels the prepared tap. The earlier straightening gesture with a wrist dip still works.

**Two-finger rotation.** You can also start with both fingers together. Aim at the window or hold the two fingers upright over it for about 120 ms. Keep your ring and little fingers curled. After capture, the midpoint between the two fingertips controls both angles relative to the starting view. The first 8 mm absorb small tremors. A 7 cm swipe turns a front-facing window about 28°. Moving back to the start undoes the rotation until you release. A brief tracking gap freezes the window and resets the starting position on return. Use an open-hand reach followed by a grab to retrieve an outlined window.

The thresholds are experimental. The host tests use synthetic hand joints at 60, 72, 90 and 120 Hz. Try the gestures on **Follow** and **Show Motion** before launching other apps.

These examples use the default Reach sensitivities. A 5 cm movement translates the window by 8 cm. A 15° twist rolls it by 30°. Tiny changes are smoothed, and the previous facing and distance limits remain. Release and grab again to continue from a comfortable hand position. Palm has independent settings.

**Reach** starts by default. Tap the mode button to cycle through **Palm**, **Pinch** and back to **Reach**. Palm uses an open palm to aim before closing the fist. In both one-handed modes, isolated index pinches can still click buttons on release. Pinch dragging, the middle-finger recenter gesture and wrist recall are disabled there. Select Pinch to restore the earlier two-hand controls for moving, sizing and rotating.

**Align finger** and **Align palm** calibrate the current gesture. **Align cursor** adjusts the ordinary button pointer. Aim naturally at the dot in the top bar with the same hand for one steady second. A timeout keeps the previous setting. Each hand and aiming method has its own correction. Repeating calibration replaces that correction. **Recenter** clears the adjustments and arranges the windows again.

The hand silhouette is estimated from tracked joints. Check fingers against both a bright video and the launcher. The room check works on whole windows. It does not mask individual pixels behind furniture. If the decoder falls back to a direct Android Surface, the video cannot use this hand mask. Higher-resolution text, mipmaps and up to 4× multisampling target shimmer. Image quality and performance still need a Quest check.

**Headset removal.** Orbit Reach pauses its decoder on an OpenXR stop and waits for the headset to become ready again. Test by taking the headset off, putting it back on and checking the launcher pose. A runtime exit, session loss or destroyed Android activity can still end the app. If it disappears, `adb logcat -d -s PastTheBezel | tail -60` includes the OpenXR state transitions. Relay ends its share when it loses focus.

**Next experiment.** Let the fist grab an individual object when aimed at its model. Keep the frame and open space as handles for moving the whole window. This build still moves the whole window from any grab point.

### Which windows can move?

The launcher and Motion belong to Past the Bezel. **Panels via Quest** launches an app through the system. **Panels via Room** can request up to two hosted 2D panels. Quest controls their placement and can decline a request. Launching another immersive app can interrupt this session. The Meta filter groups shortcuts and likely package names. It cannot verify publishers or make hidden apps visible.

The Orbit APK requests hand tracking, window management and optional spatial data for room depth. It uses compositor passthrough and has no camera, microphone or internet permission. Apps launched from it have their own permissions.

### Build and test

The [portable workspace](workspace) handles geometry, picking and gestures. The [Quest driver](drivers/quest) supplies joint samples, Android app metadata and passthrough. Most of the implementation was AI-generated. Please distinguish desktop test results from headset observations in reports.

With CMake, a C++20 compiler and OpenXR headers, run from the project root without a headset. These tests cover the sensitivity controls, arm aiming, snapping, pointing after rotation, finger taps, three-finger grabs, downward wipes, hand masks, stereo depth, outline retrieval, pixel conversion and the original workspace controls.

```sh
cmake -S xr/workspace -B build/orbit -DPTB_ORBIT=ON
cmake --build build/orbit
ctest --test-dir build/orbit --output-on-failure
```

For the Android build use the [workflow toolchain](../.github/workflows/quest-orbit.yml) and run `gradle --no-daemon -Porbit -p xr/drivers/quest assembleDebug`. Omit `-Porbit` for Room. Both write to the same Gradle output directory, so copy the APK before switching builds.

## Hinge window controls

**Past the Bezel · Hinge 0.9** opens three independent Home panels like Trio. Use Home’s white edge to move A, B or C. For the angle test, A controls a separate linked display. B and C can stay closed. This app stays in Home.

Both **Pose only** and **Right edge** request a 3D pose and bounds when creating the grid. **Right edge** also supplies an anchor. Neither mode tests live layout changes on the existing window. The [Home layout guide](https://developers.meta.com/vr/documentation/android-apps/meta-vr-layout-anchors/) describes relative positioning and leaves final placement to Horizon OS.

### Reproduce the Home test

1. Sign in to GitHub and download `ptb-quest-hinge` from the [Home build](https://github.com/homer1990/past-the-bezel/actions/runs/53216949309). Extract the ZIP and run the following in that folder with one authorized headset connected.

   ```sh
   sha256sum -c ptb-quest-hinge.apk.sha256 && adb install ptb-quest-hinge.apk
   ```

2. Open **Past the Bezel · Hinge** from **Unknown Sources**. On A choose **Angle pad**. Look for a separate grid. If it is out of sight, tap **Pose only** to switch to **Right edge**. This adds an anchor hint that may affect placement.
3. Choose **Roll Z**, then **−30°**. Wait for the grid to appear. Choose **+30°**. Watch the **outer border of the linked grid**. Does its slope reverse? A itself stays level. Repeat with **Tilt X** and **Tilt Y**. Each preset isolates one axis and preserves the requested center.
4. Drag from inside the pad, release and repeat the angle test. The requested center should stay where you moved it. **Reset** restores the starting center and levels all axes. **Retry** repeats a request. **Done** closes the linked grid and brings back A’s controls.

![The angle pad with a fixed center marker, four highlighted roll corners, and tilt controls on the sides](../docs/hinge-pad.png)

*Host preview of the [angle pad](home-panels/src/main/java/io/github/homer1990/pastthebezel/trio/PadArt.java) drawn with a Java2D stand-in. The separate display is outside this view.*

| Start on the pad | Motion | Requested change on release |
| --- | --- | --- |
| Interior | Drag anywhere inside | Move the center by the drag displacement in X and Y at fixed depth |
| Corner | Sweep around the center | Roll Z |
| Top or bottom | Drag vertically | Tilt X |
| Left or right | Drag horizontally | Tilt Y |

One pointer can use every control. To test two, hold the interior and drag a corner or edge with the other hand. **Peak** counts the most simultaneous contacts the pad has received. A reading of 2 confirms two contacts reached the app. It does not identify which hands supplied them.

The [placement parameters](https://developers.meta.com/vr/reference/metavr-os-jsdk/v207/class_metavr_app_volumetricwindow_volumetric_window_placement_params/) accept a requested pose at creation. The [transaction API](https://developers.meta.com/vr/reference/metavr-os-jsdk/v207/class_metavr_app_volumetricwindow_volumetric_window_transaction/) has no pose setter. Hinge replaces one linked display on release and leaves the grid artwork upright. The displayed angles describe the request. Only the headset can show whether Home honored it.

Build with JDK 17, Gradle 8.13, Android SDK Platform 35 and Build Tools 35.0.0. Run `gradle -p xr/home-panels assembleDebug` from the repository root. The [workflow](../.github/workflows/quest-trio.yml) tests task management, gestures and 10,000 combinations of translation and rotation before checking the signed APK and its app-scoped window permission.

## Separate Home panels

**Past the Bezel · Trio 0.8** asks Quest Home to run A, B and C as three separate Android tasks. Every window has controls for the other two. There is no controller window to keep open.

<p>
  <img src="../docs/trio-a.png" width="32%" alt="Mint calibration card A">
  <img src="../docs/trio-b.png" width="32%" alt="Coral calibration card B">
  <img src="../docs/trio-c.png" width="32%" alt="Periwinkle calibration card C">
</p>

*Host previews of the [drawing code](home-panels/src/main/java/io/github/homer1990/pastthebezel/trio/TrioCard.java) using a Java2D stand-in. The controls and Home window borders are outside these images.*

### Try Trio on Quest

1. Download `ptb-quest-trio` from the [Trio build](https://github.com/homer1990/past-the-bezel/actions/runs/53182724659) while signed in to GitHub. Extract the ZIP. GitHub keeps the artifact for seven days. The app installs alongside Home Check and Pivot.
2. With one authorized headset connected, run the following in the extracted folder.

   ```sh
   sha256sum -c ptb-quest-trio.apk.sha256 && adb install ptb-quest-trio.apk
   ```

3. Open **Past the Bezel · Trio** from **Unknown Sources**. On A choose **Open B**. On B choose **Open C**. Look for three different task numbers in the top right corners.
4. Grab the white edge of B and move it away from Navigator. Check whether A and C stay put. Resize B. Each card should keep its own shape and controls.
5. Choose **Close A** on A. Check whether B and C remain usable. On C choose **Open A** and check whether A comes back without replacing either of the others.

If a task already exists, **Show** brings it forward. **Open** also checks for a minimized task before creating another one. If Home hides an older panel, check Navigator. [Quest Home can dock three windows at once](https://www.meta.com/en-gb/help/quest/542427545314119/), including other apps. Drag a panel away from Navigator to make space. Separate task numbers establish Android task identity. The move and close tests establish whether Home treats them independently.

### Why change the launch path?

A Quest 3 running Home Check reported a limit of two tethered child windows. That experiment supplies a parent token even in **Pose only** mode. Trio uses [Meta's multi-panel activity launch](https://developers.meta.com/vr/documentation/android-apps/features-overview/). It calls `startActivity` with `FLAG_ACTIVITY_LAUNCH_ADJACENT`, `FLAG_ACTIVITY_NEW_TASK` and `FLAG_ACTIVITY_MULTIPLE_TASK`. It never calls `addWindow` or supplies a parent token. Home controls placement. Trio cannot request pitch, yaw or roll through this launch path. The earlier APK is still useful for testing one child at a time.

The [Trio 0.8 source](https://github.com/homer1990/past-the-bezel/tree/6bc7213c1ca6baf3ce802602af9173e6c0812299/xr/home-panels) preserves the standalone version. The current project in that directory builds Hinge.

## Quest Home window test

**Past the Bezel · Home Check 0.7** tests whether Horizon OS will place a child window and honor a requested angle. The app draws the same upright grid in each window and never transforms the pixels. It has no immersive activity, passthrough, streaming or custom gestures. It installs alongside Pivot and Home Test 0.6.

On Quest 3, the [0.6 build](https://github.com/homer1990/past-the-bezel/actions/runs/53180142549) opened its controls but reported `RuntimeException · Adding window failed` for every combination tried. All modes passed a null Android host input token to [SurfaceControlViewHost](https://developer.android.com/reference/android/view/SurfaceControlViewHost). [Android can reject that during view attachment](https://android.googlesource.com/platform/frameworks/base/+/master/services/core/java/com/android/server/wm/Session.java#903), before the request reaches Meta. The old diagnostic omitted the nested error, so the cause on that headset is unconfirmed. Version 0.7 obtains the input token from the attached parent, reports the failing step and preserves the cause chain.

![Upright calibration card with a rectangular border, four corner marks, a vertical arrow and a level crosshair](../docs/home-card.png)

*Host preview of the [card drawing code](home-probe/src/main/java/io/github/homer1990/pastthebezel/home/CardView.java) using a Java2D stand-in. Actual window placement needs a headset test.*

### Try it in Home

**Quest 3 result.** Home reported a two-child limit in version 0.7. For an angle test, select **Pose only**, choose **Roll Z** and tap **Card 1**. Choose **Reverse angles** to request the opposite tilt for that one card. The three-card procedure below can hit the limit.

1. While signed in to GitHub, download `ptb-quest-home-check` from the [Home Check build](https://github.com/homer1990/past-the-bezel/actions/runs/53181410692). Extract the ZIP. GitHub keeps this debug build for seven days.
2. With one authorized Quest connected, run the following in the extracted directory.

   ```sh
   sha256sum -c ptb-quest-home-check.apk.sha256 && adb install ptb-quest-home-check.apk
   ```

3. Open **Past the Bezel · Home Check** from **Unknown Sources**. Look for an upright card on the right. **Check one** starts this test again. First, **Surface** supplies an embedded view. On failure, **Activity** automatically tries the same placement with a separate Android activity, skipping the embedded view. Each attempt can take up to 10 seconds. If neither succeeds, save the report below. If a grid appears, tap **Test angles** to request −30°, 0° and +30° with the selected content type.
4. Choose **Reverse angles**. The app removes the cards and requests new ones at the same positions, with opposite angles. Check whether the outer borders swap slopes while the middle one stays level. If the windows move between attempts, tap **Card 1** and use **Reverse angles** to repeat the test with just that card.
5. Select **All 0°**, then **Place three** to compare. Try **Tilt X** for top-to-bottom tilt and **Tilt Y** for side-to-side tilt. Tap **Place three** after each selection. Move your head a little to judge depth.
6. If the cards stay level, overlap or fail, select **Roll Z** again. Try **Pose + anchors**, then **Anchors only**. Tap **Place three** each time. These anchors attach the cards to the left, top and right edges of the parent window. **Anchors only** omits the angle, 3D position and physical bounds. Tap a single card if there appears to be a limit on simultaneous windows. **Clear** removes the cards and retries any failed removals.

### Reading the results

| Observation | Interpretation |
| --- | --- |
| **Android host token** or **Android setView** | Android could not prepare the surface. No placement request went to Home for that attempt. Check the Activity result. |
| **Surface** fails and **Activity** creates a visible grid | Home can place a child activity. Use Activity for the angle test. |
| **Meta addWindow** or a numbered error | The placement call was reached. Include the exact result for each content type. |
| The outer borders reverse with the requested angles | Evidence that Home honors that axis on this OS build. Check the other axes independently. |
| **Created** with no visible change on reversal | Home returned a window token. The result alone tells us nothing about the applied angle. |
| **Created** but some cards are missing | Check for overlap or clipping by requesting one card at a time. |
| **Anchors only** works and **Pose only** fails | Home can place child windows. Record the errors to narrow down which placement options it accepts. |
| A policy error, an unavailable API or a timeout | Record the exact status, Meta OS API number and app window permission. The tilt test is inconclusive. |

The [window code](home-probe/src/main/java/io/github/homer1990/pastthebezel/home/HomeWindows.java) uses Meta's [window manager](https://developers.meta.com/vr/reference/metavr-os-jsdk/v207/class_metavr_app_volumetricwindow_volumetric_window_manager/) and [placement requests](https://developers.meta.com/vr/reference/metavr-os-jsdk/v207/class_metavr_app_volumetricwindow_volumetric_window_placement_params/). This build attempts placement on Meta VR OS API 207 or newer. The user-facing Horizon OS version can differ from [the SDK API version](https://developers.meta.com/vr/documentation/android-apps/metavr-os-sdk-versioning/). The three requested centres are 51 cm apart. The requested face is 40 × 25 cm. The system chooses the final placement. This test covers initial placement only. Continuous two-hand manipulation would need a separate test.

**OpenXR** reports how many of `XR_EXT_spatial_container` and `XR_EXT_spatial_container_self_rendering` the loader advertises. **Show list** includes all advertised extensions and any error. **Scan again** retries the query. The [probe](home-probe/src/main/cpp/probe.cpp) never creates an OpenXR instance or session. An unknown result means the query failed. Neither the extension count nor the Home placement result predicts the other.

The debug APK writes the current session to its private app directory. After the check finishes, read the short report before reopening the app. It includes the OS API versions, app permission, OpenXR summary and individual placement results. The next session replaces it. Review it before sharing.

```sh
adb exec-out run-as io.github.homer1990.pastthebezel.homecheck cat files/home-test.txt
```

If the headset blocks `run-as`, the status at the top of the control panel includes both attempts when the first failed. Record that text and how many cards you saw. For an angle test, also note what changed on reversal. The full extension list remains available in **Show list** and via `adb logcat -d -s PtbHome`.

### Build Home Check

Use JDK 17, Gradle 8.13, Android SDK Platform 35, Build Tools 35.0.0, NDK 27.2.12479018 and SDK CMake 3.22.1. From the repository root, run `gradle -p xr/home-probe assembleDebug`. The output is under `xr/home-probe/build/outputs/apk/debug/`. The [workflow](../.github/workflows/quest-home.yml) checks 72 angle and placement combinations, builds the APK and verifies its signature, launch category, permissions and native libraries.

## What to look for in Hinge 3D and the Linux viewer

A white arrow points up inside a mint circle. A mint square is on the left and a coral diamond on the right. Check that the border is complete, the grid cells are square and the circle looks round with the angles reset. In 3D, turn your head a little and look back. The card should stay at the same spot relative to the runtime's local origin. Recentring can move that origin.

In OpenXR, the 1280 × 720 quad starts 1.3 metres wide and 1.5 metres in front of the local origin, visible to both eyes in opaque VR. It has no room anchor, camera, passthrough, audio or remote input. If the panel is outside your field of view, check how the runtime defines its local origin.

## Android card

**Past the Bezel · Hinge 3D 0.9** is a [hybrid Quest app](https://developers.meta.com/vr/documentation/android-apps/spatial-sdk/hybrid-apps-overview/). It runs one view at a time. Both play the same [four-second clip](android/src/main/assets/motion.mp4) locally. The app requests hand tracking and has no network permission. It needs no PC connection to play.

### Home window

Launch the app from Home to put it beside your other windows. Use the system bar to move it and the edges to resize it. The system delivers hand and controller input to the buttons and sliders. **Tilt X** and **Tilt Y** cover ±60°. **Rotation** covers ±180°. **Reset** zeros all three angles. The player remembers the angles, playback position and pause state when leaving Home.

[Horizon OS manages the window](https://developers.meta.com/vr/essentials/horizon-os-panel-sizing/). The three sliders change the perspective of the image inside that rectangle. You can see this by comparing the angle of the grid with the edge of the window.

### Open in 3D

Select **Open in 3D** to leave the Home window and start a fresh OpenXR session. The panel, buttons and pointer now share a single 3D pose. A mint ring marks a hit. During a grab the marker turns coral and shows the panel center. Grab the video with either hand or a controller. Release to leave the panel in place.

Release the panel, then aim at **Center**, **Pause** / **Resume** or **Home** below the panel and pinch or squeeze the side grip to select it. **Home** closes the decoder and OpenXR session, then asks Horizon OS to reopen the Home window. The two players keep separate states. A 3D pose lasts for one session.

### Hand controls

Enable [hand tracking](https://developers.meta.com/vr/documentation/native/android/mobile-hand-tracking/), put the controllers down and open both hands. Aim either hand at the video, then pinch thumb and index finger. **The first pinch moves the center.** Starting off-center leaves the panel in place until you move. The app adds the displacement of your aim point to the panel’s starting center. Keep the first aim steady to rotate, tilt or resize in place with the other hand.

Keep holding. Point your other hand at the panel and check the mint label before you pinch. The label turns coral and the selected tool stays active until you release.

| Second pinch | Motion | Result |
| --- | --- | --- |
| Any corner | Sweep the corner in an arc around the center | Rotate in the panel’s plane |
| Top or bottom edge | Push away or pull toward you | Tilt X |
| Left or right edge | Push away or pull toward you | Tilt Y |
| Inside the panel | Spread your hands or bring them together | Resize |

Release just the second pinch to choose another tool. Release the first to set the panel down. Pinch thumb and middle finger with the index finger free to recenter and level it.

Each edge covers the outer eighth of its dimension. Where two edges meet, the corner wins. Tilt follows the change in depth between palms along the panel’s starting normal. The first 4 mm absorb jitter, then 10 cm gives 30° of tilt. A single tilt stops at 75° or earlier near an edge-on view. For rotation, keep the second pointer away from the center. Entering the small area around the center cancels rotation until the next pinch. A pinch that starts outside the video does nothing.

The viewer uses `XR_EXT_hand_tracking` and `XR_FB_hand_tracking_aim` when both are available. An active Touch pointer takes priority on that side. The app ignores system gestures. If tracking or focus drops, open your fingers and pinch again. The corner guide needs five compositor layers. With four, both pointers remain visible. With three, the tool label takes priority over the center marker.

### Touch controls

| Action | Result |
| --- | --- |
| Hold the side grip while pointing at the video | Move the aim point to translate the center. Turn the controller to tilt and roll the panel around its center. |
| Thumbstick left or right | Shrink or enlarge the panel while aiming at it or holding it. Width ranges from 0.45 to 2.6 metres. |
| Thumbstick up or down | Push the panel away or bring it closer. The stronger thumbstick axis wins. |
| A on the right or X on the left | Bring the panel to eye level at its starting size and distance. Works without aiming at it. |
| B on the right or Y on the left | Pause or resume playback. While paused you can still move the panel. |

### Try it on the headset

1. Download the `ptb-quest-hinge-3d` artifact from the [Hinge 3D build](https://github.com/homer1990/past-the-bezel/actions/runs/53217025508). GitHub requires sign-in. Artifacts expire after seven days. Extract the ZIP and open a terminal in the extracted directory.
2. On Fedora, run `sha256sum -c ptb-quest-hinge-3d.apk.sha256`. With one authorized headset available through ADB, run `adb install ptb-quest-hinge-3d.apk`. Hinge 3D installs alongside Hinge and Pivot. Later CI builds may have different debug signing keys.
3. Launch **Past the Bezel · Hinge 3D** from Unknown Sources. Put it beside another Home window. Try all three sliders, resize the window and check that all four corners stay visible. Reset the angles.
4. Choose **Open in 3D**. Check the left and right markers and watch the dot complete two laps. Pause the clip. Pinch off-center and move the panel a short distance. Hold the first aim still. Use the other hand to rotate a corner, release it and tilt a side. Check that the center stays put through both changes. Release both, then resume playback on the angled strip.
5. Switch hands, resize from the interior and try a middle-finger reset. Open the system menu during a grab. Return with the grip still held. The panel should stay put until a fresh grip. If the runtime ends the session, relaunch.
6. Select **Home** on the strip. Look for the original slider settings and check that the Home player still works.

In 3D the app submits a static card through Vulkan while the decoder starts. If the arrow stays still **and there is no moving dot or counter**, the static fallback is showing. Capture the reason on an authorized debugging connection.

```sh
adb logcat -d -s PastTheBezel
```

| Log message | What it tells us |
| --- | --- |
| First H.264 frame released to the OpenXR surface | The decoder handed a frame to the surface. Check both eyes for actual playback. |
| Hands unavailable, Controls unavailable or Hints unavailable | Input setup or the extra display layers failed. Playback can still work. |
| Static card fallback | The following text identifies the failed step. Examples include an unavailable extension, codec setup failure or a three-second stall. |
| An error before the card appears | Check the OpenXR loader, Vulkan support and runtime session. |

A frozen frame with a counter is different from the plain static card. Record the visible frame number and the last app log line. Keep device identifiers and unrelated logs private.

### Build and test

For a local APK, use JDK 17, Gradle 8.9, Android SDK Platform 34, Build Tools 34.0.0, NDK 27.2.12479018 and Android SDK CMake 3.22.1. Set `ANDROID_HOME` to the SDK location, or open [android](android) in Android Studio. The first build needs access to Gradle dependencies unless they are cached. Run from the repository root.

```sh
gradle -p xr/android assembleDebug
```

The development APK goes under `xr/android/build/outputs/apk/debug/`. The [branch workflow](../.github/workflows/quest-debug.yml) builds this target when the Android project, panel, CMake configuration or workflow changes. It verifies the signature, Home launcher, VR activity, hand permission, absence of internet permission, Java bytecode and native libraries. It checks that the packaged movie is unchanged and uncompressed so the extractor can open a file descriptor. It never deploys the app.

To check the asset on Linux, run `python3 tests/xr-motion.py` with FFmpeg and ffprobe on PATH. The test decodes all 120 frames, checks the timestamps and follows the marker. To regenerate the clip, run `python3 tools/make-motion.py` with Pycairo, DejaVu Sans Mono and FFmpeg with libx264. The generated clip already lives in the repository.

The OpenXR [decoder](android/clip.cpp) uses [MediaCodec](https://developer.android.com/ndk/reference/group/media) with an [Android Surface swapchain](https://registry.khronos.org/OpenXR/specs/1.1/man/html/xrCreateSwapchainAndroidSurfaceKHR.html). The runtime owns the video images. The separate Vulkan swapchain retains the original card while the decoder starts. Losing Android or OpenXR visibility stops playback. The app releases the decoder and native window before closing the surface and ending the session.

## Linux viewer

Use a Linux desktop with a Vulkan driver and an OpenXR runtime that provides `XR_KHR_vulkan_enable2`, opaque stereo VR and an sRGB RGBA or BGRA swapchain supporting transfer uploads. For a Quest, [WiVRn](https://github.com/WiVRn/WiVRn#usage) is one way to provide the runtime. In that case the headset runs the matching WiVRn client. The Android card above runs separately.

Build dependencies on Fedora include `gcc-c++`, `cmake`, `pkgconf-pkg-config`, `openxr-devel`, `vulkan-headers`, `vulkan-loader-devel`, `qt6-qtbase-devel`, `gstreamer1-devel` and `gstreamer1-plugins-base-devel`. Runtime plugins include `gstreamer1-plugins-base` and, for sharing, `pipewire-gstreamer` 1.6 or newer with `on-disconnect=error`. Screen sharing also needs a running desktop portal with the requested source type.

From the repository root, build and run the offline tests.

```sh
cmake -S xr -B build/xr -DCMAKE_BUILD_TYPE=Release
cmake --build build/xr --parallel
ctest --test-dir build/xr --output-on-failure
```

The tests cover grab and release, center movement from off-center grabs, rotation, edge tilt, gesture changes, toolbar hits, two-hand scaling, tracking loss, placement limits, control graphics, portal selections, card orientation, synthetic video and CLI options. They do not start an OpenXR runtime or ask for desktop access. To build just the C++ panel without Qt or GStreamer, configure a separate build directory with `-DPTB_DESKTOP=OFF`.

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

## Relay window receiver

[Relay 0.12](relay/README.md) sends one encoded window from the Linux desktop portal to the headset over an existing authorized ADB connection. It replaces Orbit’s local movie with a view-only display. The sender waits for an acknowledgement after each successful frame submission. On host loss the receiver covers the image and expires the grey placeholder after 15 seconds, as described in the [station lifecycle](../docs/design.md#station-lifecycle).

The [build and test run](https://github.com/homer1990/past-the-bezel/actions/runs/53243639640) verified the debug APK, Linux sender and a synthetic capture loop with simulated forwarding and presentation. A real desktop portal, Quest-side socket access, Android decoding and hands-on latency still need a device test. The next step is to verify that closing the selected window or revoking the portal share clears the headset while leaving unrelated applications alone.

### References

- [OpenXR quad composition layers](https://registry.khronos.org/OpenXR/specs/1.1/man/html/XrCompositionLayerQuad.html)
- [OpenXR loader for Android](https://central.sonatype.com/artifact/org.khronos.openxr/openxr_loader_for_android) and [Android initialization](https://registry.khronos.org/OpenXR/specs/1.1/man/html/XrLoaderInitInfoAndroidKHR.html)
- [XDG ScreenCast portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html) and [KDE stream metadata](https://github.com/KDE/xdg-desktop-portal-kde/blob/v6.8.4/src/screencasting.cpp)
