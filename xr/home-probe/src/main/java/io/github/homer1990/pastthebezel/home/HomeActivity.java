// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.home;

import android.app.Activity;
import android.content.pm.PackageManager;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

import static android.view.ViewGroup.LayoutParams.MATCH_PARENT;
import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;

/** Home controls with an embedded surface test and an independent activity test. */
public final class HomeActivity extends Activity {
    interface Windows {
        void place(Trial trial);
        void clear();
    }
    interface Results { void show(int slot, String status, boolean accepted); }

    private static final String TAG = "PtbHome";
    private static final String PERMISSION = "horizonos.permission.MANAGE_APP_VOLUMETRIC_WINDOWS";
    private static final int NAVY = 0xff0d1726, TILE = 0xff192b40, BUTTON = 0xff263d55;
    private static final int PAPER = 0xffebf4f9, MUTED = 0xffb4c9d9, MINT = 0xff58e5c1, CORAL = 0xffff896f;
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final Button[] axes = new Button[4], modes = new Button[3], singles = new Button[3];
    private final TextView[] results = new TextView[3];
    private final Trial[] trials = new Trial[3];
    private TextView platform, summary, full, operation, baseline;
    private Button reverse, run, clear, details, refresh, surfaceButton, activityButton, check, angles;
    private ProbeReport report;
    private Trial.Axis axis = Trial.Axis.ROLL;
    private Trial.Mode mode = Trial.Mode.ANCHORS;
    private Trial.Content content = Trial.Content.SURFACE;
    private Windows windows;
    private boolean reversed, closing, checking;
    private int generation;
    private int lastSelection = -1;

    private static native String inspectRuntime(Activity activity);

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        report = new ProbeReport(this);
        report.line("Home Check 0.7 / Android API " + android.os.Build.VERSION.SDK_INT);
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(NAVY);
        LinearLayout root = column();
        root.setPadding(dp(24), dp(20), dp(24), dp(24));
        scroll.addView(root, MATCH_PARENT, WRAP_CONTENT);

        LinearLayout head = row();
        add(root, head, 0);
        head.addView(label("Home Check", 28, PAPER, true), weight(WRAP_CONTENT, 0));
        head.addView(label("PAST THE BEZEL   /   0.7", 14, MINT, true));
        platform = label("Checking Horizon OS…", 16, MUTED, false);
        add(root, platform, 4);
        baseline = label("Checking one upright card…", 17, PAPER, true);
        baseline.setTextIsSelectable(true);
        add(root, baseline, 10);
        LinearLayout options = row();
        add(root, options, 12);
        surfaceButton = action("Surface", v -> { content = Trial.Content.SURFACE; changed(); });
        activityButton = action("Activity", v -> { content = Trial.Content.ACTIVITY; changed(); });
        check = action("Check one", v -> checkOne(Trial.Content.SURFACE));
        angles = action("Test angles", v -> {
            mode = Trial.Mode.POSE;
            axis = Trial.Axis.ROLL;
            reversed = false;
            updateControls();
            place(-1);
        });
        style(angles, true);
        options.addView(surfaceButton, weight(dp(50), 0));
        options.addView(activityButton, weight(dp(50), 1));
        options.addView(check, weight(dp(50), 2));
        options.addView(angles, weight(dp(50), 3));

        String[] rotations = {"Roll Z", "Tilt X", "Tilt Y", "All 0°"};
        LinearLayout axisRow = row();
        add(root, axisRow, 16);
        for (int i = 0; i < axes.length; ++i) {
            final int index = i;
            axes[i] = action(rotations[i], v -> {
                axis = Trial.Axis.values()[index];
                changed();
            });
            axisRow.addView(axes[i], weight(dp(50), i));
        }
        String[] layouts = {"Pose only", "Pose + anchors", "Anchors only"};
        LinearLayout modeRow = row();
        add(root, modeRow, 8);
        for (int i = 0; i < modes.length; ++i) {
            final int index = i;
            modes[i] = action(layouts[i], v -> {
                mode = Trial.Mode.values()[index];
                changed();
            });
            modeRow.addView(modes[i], weight(dp(48), i));
        }

        LinearLayout commands = row();
        add(root, commands, 16);
        run = action("Place three", v -> place(-1));
        reverse = action("Reverse angles", v -> {
            reversed = !reversed;
            place(lastSelection);
        });
        clear = action("Clear", v -> {
            reset();
            lastSelection = -1;
            operation.setText("Choose Place three or tap a single card.");
        });
        style(run, true);
        commands.addView(run, weight(dp(54), 0));
        commands.addView(reverse, weight(dp(54), 1));
        commands.addView(clear, weight(dp(54), 2));
        operation = label("", 16, MUTED, false);
        add(root, operation, 12);
        LinearLayout slots = row();
        slots.setGravity(Gravity.TOP);
        add(root, slots, 10);
        for (int i = 0; i < 3; ++i) {
            final int index = i;
            LinearLayout box = column();
            box.setBackground(tile(TILE));
            box.setPadding(dp(12), dp(12), dp(12), dp(14));
            slots.addView(box, weight(WRAP_CONTENT, i));
            singles[i] = action("", v -> place(index));
            box.addView(singles[i], MATCH_PARENT, dp(48));
            results[i] = label("", 16, MUTED, true);
            results[i].setGravity(Gravity.CENTER);
            add(box, results[i], 10);
        }
        add(root, label("Created means Home accepted a window. Compare the borders before and after Reverse angles. "
                + "Tap any card button to try it alone.", 15, MUTED, false), 10);

        LinearLayout diag = row();
        add(root, diag, 20);
        diag.addView(label("OpenXR", 21, PAPER, true), weight(WRAP_CONTENT, 0));
        refresh = action("Scan again", v -> scan());
        details = action("Show list", v -> {
            boolean show = full.getVisibility() != View.VISIBLE;
            full.setVisibility(show ? View.VISIBLE : View.GONE);
            details.setText(show ? "Hide list" : "Show list");
        });
        diag.addView(refresh, dp(136), dp(48));
        diag.addView(details, dp(136), dp(48));
        summary = label("", 16, MINT, true);
        add(root, summary, 5);
        full = label("", 14, MUTED, false);
        full.setTypeface(Typeface.MONOSPACE);
        full.setTextIsSelectable(true);
        full.setVisibility(View.GONE);
        add(root, full, 10);
        setContentView(scroll);
        updateControls();
        reset();
        scan();
        root.post(this::initialize);
    }

    private void initialize() {
        if (closing) return;
        String version = "Unavailable";
        String permission = checkSelfPermission(PERMISSION) == PackageManager.PERMISSION_GRANTED
                ? "granted" : "not granted";
        try {
            int api = HomeWindows.version();
            version = Integer.toString(api);
            if (api < 207) throw new IllegalStateException("Home windows need Meta OS API 207 or later");
            windows = new HomeWindows(this, this::result);
            checkOne(Trial.Content.SURFACE);
        } catch (RuntimeException | LinkageError error) {
            baseline.setText("Window test unavailable · " + explain(error));
            baseline.setTextColor(CORAL);
            report.line(baseline.getText().toString());
            Log.w(TAG, baseline.getText().toString(), error);
        }
        String line = "Meta OS API " + version + "   /   App window permission " + permission;
        platform.setText(line);
        report.line(line);
        Log.i(TAG, line);
        updateControls();
    }

    private void checkOne(Trial.Content source) {
        content = source;
        mode = Trial.Mode.ANCHORS;
        if (source == Trial.Content.SURFACE) {
            baseline.setText("Checking one upright surface to the right…");
            baseline.setTextColor(PAPER);
        }
        updateControls();
        place(2);
        checking = true;
    }

    private void changed() {
        lastSelection = -1;
        updateControls();
        if (windows != null) {
            reset();
            operation.setText("Choose Place three or tap a single card.");
        }
    }

    private void updateControls() {
        boolean enabled = windows != null;
        style(surfaceButton, content == Trial.Content.SURFACE);
        style(activityButton, content == Trial.Content.ACTIVITY);
        surfaceButton.setEnabled(enabled);
        activityButton.setEnabled(enabled);
        check.setEnabled(enabled);
        angles.setEnabled(enabled);
        for (int i = 0; i < axes.length; ++i) {
            style(axes[i], axis.ordinal() == i);
            axes[i].setEnabled(enabled && mode != Trial.Mode.ANCHORS);
        }
        for (int i = 0; i < modes.length; ++i) {
            style(modes[i], mode.ordinal() == i);
            modes[i].setEnabled(enabled);
        }
        reverse.setEnabled(enabled && mode != Trial.Mode.ANCHORS && axis != Trial.Axis.LEVEL);
        reverse.setAlpha(reverse.isEnabled() ? 1f : 0.45f);
        run.setEnabled(enabled);
        clear.setEnabled(enabled);
        for (Button button : singles) button.setEnabled(enabled);
    }

    private void reset() {
        if (checking) baseline.setText("Check interrupted. Tap Check one to retry.");
        checking = false;
        ++generation;
        if (windows != null) windows.clear();
        for (int i = 0; i < 3; ++i) {
            trials[i] = new Trial(axis, mode, reversed, i, content);
            singles[i].setText("Card " + (i + 1) + "   " + trials[i].label());
            results[i].setText("Idle");
            results[i].setTextColor(MUTED);
        }
    }

    private void place(int only) {
        if (windows == null || closing) return;
        reset();
        lastSelection = only;
        final int request = generation;
        operation.setText(only < 0 ? "Three independent windows"
                                   : "Single window   /   Card " + (only + 1));
        // Give the compositor a chance to release slots from a previous test.
        operation.postDelayed(() -> {
            if (closing || generation != request) return;
            for (int i = 0; i < 3; ++i) {
                if (only >= 0 && i != only) continue;
                results[i].setText("Requesting…");
                report.line("Request " + trials[i]);
                Log.i(TAG, "Request " + trials[i]);
                windows.place(trials[i]);
            }
        }, 350);
    }

    private void result(int slot, String status, boolean accepted) {
        if (closing) return;
        results[slot].setTextColor(accepted ? MINT : CORAL);
        results[slot].setText(status);
        report.line(trials[slot] + " / " + status);
        Log.i(TAG, trials[slot] + " / " + status);
        if (!checking) return;
        checking = false;
        baseline.setTextColor(accepted ? MINT : CORAL);
        if (content == Trial.Content.SURFACE) {
            baseline.setText("Surface · " + status);
            if (!accepted) {
                final int request = generation;
                operation.post(() -> {
                    if (!closing && generation == request) checkOne(Trial.Content.ACTIVITY);
                });
            }
        } else {
            baseline.append("\nActivity · " + status);
        }
        if (accepted) baseline.append("   /   If you see the grid, tap Test angles.");
    }

    private void scan() {
        refresh.setEnabled(false);
        summary.setText("Reading advertised extensions…");
        worker.execute(() -> {
            String runtimeInfo;
            try {
                System.loadLibrary("ptb_probe");
                runtimeInfo = inspectRuntime(this);
                if (runtimeInfo == null) runtimeInfo = "OpenXR extension status unknown.\nNo report.";
            } catch (RuntimeException | LinkageError e) {
                runtimeInfo = "OpenXR extension status unknown.\n" + explain(e);
            }
            String[] lines = runtimeInfo.split("\n", 2);
            for (String line : runtimeInfo.split("\n")) if (!line.isEmpty()) Log.i(TAG, line);
            runOnUiThread(() -> {
                if (closing) return;
                refresh.setEnabled(true);
                report.line(lines[0]);
                summary.setText(lines[0]);
                full.setText(lines.length > 1 ? lines[1] : "");
            });
        });
    }

    @Override protected void onDestroy() {
        closing = true;
        if (windows != null) windows.clear();
        report.close();
        worker.shutdownNow();
        super.onDestroy();
    }

    static String explain(Throwable failure) {
        return FailureText.describe(failure);
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private LinearLayout row() {
        LinearLayout layout = new LinearLayout(this);
        layout.setGravity(Gravity.CENTER_VERTICAL);
        return layout;
    }

    private LinearLayout column() {
        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        return layout;
    }

    private void add(LinearLayout parent, View child, int gap) {
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT);
        params.topMargin = dp(gap);
        parent.addView(child, params);
    }

    private LinearLayout.LayoutParams weight(int height, int index) {
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(0, height, 1);
        if (index != 0) params.setMarginStart(dp(10));
        return params;
    }

    private GradientDrawable tile(int color) {
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(color);
        bg.setCornerRadius(dp(14));
        return bg;
    }

    private TextView label(String text, int size, int color, boolean bold) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextSize(size);
        view.setTextColor(color);
        if (bold) view.setTypeface(Typeface.DEFAULT_BOLD);
        return view;
    }

    private void style(Button button, boolean selected) {
        button.setTextColor(selected ? NAVY : PAPER);
        button.setBackground(new android.graphics.drawable.RippleDrawable(
                android.content.res.ColorStateList.valueOf(0x55ffffff), tile(selected ? MINT : BUTTON), null));
        button.setSelected(selected);
    }

    private Button action(String text, View.OnClickListener click) {
        Button button = new Button(this);
        button.setAllCaps(false);
        button.setText(text);
        button.setTypeface(Typeface.DEFAULT_BOLD);
        button.setSingleLine();
        button.setPadding(dp(6), 0, dp(6), 0);
        button.setAutoSizeTextTypeUniformWithConfiguration(11, 18, 1, TypedValue.COMPLEX_UNIT_SP);
        button.setOnClickListener(click);
        style(button, false);
        return button;
    }
}
