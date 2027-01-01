// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.trio;

import android.app.Activity;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import io.github.homer1990.pastthebezel.home.FailureText;
import io.github.homer1990.pastthebezel.trio.Orientation.Axis;

import static android.view.ViewGroup.LayoutParams.MATCH_PARENT;

/** Only panel A offers this mode. Its own frame always stays under Home's control. */
final class AnglePanel extends LinearLayout {
    private static final int PAPER = 0xffebf4f9, MINT = 0xff58e5c1, CORAL = 0xffff896f;
    private static final int NAVY = 0xff0d1726, INK = 0xff25374c, SOFT = 0xffbdcfe1;
    private final Activity parent;
    private final GesturePad pad;
    private final TextView message, angles, instruction, peak;
    private final Button[] axes = new Button[3];
    private final Button layout;
    private DisplayWindow display;
    private Axis selected = Axis.ROLL;
    private boolean anchored, showing;

    AnglePanel(Activity activity, Runnable exit) {
        super(activity);
        parent = activity;
        setOrientation(VERTICAL);
        setPadding(dp(12), dp(6), dp(12), dp(8));
        setBackgroundColor(NAVY);
        setMotionEventSplittingEnabled(false);

        LinearLayout header = row(48);
        TextView title = label("Linked display A", 21, PAPER);
        title.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
        header.addView(title, cell(0));
        peak = label("Peak 0", 14, SOFT);
        header.addView(peak, dp(68), MATCH_PARENT);
        header.addView(button("Done", v -> exit.run()), dp(80), MATCH_PARENT);

        angles = label("", 17, MINT);
        angles.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        addView(angles, MATCH_PARENT, dp(36));
        pad = new GesturePad(parent, this::render);
        pad.setLayoutParams(new LayoutParams(MATCH_PARENT, 0, 1));
        addView(pad);
        instruction = label("", 16, SOFT);
        instruction.setMaxLines(2);
        addView(instruction, MATCH_PARENT, dp(44));

        LinearLayout select = row(48);
        for (Axis axis : Axis.values()) {
            Button choice = button(name(axis), v -> {
                selected = axis;
                updateButtons();
            });
            axes[axis.ordinal()] = choice;
            select.addView(choice, cell(axis.ordinal()));
        }
        layout = button("Pose only", v -> {
            anchored = !anchored;
            updateButtons();
            pad.cancel();
            render(true);
        });
        select.addView(layout, cell(3));

        LinearLayout actions = row(52);
        actions.addView(button("−30°", v -> preset(-30)), cell(0));
        actions.addView(button("Reset", v -> pad.reset(Orientation.LEVEL)), cell(1));
        actions.addView(button("+30°", v -> preset(30)), cell(2));
        actions.addView(button("Retry", v -> { pad.cancel(); render(true); }), cell(3));

        message = label("", 16, SOFT);
        message.setMaxLines(3);
        message.setTextIsSelectable(true);
        addView(message, MATCH_PARENT, dp(56));
        updateButtons();
    }

    void open() {
        showing = true;
        render(true);
    }

    void close() {
        showing = false;
        pad.cancel();
        if (display != null) display.close();
    }

    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (!focused && pad.grip().active()) pad.cancel();
    }

    private void preset(int degrees) {
        // Isolate one axis at the current center. Only Reset returns the center to its origin.
        Orientation now = pad.grip().applied();
        pad.reset(Orientation.LEVEL.at(now.dx, now.dy).withDegrees(selected, degrees));
    }

    private void render(boolean commit) {
        Grip grip = pad.grip();
        Orientation pose = grip.preview();
        if (grip.axis() != null && selected != grip.axis()) {
            selected = grip.axis();
            updateButtons();
        }
        angles.setText((grip.active() ? "Drag" : "Request") + "   Z " + pose.degrees(Axis.ROLL)
                + "°    X " + pose.degrees(Axis.PITCH) + "°    Y " + pose.degrees(Axis.YAW) + "°");
        peak.setText("Peak " + pad.peak());
        instruction.setText(grip.axis() != null ? "Release to apply " + name(selected) + " to the linked grid."
                : grip.active() ? "Center offset   X " + pose.dx + " mm    Y " + pose.dy + " mm"
                : "Drag inside to move. Sweep a corner to roll, drag an edge to tilt.");
        if (!commit || !showing) return;
        try {
            if (display == null) display = new DisplayWindow(parent, "A", MINT, this::update);
            display.show(grip.applied(), anchored);
        } catch (RuntimeException | LinkageError failure) {
            update(FailureText.describe(failure), true);
        }
    }

    private void update(String value, boolean error) {
        if (!showing) return;
        message.setTextColor(error ? CORAL : PAPER);
        message.setText(value);
    }

    private static String name(Axis axis) {
        return switch (axis) {
            case ROLL -> "Roll Z";
            case PITCH -> "Tilt X";
            case YAW -> "Tilt Y";
        };
    }

    private void updateButtons() {
        for (Axis axis : Axis.values()) style(axes[axis.ordinal()], selected == axis);
        layout.setText(anchored ? "Right edge" : "Pose only");
        style(layout, anchored);
    }

    private int dp(int value) { return Math.round(value * getResources().getDisplayMetrics().density); }

    private LinearLayout row(int h) {
        LinearLayout row = new LinearLayout(parent);
        LayoutParams params = new LayoutParams(MATCH_PARENT, dp(h));
        params.topMargin = dp(5);
        addView(row, params);
        return row;
    }

    private LayoutParams cell(int i) {
        LayoutParams p = new LayoutParams(0, MATCH_PARENT, 1);
        p.setMarginStart(i == 0 ? 0 : dp(6));
        return p;
    }

    private TextView label(String name, int size, int color) {
        TextView label = new TextView(parent);
        label.setGravity(Gravity.CENTER);
        label.setText(name);
        label.setTextColor(color);
        label.setMaxLines(1);
        label.setAutoSizeTextTypeUniformWithConfiguration(11, size, 1, TypedValue.COMPLEX_UNIT_SP);
        return label;
    }

    static Button button(Activity activity, String name, View.OnClickListener action) {
        Button b = new Button(activity);
        b.setSingleLine();
        b.setAllCaps(false);
        b.setText(name);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setPadding(4, 0, 4, 0);
        b.setAutoSizeTextTypeUniformWithConfiguration(11, 18, 1, TypedValue.COMPLEX_UNIT_SP);
        b.setOnClickListener(action);
        style(b, false);
        return b;
    }

    private Button button(String name, View.OnClickListener action) {
        return button(parent, name, action);
    }

    private static void style(Button b, boolean active) {
        b.setTextColor(active ? NAVY : PAPER);
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(active ? MINT : INK);
        bg.setCornerRadius(12 * b.getResources().getDisplayMetrics().density);
        b.setBackground(new RippleDrawable(ColorStateList.valueOf(0x55ffffff), bg, null));
    }
}
