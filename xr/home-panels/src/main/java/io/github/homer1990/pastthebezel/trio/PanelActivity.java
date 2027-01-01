// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.trio;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.ComponentName;
import android.content.Intent;
import android.content.res.ColorStateList;
import android.graphics.Insets;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.WindowInsets;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import io.github.homer1990.pastthebezel.trio.PanelBoard.Slot;

import static android.view.ViewGroup.LayoutParams.MATCH_PARENT;
import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;

/** Three regular Home tasks. Any card can open or recall either of its peers. */
public abstract class PanelActivity extends Activity implements PanelBoard.Panel {
    public static final class A extends PanelActivity { public A() { super(Slot.A); } }
    public static final class B extends PanelActivity { public B() { super(Slot.B); } }
    public static final class C extends PanelActivity { public C() { super(Slot.C); } }

    private static final PanelBoard BOARD = new PanelBoard();
    private static final int NAVY = 0xff0d1726, LIGHT = 0xffebf4f9;
    private static final int[] ACCENTS = {0xff58e5c1, 0xffff896f, 0xffb0baff};
    private static final int LAUNCH_FLAGS = Intent.FLAG_ACTIVITY_LAUNCH_ADJACENT
            | Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_MULTIPLE_TASK;

    private final Slot slot;
    private final Button[] buttons = new Button[Slot.values().length];
    private TextView status;
    private AnglePanel anglePanel;
    private LinearLayout home;
    private FrameLayout pages;
    private int selection;
    private Slot waiting;

    protected PanelActivity(Slot slot) { this.slot = slot; }

    private static Class<? extends PanelActivity> component(Slot target) {
        return switch (target) {
            case A -> A.class;
            case B -> B.class;
            case C -> C.class;
        };
    }

    @Override public void onCreate(Bundle saved) {
        super.onCreate(saved);
        int color = ACCENTS[slot.ordinal()];
        setTitle("Hinge · " + slot);
        getWindow().setDecorFitsSystemWindows(false);
        pages = new FrameLayout(this);
        LinearLayout root = home = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        pages.setBackgroundColor(NAVY);
        pages.setOnApplyWindowInsetsListener((view, insets) -> {
            Insets safe = insets.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
            view.setPadding(safe.left, safe.top, safe.right, safe.bottom);
            return insets;
        });
        LinearLayout header = new LinearLayout(this);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.setPadding(dp(16), 0, dp(16), 0);
        header.addView(text("HINGE  /  " + slot, color), weight(WRAP_CONTENT, 0));
        header.addView(text("TASK " + getTaskId(), LIGHT));
        if (slot == Slot.A) {
            Button open = AnglePanel.button(this, "Angle pad", v -> openPad());
            LinearLayout.LayoutParams size = new LinearLayout.LayoutParams(dp(104), dp(48));
            size.setMarginStart(dp(8));
            header.addView(open, size);
        }
        root.addView(header, MATCH_PARENT, dp(60));

        LinearLayout.LayoutParams area = new LinearLayout.LayoutParams(MATCH_PARENT, 0, 1);
        area.setMargins(dp(12), 0, dp(12), 0);
        root.addView(new TrioCard(this, slot.name(), color), area);

        status = text("", 0xffbbccde);
        status.setGravity(Gravity.CENTER);
        status.setPadding(dp(10), 0, dp(10), 0);
        status.setAutoSizeTextTypeUniformWithConfiguration(11, 16, 1, TypedValue.COMPLEX_UNIT_SP);
        root.addView(status, MATCH_PARENT, dp(38));

        LinearLayout controls = new LinearLayout(this);
        controls.setPadding(dp(12), 0, dp(12), dp(12));
        for (Slot target : Slot.values()) {
            Button button = new Button(this);
            button.setAllCaps(false);
            button.setSingleLine();
            button.setTypeface(Typeface.DEFAULT_BOLD);
            button.setPadding(dp(4), 0, dp(4), 0);
            button.setAutoSizeTextTypeUniformWithConfiguration(12, 19, 1, TypedValue.COMPLEX_UNIT_SP);
            GradientDrawable fill = new GradientDrawable();
            fill.setCornerRadius(dp(12));
            fill.setColor(target == slot ? 0xff25374c : ACCENTS[target.ordinal()]);
            button.setBackground(new RippleDrawable(ColorStateList.valueOf(0x55ffffff), fill, null));
            button.setTextColor(target == slot ? LIGHT : NAVY);
            button.setOnClickListener(v -> select(target));
            controls.addView(button, weight(dp(52), target == Slot.A ? 0 : dp(8)));
            buttons[target.ordinal()] = button;
        }
        root.addView(controls, MATCH_PARENT, WRAP_CONTENT);
        pages.addView(home, MATCH_PARENT, MATCH_PARENT);
        setContentView(pages);
    }

    private void openPad() {
        if (anglePanel == null) {
            anglePanel = new AnglePanel(this, this::closePad);
            pages.addView(anglePanel, MATCH_PARENT, MATCH_PARENT);
        }
        home.setVisibility(View.GONE);
        anglePanel.setVisibility(View.VISIBLE);
        anglePanel.open();
    }

    private void closePad() {
        anglePanel.close();
        anglePanel.setVisibility(View.GONE);
        home.setVisibility(View.VISIBLE);
        refresh();
    }

    @Override protected void onDestroy() {
        if (anglePanel != null) anglePanel.close();
        super.onDestroy();
    }

    @Override protected void onStart() {
        super.onStart();
        BOARD.started(slot, this);
    }

    @Override protected void onStop() {
        ++selection;
        waiting = null;
        BOARD.stopped(slot, this);
        super.onStop();
    }

    @Override public int task() { return getTaskId(); }

    @Override public void refresh() {
        // A quick open and close still counts as a successful launch.
        if (waiting != null && BOARD.task(waiting) >= 0) waiting = null;
        for (Slot target : Slot.values()) {
            String action = target == slot ? "Close " : BOARD.task(target) < 0 ? "Open " : "Show ";
            buttons[target.ordinal()].setText(action + target.name());
        }
        status.setText(BOARD.sharesTask(slot) || !isTaskRoot()
                ? "Shared task detected. Check the task numbers."
                : slot == Slot.A ? "Home moves this panel. Angle pad opens a linked display."
                : "Move by the white edge. Resize at a corner.");
    }

    private void select(Slot target) {
        final int request = ++selection;
        waiting = null;
        if (target == slot) {
            if (isTaskRoot() && !BOARD.sharesTask(slot)) finishAndRemoveTask();
            else finish();
            return;
        }
        try {
            // A minimized task might be stopped and therefore absent from BOARD.
            ComponentName name = new ComponentName(this, component(target));
            for (ActivityManager.AppTask task : ownTasks()) {
                ActivityManager.RecentTaskInfo info;
                try {
                    info = task.getTaskInfo();
                } catch (IllegalArgumentException alreadyRemoved) {
                    continue;
                }
                if (info == null || !name.equals(info.baseActivity)) continue;
                task.moveToFront();
                status.setText("Recalled " + target + "   /   Task " + info.taskId);
                return;
            }
            if (!BOARD.beginLaunch(target, SystemClock.uptimeMillis())) {
                status.setText(BOARD.task(target) < 0 ? "Waiting for " + target + "…"
                        : target + " is already running in task " + BOARD.task(target));
                return;
            }
            status.setText("Opening " + target + "…");
            waiting = target;
            startActivity(new Intent(this, component(target)).addFlags(LAUNCH_FLAGS));
            status.postDelayed(() -> {
                if (request == selection && waiting == target && !isDestroyed() && !isFinishing())
                    status.setText(target + " has not appeared. Check Navigator or retry.");
            }, 3000);
        } catch (RuntimeException error) {
            waiting = null;
            BOARD.failed(target);
            status.setText(target + " · " + error.getClass().getSimpleName() + " · " + error.getMessage());
        }
    }

    private java.util.List<ActivityManager.AppTask> ownTasks() {
        try {
            return getSystemService(ActivityManager.class).getAppTasks();
        } catch (SecurityException unavailable) {
            // A restricted task list must not block opening a new card.
            return java.util.Collections.emptyList();
        }
    }

    private TextView text(String value, int color) {
        TextView view = new TextView(this);
        view.setText(value);
        view.setTextSize(16);
        view.setTextColor(color);
        view.setSingleLine();
        view.setAutoSizeTextTypeUniformWithConfiguration(11, 16, 1, TypedValue.COMPLEX_UNIT_SP);
        view.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        return view;
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private static LinearLayout.LayoutParams weight(int height, int left) {
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(0, height, 1);
        params.setMarginStart(left);
        return params;
    }
}
