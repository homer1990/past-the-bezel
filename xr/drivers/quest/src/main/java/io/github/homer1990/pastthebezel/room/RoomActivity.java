// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.room;

import android.app.NativeActivity;
import android.app.PendingIntent;
import android.content.ComponentName;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.PorterDuff;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.os.SystemClock;
import android.text.TextPaint;
import android.text.TextUtils;

import java.nio.ByteBuffer;
import java.time.LocalTime;
import java.time.format.DateTimeFormatter;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.HashSet;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.function.IntSupplier;

/** Immersive launcher. Only the OpenXR thread paints the board and selects its tiles. */
public final class RoomActivity extends NativeActivity {
    private static final String VR = "com.oculus.intent.category.VR";
    private static final String HMD = "org.khronos.openxr.intent.category.IMMERSIVE_HMD";
    // Prefer the immersive launch path when one component advertises several categories.
    private static final String[] CATEGORIES = {VR, HMD, Intent.CATEGORY_LAUNCHER,
            "com.oculus.intent.category.2D", "com.oculus.intent.category.VR_HOME_LAUNCHER",
            "com.oculus.intent.category.OVERLAY_LAUNCHER", Intent.CATEGORY_LEANBACK_LAUNCHER};
    private static final int PAGE_SIZE = 8, ICON = 80;
    private static final String[] FILTERS = {"All apps", "Meta", "Panels", "XR"};

    private record Tile(String name, int shortcut, ComponentName component, String category, Bitmap icon) {
        boolean immersive() { return VR.equals(category) || HMD.equals(category); }
        boolean matches(int tab) {
            if (tab == 0) return true;
            if (shortcut >= 0) return tab == 1;
            if (tab != 1) return immersive() == (tab == 3);
            // A navigation aid only. Package names do not authenticate the publisher.
            String pkg = component.getPackageName();
            return pkg.startsWith("com.oculus.") || pkg.startsWith("com.meta.")
                    || pkg.startsWith("com.facebook.") || pkg.startsWith("com.instagram.")
                    || pkg.equals("com.whatsapp");
        }
    }

    private static List<Tile> shortcuts() {
        List<Tile> result = new ArrayList<>();
        String[] names = SystemLinks.names();
        for (int i = 0; i < names.length; ++i) result.add(new Tile(names[i], i, null, null, null));
        return result;
    }

    private final ExecutorService scanner = Executors.newSingleThreadExecutor();
    private final AtomicBoolean scanning = new AtomicBoolean();
    private final AtomicBoolean dirty = new AtomicBoolean(true);
    private volatile List<Tile> catalog = shortcuts();
    private volatile boolean partial, resumed;
    private volatile int panelCount;
    private HostedPanels hosted; // Android UI thread only
    private int serial;
    private record Notice(String text, long until) {}
    private volatile Notice notice;
    private static final String SCENE = "com.oculus.permission.USE_SCENE";
    private boolean checkedDepth; // OpenXR thread only

    // Called only for a focused passthrough session with the depth extension.
    // Declining the prompt leaves all standard controls available.
    public boolean spatialDataAllowed() {
        if (checkSelfPermission(SCENE) == PackageManager.PERMISSION_GRANTED) return true;
        if (!checkedDepth && resumed) {
            checkedDepth = true;
            runOnUiThread(() -> {
                var prefs = getPreferences(MODE_PRIVATE);
                if (!resumed || prefs.getBoolean("askedForDepth", false)) return;
                prefs.edit().putBoolean("askedForDepth", true).apply();
                try {
                    requestPermissions(new String[]{SCENE}, 15);
                } catch (RuntimeException unavailable) {
                    notifyBoard("Room depth unavailable. Hand controls still work.");
                }
            });
        }
        return false;
    }

    @Override protected void onResume() {
        super.onResume();
        resumed = true;
        if (scanning.compareAndSet(false, true)) scanner.execute(this::scan);
    }

    @Override protected void onPause() {
        resumed = false;
        super.onPause();
    }

    @Override protected void onDestroy() {
        scanner.shutdownNow();
        if (hosted != null) closePanels();
        super.onDestroy();
    }

    // Package queries and icon loading can block. Publish only complete, sorted snapshots.
    @SuppressWarnings("deprecation")
    private void scan() {
        try {
            PackageManager pm = getPackageManager();
            List<Tile> apps = new ArrayList<>();
            HashSet<ComponentName> seen = new HashSet<>();
            boolean failed = false;
            for (String category : CATEGORIES) {
                Intent query = new Intent(Intent.ACTION_MAIN).addCategory(category);
                List<ResolveInfo> matches;
                try {
                    matches = pm.queryIntentActivities(query, 0);
                } catch (RuntimeException denied) {
                    failed = true;
                    continue;
                }
                for (ResolveInfo match : matches) {
                    if (Thread.currentThread().isInterrupted()) return;
                    ActivityInfo info = match.activityInfo;
                    if (info == null || !info.exported || !info.enabled || getPackageName().equals(info.packageName))
                        continue;
                    ComponentName key = new ComponentName(info.packageName, info.name);
                    if (!seen.add(key)) continue;
                    String name = info.packageName;
                    Bitmap icon = null;
                    try {
                        CharSequence label = match.loadLabel(pm);
                        if (!TextUtils.isEmpty(label)) name = label.toString().replace('\n', ' ').trim();
                        Drawable image = match.loadIcon(pm);
                        if (image != null) {
                            Bitmap tile = Bitmap.createBitmap(ICON, ICON, Bitmap.Config.ARGB_8888);
                            tile.setDensity(Bitmap.DENSITY_NONE);
                            image.setBounds(0, 0, ICON, ICON);
                            image.draw(new Canvas(tile));
                            icon = tile;
                        }
                    } catch (RuntimeException unavailable) {
                        // A broken icon or an app being updated should not hide the rest of the catalog.
                    }
                    apps.add(new Tile(name.isEmpty() ? info.packageName : name, -1, key, category, icon));
                }
            }
            apps.sort(Comparator.comparing(Tile::name, String.CASE_INSENSITIVE_ORDER));
            List<Tile> next = shortcuts();
            next.addAll(apps);
            partial = failed;
            catalog = next;
        } finally {
            scanning.set(false);
            dirty.set(true);
        }
    }

    private void notifyBoard(String text) {
        notice = new Notice(text, SystemClock.uptimeMillis() + 5500);
        dirty.set(true);
    }

    private void syncCount() {
        int count = hosted.count();
        if (count != panelCount) {
            panelCount = count;
            dirty.set(true);
        }
    }

    private void closePanels() {
        try {
            hosted.closeAll();
            syncCount();
            if (panelCount > 0) notifyBoard("Some panels are still open. Try Close again.");
        } catch (RuntimeException | LinkageError denied) {
            notifyBoard("Quest could not close the panels.");
        }
    }

    private void open(Tile tile, boolean inRoom) {
        if (!resumed || isFinishing() || isDestroyed()) return;
        try {
            if (tile.shortcut >= 0) {
                if (!SystemLinks.open(this, tile.shortcut)) notifyBoard("This system shortcut is unavailable.");
                return;
            }
            Intent launch = new Intent(Intent.ACTION_MAIN).addCategory(tile.category)
                    .setComponent(tile.component).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            if (!inRoom || tile.immersive()) {
                startActivity(launch.addFlags(Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED));
                return;
            }
            if (hosted == null) {
                hosted = new HostedPanels(this);
                hosted.setOnCountChanged(this::syncCount);
            }
            if (hosted.count() >= 2) {
                notifyBoard("Both slots are in use. Close panels or choose Quest.");
                return;
            }
            launch.addFlags(Intent.FLAG_ACTIVITY_MULTIPLE_TASK);
            PendingIntent panel = PendingIntent.getActivity(this, ++serial, launch,
                    PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_ONE_SHOT);
            hosted.open(panel, ok -> {
                syncCount();
                notifyBoard(ok ? "Panel added. Quest controls its placement."
                        : "Room could not open this panel. Try Quest.");
            });
            syncCount();
        } catch (RuntimeException | LinkageError denied) {
            notifyBoard(inRoom && tile.shortcut < 0 && !tile.immersive()
                    ? "Hosting unavailable. Try Quest." : "Quest could not launch this app.");
        }
    }

    private final Bitmap flat = Bitmap.createBitmap(1280, 720, Bitmap.Config.ARGB_8888);
    private final Canvas flatCanvas = new Canvas(flat);
    private Bitmap board = flat, stereo;
    private Canvas canvas = flatCanvas, stereoCanvas;

    // Keep layout and hit coordinates in logical pixels, rasterize text at 2x.
    private void selectCanvas(boolean orbit) {
        if (orbit && stereo == null) {
            stereo = Bitmap.createBitmap(2560, 1440, Bitmap.Config.ARGB_8888);
            stereoCanvas = new Canvas(stereo);
            stereoCanvas.scale(2, 2);
        }
        board = orbit ? stereo : flat;
        canvas = orbit ? stereoCanvas : flatCanvas;
    }
    private final TextPaint paint = new TextPaint(Paint.ANTI_ALIAS_FLAG);
    private final List<Target> targets = new ArrayList<>();
    private int filter, page;
    private boolean hostPanels;
    // Wire order matches Sensitivity::Key. Named keys keep saved values
    // independent of the order in which the controls appear.
    private record Setting(String key, String title, String hint) {}
    private static final Setting[] SETTINGS = {
            new Setting("smoothing", "Aim smoothing", "Higher steadies the ring. Lower follows faster."),
            new Setting("tap", "Index tap", "Higher needs less finger curl or wrist dip."),
            new Setting("wipe", "Wipe down", "Higher closes the panel with a shorter stroke."),
            new Setting("reachMove", "Move", "How far a grabbed window travels with your hand."),
            new Setting("reachTilt", "Tilt", "Turn the face up, down, left or right."),
            new Setting("reachRoll", "Roll", "Twist your wrist to spin the window in place."),
            new Setting("swipeTurn", "Two-finger swipe", "How far a sideways or vertical swipe turns it."),
            new Setting("palmMove", "Move", "Distance covered while holding a fist."),
            new Setting("palmTurn", "Turn", "Tilt and roll from the same wrist movement."),
            new Setting("pinchMove", "Move", "Distance covered by dragging with one hand."),
            new Setting("pinchSize", "Resize", "Change size by separating your hands."),
            new Setting("pinchTilt", "Edge tilt", "Turn the window by pulling on a side."),
            new Setting("pinchRoll", "Corner roll", "Spin the window by pulling on a corner.")
    };
    private static final String[] TABS = {"Point & tap", "Reach", "Palm", "Pinch"};
    private static final int[] FIRST = {0, 3, 7, 9, SETTINGS.length};
    private final int[] levels = new int[SETTINGS.length];
    private boolean loadedLevels;
    private int tuningTab, testTaps;

    // Called on the OpenXR thread at startup and after an adjustment.
    public int[] handSensitivity() {
        if (!loadedLevels) {
            var prefs = getPreferences(MODE_PRIVATE);
            for (int i = 0; i < SETTINGS.length; ++i) {
                int value = prefs.getInt("sensitivity." + SETTINGS[i].key, 100);
                levels[i] = value >= 50 && value <= 200 && value % 10 == 0 ? value : 100;
            }
            loadedLevels = true;
        }
        return levels.clone();
    }

    private int adjust(int index, int delta) {
        var editor = getPreferences(MODE_PRIVATE).edit();
        for (int i = FIRST[tuningTab]; i < FIRST[tuningTab + 1]; ++i) {
            if (index >= 0 && i != index) continue;
            int value = index < 0 ? 100 : Math.max(50, Math.min(200, levels[i] + delta));
            if (value == levels[i]) continue;
            levels[i] = value;
            editor.putInt("sensitivity." + SETTINGS[i].key, value);
        }
        editor.apply();
        return 13;
    }
    private long minute = -1, expires, nextLaunch;
    private record Target(int x, int y, int width, int height, int radius, IntSupplier action) {
        boolean contains(int px, int py) {
            int dx = Math.max(0, Math.max(x + radius - px, px - (x + width - radius)));
            int dy = Math.max(0, Math.max(y + radius - py, py - (y + height - radius)));
            return dx * dx + dy * dy <= radius * radius;
        }
    }

    /** Called at low frequency from OpenXR. The board remains resident between changes. */
    public boolean boardChanged() {
        return dirty.get() || minute != System.currentTimeMillis() / 60_000
                || (expires != 0 && SystemClock.uptimeMillis() >= expires);
    }

    /** Hit test exactly the last painted page, even if an app was just installed or removed. */
    public int selectTile(int x, int y) {
        if (x < 0 || y < 0 || x >= 1280 || y >= 720) return 0;
        for (Target t : targets) if (t.contains(x, y)) return t.action.getAsInt();
        return 0; // Header and gutters remain grab surfaces.
    }

    private boolean relay() { return getPackageName().endsWith(".relay"); }

    /** Replace the shared image on loss. Keep the launcher targets untouched. */
    public void drawRelayStatus(ByteBuffer pixels, int state) {
        selectCanvas(false);
        boolean idle = state == 1;
        int accent = idle ? MINT : SOFT;
        int dark = idle ? NAVY : 0xff222a33;
        canvas.drawColor(Color.TRANSPARENT, PorterDuff.Mode.CLEAR);
        box(0, 0, 1280, 720, 0, dark);
        box(54, 46, 234, 58, 29, idle ? SEA : 0xff36414d);
        box(77, 67, 16, 16, 8, accent);
        text("View only", 184, 75, 26, accent, 160);
        text("Relay", 1147, 75, 32, SOFT, 146);
        stroke(accent, 9);
        canvas.drawRoundRect(543, 168, 694, 265, 13, 13, paint);
        line(618, 265, 618, 293);
        line(582, 293, 655, 293);
        box(638, 198, 104, 85, 16, dark);
        stroke(accent, 8);
        canvas.drawRoundRect(652, 211, 738, 274, 12, 12, paint);
        String title = switch (state) {
            case 1 -> "Ready for one window";
            case 2 -> "Desktop disconnected";
            case 3 -> "Sharing paused";
            case 4 -> "Sharing stopped";
            default -> "Receiver unavailable";
        };
        String hint = switch (state) {
            case 1 -> "On your PC, run this from the extracted Relay folder";
            case 2 -> "This panel will close in 15 seconds. To reconnect, run";
            case 3 -> "Choose Resume, then start a new share on your PC.";
            case 4 -> "Bring Relay back into focus to start a new session.";
            default -> "Close the receiver and reopen it to try again.";
        };
        text(title, 640, 374, 54, PAPER, 1130);
        text(hint, 640, 452, 30, SOFT, 1150);
        if (state == 1 || state == 2) {
            box(314, 506, 652, 84, 23, idle ? SEA : 0xff36414d);
            text("./share-window --window", 640, 548, 37, accent, 610);
        }
        text("Your mouse and keyboard stay on the PC", 640, 655, 25, SOFT, 1112);
        pixels.rewind();
        board.copyPixelsToBuffer(pixels);
        pixels.rewind();
    }

    /** ARGB_8888 copy on arm64 yields little-endian, premultiplied RGBA bytes. */
    public void drawBoard(ByteBuffer pixels, boolean roomVisible, boolean movieVisible, boolean follow) {
        paintBoard(pixels, roomVisible, movieVisible, follow, false, 0, 0);
    }

    /** Return the models for this exact atlas, four bits per slot, low slot first. */
    public int drawOrbit(ByteBuffer pixels, boolean roomVisible, boolean movieVisible, boolean follow, int mode, int aim) {
        return paintBoard(pixels, roomVisible, movieVisible, follow, true, mode, aim);
    }

    private int paintBoard(ByteBuffer pixels, boolean roomVisible, boolean movieVisible, boolean follow,
                           boolean orbit, int mode, int aim) {
        selectCanvas(orbit);
        dirty.set(false);
        minute = System.currentTimeMillis() / 60_000;
        targets.clear();
        canvas.drawColor(Color.TRANSPARENT, PorterDuff.Mode.CLEAR);
        if (orbit && aim == 8) {
            expires = 0;
            tuning(mode);
            pixels.rewind();
            board.copyPixelsToBuffer(pixels);
            pixels.rewind();
            return -5 + tuningTab; // Reserved layouts without any app slots.
        }
        if (orbit && aim == 7) {
            expires = 0;
            box(260, 204, 760, 312, 44, SLATE);
            box(264, 208, 752, 304, 40, NAVY);
            text("Wanna exit?", 640, 275, 52, PAPER, 676);
            text("Return to Quest Home", 640, 333, 27, SOFT, 676);
            box(302, 376, 326, 100, 26, MINT);
            text("Stay", 465, 426, 34, NAVY, 278);
            box(652, 376, 326, 100, 26, 0xff402a2b);
            text(relay() ? "Exit Relay" : "Exit Orbit", 815, 426, 34, CORAL, 278);
            targets.add(new Target(302, 376, 326, 100, 26, () -> 10));
            targets.add(new Target(652, 376, 326, 100, 26, () -> 4));
            pixels.rewind();
            board.copyPixelsToBuffer(pixels);
            pixels.rewind();
            return -1; // Reserved modal layout in OrbitScene.
        }
        if (orbit) {
            box(8, 4, 1264, 183, 34, NAVY);
            box(8, 527, 1264, 185, 34, NAVY);
        } else box(0, 0, 1280, 720, 42, NAVY);
        header(roomVisible, follow, orbit, mode, aim);
        List<Tile> all = catalog;
        List<Tile> shown = new ArrayList<>();
        int[] counts = new int[FILTERS.length];
        for (Tile tile : all) {
            for (int tab = 0; tab < counts.length; tab++) if (tile.matches(tab)) counts[tab]++;
            if (tile.matches(filter)) shown.add(tile);
        }
        int pages = Math.max(1, (shown.size() + PAGE_SIZE - 1) / PAGE_SIZE);
        page = Math.min(page, pages - 1);
        navigation(counts, pages);
        if (shown.isEmpty()) {
            if (orbit) box(114, 310, 1052, 80, 36, NAVY);
            text(scanning.get() ? "Finding apps…" : "No apps visible in this category",
                    640, 350, 32, SOFT, 1080);
        }
        int layout = 0;
        for (int i = 0; i < PAGE_SIZE && page * PAGE_SIZE + i < shown.size(); i++) {
            Tile app = shown.get(page * PAGE_SIZE + i);
            int kind = app.shortcut >= 0 ? app.shortcut : app.immersive() ? 9 : 8;
            layout |= (kind + 1) << (4 * i);
            tile(app, 40 + i % 4 * 304, 188 + i / 4 * 170, orbit);
        }
        footer(movieVisible, orbit, mode, aim);
        pixels.rewind();
        board.copyPixelsToBuffer(pixels);
        pixels.rewind();
        return layout;
    }

    private static final int NAVY = 0xff0d1726, SLATE = 0xff1d3046, SEA = 0xff15353f;
    private static final int PAPER = 0xfff0f7ff, SOFT = 0xffb3c9df, MINT = 0xff58e5c1;
    private static final int LILAC = 0xffb5c2ff, CORAL = 0xffff997f;

    private void box(int x, int y, int w, int h, int r, int color) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(color);
        canvas.drawRoundRect(x, y, x + w, y + h, r, r, paint);
    }

    private void text(String label, int x, int y, int size, int color, int width) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(color);
        paint.setTypeface(Typeface.DEFAULT_BOLD);
        paint.setTextAlign(Paint.Align.CENTER);
        paint.setTextSize(size);
        float measured = paint.measureText(label);
        if (measured > width) paint.setTextSize(Math.max(19, size * width / measured));
        String value = TextUtils.ellipsize(label, paint, width, TextUtils.TruncateAt.END).toString();
        canvas.drawText(value, x, y - (paint.ascent() + paint.descent()) / 2, paint);
    }

    private void stroke(int color, int width) {
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setStrokeWidth(width);
        paint.setColor(color);
    }

    private void line(int x, int y, int u, int v) { canvas.drawLine(x, y, u, v, paint); }

    private void caption(String label, int x, int y, int size, int color) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(color);
        paint.setTextAlign(Paint.Align.LEFT);
        paint.setTypeface(color == PAPER ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
        paint.setTextSize(size);
        canvas.drawText(label, x, y - (paint.ascent() + paint.descent()) / 2, paint);
    }

    private void sliders(int x, int y) {
        stroke(MINT, 4);
        for (int i = -1; i <= 1; ++i) {
            int cy = y + 13 * i, cx = x + (i == 0 ? 8 : -8);
            line(x - 20, cy, cx - 5, cy);
            line(cx + 5, cy, x + 20, cy);
            canvas.drawCircle(cx, cy, 5, paint);
        }
    }

    private void tuning(int mode) {
        if (!loadedLevels) handSensitivity();
        box(8, 4, 1264, 708, 34, NAVY);
        sliders(75, 59);
        caption("Hand sensitivity", 124, 58, 36, PAPER);
        caption("Saved on this headset", 494, 59, 23, MINT);
        box(786, 20, 218, 78, 22, SLATE);
        text("Reset tab", 895, 59, 26, PAPER, 182);
        targets.add(new Target(786, 20, 218, 78, 22, () -> adjust(-1, 0)));
        box(1020, 20, 220, 78, 22, MINT);
        text("Done", 1130, 59, 28, NAVY, 180);
        targets.add(new Target(1020, 20, 220, 78, 22, () -> 12));
        for (int i = 0; i < TABS.length; ++i) {
            int tab = i, x = 40 + 304 * i;
            boolean selected = i == tuningTab;
            box(x, 124, 288, 78, 20, selected ? PAPER : SLATE);
            text(TABS[i], x + 144, 163, 28, selected ? NAVY : SOFT, 250);
            targets.add(new Target(x, 124, 288, 78, 20, () -> {
                tuningTab = tab;
                return 1;
            }));
        }
        for (int i = FIRST[tuningTab]; i < FIRST[tuningTab + 1]; ++i) {
            int key = i, y = 268 + 116 * (i - FIRST[tuningTab]);
            int percent = levels[i];
            box(40, y - 51, 1200, 102, 22, SLATE);
            caption(SETTINGS[i].title, 68, y - 18, 30, PAPER);
            caption(SETTINGS[i].hint, 68, y + 19, 23, SOFT);
            text(percent + "%", 952, y - 10, 34, percent == 100 ? PAPER : MINT, 212);
            box(842, y + 21, 220, 8, 4, 0xff4b637e);
            int marker = 842 + (percent - 50) * 220 / 150;
            if (marker > 842) box(842, y + 21, marker - 842, 8, 4, MINT);
            box(913, y + 16, 4, 18, 2, PAPER);
            box(marker - 7, y + 18, 14, 14, 7, MINT);
            for (int sign : new int[]{-1, 1}) {
                int x = 952 + 216 * sign;
                boolean limit = percent == (sign < 0 ? 50 : 200);
                box(x - 60, y - 41, 120, 82, 19, limit ? NAVY : 0xff324d65);
                stroke(limit ? 0xff647c91 : MINT, 6);
                line(x - 15, y, x + 15, y);
                if (sign > 0) line(x, y - 15, x, y + 15);
                targets.add(new Target(x - 60, y - 41, 120, 82, 19, () -> adjust(key, sign * 10)));
            }
        }
        if (tuningTab == 0) {
            box(40, 565, 1200, 102, 22, SEA);
            text("Test tap    ·    " + testTaps, 640, 616, 32, MINT, 1080);
            targets.add(new Target(40, 565, 1200, 102, 22, () -> { ++testTaps; return 1; }));
        } else if (tuningTab == 2) {
            text("In Palm mode, face your palm toward a window.", 640, 516, 29, PAPER, 1110);
            text("Close your hand to move it. Open your hand to release.", 640, 565, 26, SOFT, 1110);
        }
        String active = mode == 1 ? "Reach" : mode == 2 ? "Palm" : "Pinch";
        text("Active mode · " + active + "       /       100% is the default", 640, 689, 21, SOFT, 1120);
    }

    private void header(boolean roomVisible, boolean follow, boolean orbit, int mode, int aim) {
        // AimDisplay in alignment.hpp. The target is at (640,55) in the flat header.
        if (aim >= 1 && aim <= 4) {
            String hand = (aim == 1 || aim == 3) ? "Left hand" : "Right hand";
            String pose = aim <= 2 ? "Aim as for a button" : mode == 2 ? "Face palm here" : "Point here";
            text(hand + "   ·   " + pose, 320, 55, 30, PAPER, 540);
            stroke(MINT, 5);
            canvas.drawCircle(640, 55, 31, paint);
            box(634, 49, 12, 12, 6, PAPER);
            text("Hold steady for one second", 962, 55, 30, MINT, 537);
            return;
        }
        stroke(MINT, 5);
        canvas.drawRoundRect(44, 44, 90, 81, 8, 8, paint);
        box(61, 29, 49, 39, 8, MINT);
        if (orbit && !relay()) {
            text("Orbit", 185, 39, 36, PAPER, 135);
            text(BuildConfig.VERSION_NAME, 185, 76, 25, MINT, 135);
        } else text(relay() ? "Relay" : "Room", 185, 55, 42, PAPER, 135);
        box(272, 22, 176, 66, 22, follow ? MINT : SLATE);
        text(follow ? "Follow on" : "Follow off", 360, 55, 23, follow ? NAVY : PAPER, 154);
        targets.add(new Target(272, 22, 176, 66, 22, () -> 5));
        if (mode == 0) {
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 2; j++) box(495 + i * 14, 44 + j * 14, 8, 8, 4, SOFT);
            text("Grab here to move", 658, 55, 23, SOFT, 230);
        } else {
            box(462, 22, 174, 66, 22, SLATE);
            box(648, 22, 174, 66, 22, SLATE);
            text("Align cursor", 549, 55, 23, PAPER, 150);
            text(mode == 1 ? "Align finger" : "Align palm", 735, 55, 23, PAPER, 150);
            targets.add(new Target(462, 22, 174, 66, 22, () -> 8));
            targets.add(new Target(648, 22, 174, 66, 22, () -> 9));
        }
        int color = roomVisible ? MINT : CORAL;
        box(838, 29, 250, 52, 26, roomVisible ? SEA : 0xff402a2b);
        box(855, 48, 14, 14, 7, color);
        text(roomVisible ? "Passthrough on" : "Passthrough off", 976, 55, 22, color, 197);
        if (orbit) {
            targets.add(new Target(838, 29, 250, 52, 26, () -> 7));
            box(1100, 22, 140, 66, 22, mode != 0 ? MINT : SLATE);
            text(mode == 1 ? "Reach" : mode == 2 ? "Palm" : "Pinch",
                    1170, 55, 25, mode != 0 ? NAVY : PAPER, 120);
            targets.add(new Target(1100, 22, 140, 66, 22, () -> 6));
        } else text(LocalTime.now().format(DateTimeFormatter.ofPattern("HH:mm")), 1173, 55, 36, PAPER, 134);
    }

    private void navigation(int[] counts, int pages) {
        int left = 40;
        for (int i = 0; i < FILTERS.length; i++) {
            int w = switch (i) { case 0 -> 179; case 1 -> 148; case 2 -> 164; default -> 125; };
            box(left, 110, w, 66, 20, filter == i ? PAPER : SLATE);
            text(FILTERS[i] + "  " + counts[i], left + w / 2, 143, 23,
                    filter == i ? NAVY : SOFT, w - 24);
            int next = i;
            targets.add(new Target(left, 110, w, 66, 20, () -> {
                filter = next;
                page = 0;
                notice = null;
                return 1;
            }));
            left += w + 12;
        }
        int count = panelCount;
        if (count > 0) {
            box(718, 110, 198, 66, 20, 0xff402a2b);
            text("Close panels  " + count, 817, 143, 22, CORAL, 180);
            targets.add(new Target(718, 110, 198, 66, 20, () -> {
                runOnUiThread(this::closePanels);
                return 1;
            }));
        }
        text((page + 1) + " / " + pages, 1087, 143, 25, PAPER, 116);
        for (int sign : new int[]{-1, 1}) {
            int x = sign < 0 ? 978 : 1196;
            int next = page + sign;
            boolean enabled = next >= 0 && next < pages;
            box(x - 44, 110, 88, 66, 20, SLATE);
            stroke(enabled ? MINT : 0xff65788d, 5);
            line(x - sign * 6, 131, x + sign * 6, 143);
            line(x - sign * 6, 155, x + sign * 6, 143);
            targets.add(new Target(x - 44, 110, 88, 66, 20, () -> {
                if (enabled) page = next;
                return 1;
            }));
        }
    }

    private void tile(Tile app, int x, int y, boolean orbit) {
        boolean system = app.shortcut >= 0;
        if (orbit) {
            box(x + 17, y + 104, 254, 40, 20, NAVY);
        } else {
            box(x, y, 288, 154, 22, system ? SEA : SLATE);
            String kind = system ? "System" : app.immersive() ? "XR" : "Panel";
            text(kind, x + 238, y + 24, 18, system ? MINT : app.immersive() ? LILAC : SOFT, 76);
        }
        if (system) {
            if (!orbit) systemIcon(app.shortcut, x + 144, y + 58);
        } else if (app.icon != null) canvas.drawBitmap(app.icon, x + 104, y + 18, null);
        else text(app.name.substring(0, app.name.offsetByCodePoints(0, 1)), x + 144, y + 58, 52, MINT, 88);
        String title = app.shortcut == 0 ? (orbit ? "Browser · Project" : app.name + " · Project site") : app.name;
        text(title, x + 144, y + 124, orbit ? 28 : 26, PAPER, orbit ? 230 : 264);
        targets.add(new Target(x, y, 288, 154, 22, () -> {
            long now = SystemClock.uptimeMillis();
            if (now < nextLaunch) return 1;
            nextLaunch = now + 650;
            boolean external = system || app.immersive() || !hostPanels;
            notifyBoard((external ? "Opening " : "Requesting panel for ") + app.name + "…");
            runOnUiThread(() -> open(app, !external));
            return 1;
        }));
    }

    private void footer(boolean movieVisible, boolean orbit, int mode, int aim) {
        int row = orbit ? 563 : 548;
        text("Panels via", 116, row, 22, SOFT, 152);
        for (int i = 0; i < 2; i++) {
            boolean room = i == 1;
            int x = 201 + i * 130;
            box(x, row - 27, 120, 54, 18, room == hostPanels ? MINT : SLATE);
            text(room ? "Room" : "Quest", x + 60, row, 22, room == hostPanels ? NAVY : PAPER, 105);
            targets.add(new Target(x, row - 27, 120, 54, 18, () -> {
                hostPanels = room;
                notice = null;
                return 1;
            }));
        }
        Notice n = notice;
        expires = n != null && n.until > SystemClock.uptimeMillis() ? n.until : 0;
        String hint = scanning.get() ? "Finding apps…" : partial ? "Quest limited the app list."
                : filter == 1 ? "System shortcuts and apps grouped by package name."
                : hostPanels ? "Room can request up to two hosted panels." : "Meta controls Quest windows. Room can’t save their positions.";
        if (relay()) hint = movieVisible ? "Hide the window to end sharing." : "Open the receiver before sharing a window.";
        if (mode == 2) hint = "Face palm toward panel, close and twist.";
        if (mode == 1) hint = "Point to tap · Reach with an open hand to grab";
        if (aim > 0) {
            hint = switch (aim) {
                case 5 -> "Aim aligned. Recenter clears alignment.";
                case 6 -> "Alignment timed out. Your previous aim is unchanged.";
                default -> "Aim at the dot above. Keep your hand still.";
            };
        }
        boolean showNotice = expires != 0 && aim == 0;
        text(showNotice ? n.text : hint, orbit ? 746 : 855, row, 23, showNotice ? PAPER : SOFT, orbit ? 554 : 746);
        if (orbit) {
            box(1040, 536, 200, 54, 18, SEA);
            sliders(1086, 563);
            text("Tune", 1163, 563, 25, MINT, 110);
            targets.add(new Target(1040, 536, 200, 54, 18, () -> {
                tuningTab = mode == 0 ? 3 : mode;
                testTaps = 0;
                return 11;
            }));
        }

        int dy = orbit ? 14 : 0;
        box(40, 584 + dy, 440, 96, 24, MINT);
        String mediaAction = movieVisible ? "Hide Motion" : "Show Motion";
        if (relay()) mediaAction = movieVisible ? "Hide window" : "Receive window";
        text(mediaAction, 294, 632 + dy, 30, NAVY, 277);
        stroke(NAVY, 4);
        canvas.drawRoundRect(102, 614 + dy, 156, 650 + dy, 6, 6, paint);
        if (relay()) {
            line(129, 650 + dy, 129, 660 + dy);
            line(113, 660 + dy, 145, 660 + dy);
        } else {
            line(126, 625 + dy, 136, 632 + dy);
            line(126, 639 + dy, 136, 632 + dy);
            line(126, 625 + dy, 126, 639 + dy);
        }

        box(496, 584 + dy, 408, 96, 24, SLATE);
        text("Recenter", 728, 632 + dy, 30, PAPER, 238);
        stroke(PAPER, 4);
        canvas.drawCircle(608, 632 + dy, 16, paint);
        line(584, 632 + dy, 597, 632 + dy); line(619, 632 + dy, 632, 632 + dy);
        line(608, 608 + dy, 608, 621 + dy); line(608, 643 + dy, 608, 656 + dy);

        box(920, 584 + dy, 320, 96, 24, 0xff402a2b);
        text(relay() ? "Exit Relay" : orbit ? "Exit Orbit" : "Exit Room", 1105, 632 + dy, 30, CORAL, 199);
        stroke(CORAL, 5);
        line(966, 620 + dy, 990, 644 + dy); line(966, 644 + dy, 990, 620 + dy);
        targets.add(new Target(40, 584 + dy, 440, 96, 24, () -> 2));
        targets.add(new Target(496, 584 + dy, 408, 96, 24, () -> 3));
        targets.add(new Target(920, 584 + dy, 320, 96, 24, () -> 4));
    }

    private void systemIcon(int id, int x, int y) {
        int base = canvas.save();
        canvas.translate(x, y);
        stroke(MINT, 4);
        switch (id) {
            case 0 -> { // Browser
                canvas.drawCircle(0, 0, 31, paint);
                canvas.drawOval(-13, -31, 13, 31, paint);
                line(-28, -10, 28, -10);
                line(-28, 10, 28, 10);
            }
            case 1 -> { // Files
                canvas.drawRoundRect(-32, -15, 32, 24, 6, 6, paint);
                line(-32, -12, -32, -24); line(-32, -24, -10, -24); line(-10, -24, 0, -15);
            }
            case 2 -> { // Settings
                for (int i = -1; i <= 1; i++) {
                    int cy = i * 21, cx = i == 0 ? 13 : -13;
                    line(-30, cy, cx - 8, cy); line(cx + 8, cy, 30, cy);
                    canvas.drawCircle(cx, cy, 7, paint);
                }
            }
            case 3 -> { // Store
                canvas.drawRoundRect(-27, -15, 27, 29, 6, 6, paint);
                canvas.drawArc(-12, -30, 12, 0, 180, 180, false, paint);
                line(-12, -15, -12, -8); line(12, -15, 12, -8);
            }
            case 4 -> { // Hand tracking
                for (int i = 0; i < 4; i++) {
                    int finger = -17 + i * 11;
                    int top = -34 + Math.abs(1 - i) * 8;
                    line(finger, -6, finger, top + 5);
                    canvas.drawArc(finger, top, finger + 11, top + 10, 180, 180, false, paint);
                    line(finger + 11, -6, finger + 11, top + 5);
                }
                line(-17, -6, -17, 7); line(-17, 7, -29, -4); line(-29, -4, -35, 3);
                line(-35, 3, -12, 29); line(-12, 29, 16, 29);
                line(16, 29, 27, 11); line(27, 11, 27, -6);
            }
            case 5 -> { // Downloads
                line(0, -30, 0, 10); line(-15, -4, 0, 11); line(15, -4, 0, 11);
                line(-28, 12, -28, 26); line(-28, 26, 28, 26); line(28, 26, 28, 12);
            }
            case 6 -> { // Media
                canvas.drawRoundRect(-31, -25, 31, 25, 6, 6, paint);
                canvas.drawCircle(13, -10, 5, paint);
                line(-29, 14, -12, -4); line(-12, -4, 2, 11);
                line(2, 11, 10, 4); line(10, 4, 29, 23);
            }
            default -> { // Report a bug
                canvas.drawRoundRect(-18, -21, 18, 27, 15, 15, paint);
                for (int side : new int[]{-1, 1}) {
                    line(side * 9, -20, side * 16, -29);
                    for (int i = -1; i <= 1; i++)
                        line(side * 19, 3 + i * 11, side * 30, 3 + i * 18);
                }
                line(-16, -4, 16, -4); line(0, -4, 0, 24);
            }
        }
        canvas.restoreToCount(base);
    }
}
