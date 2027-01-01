// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.trio;

import android.content.Context;
import android.graphics.Canvas;
import android.view.MotionEvent;
import android.view.View;

/** A flat input pad, separate from the display the OS is asked to orient. */
final class GesturePad extends View {
    interface Change { void render(boolean commit); }
    private final PadArt art = new PadArt();
    private final Change change;
    private Grip grip = new Grip(Orientation.LEVEL);
    private float left, top, width, height;
    private int peak;

    GesturePad(Context context, Change change) {
        super(context);
        this.change = change;
        setClickable(true);
        setContentDescription("Drag inside to move the display center. Drag a corner to roll, top or bottom to tilt X, a side to tilt Y.");
    }

    Grip grip() { return grip; }
    int peak() { return peak; }

    void reset(Orientation pose) {
        grip = new Grip(pose);
        invalidate();
        change.render(true);
    }

    void cancel() {
        grip.cancel();
        invalidate();
        change.render(false);
    }

    @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        width = Math.min(w, h * 1.6f);
        height = width / 1.6f;
        left = (w - width) / 2;
        top = (h - height) / 2;
        if (grip.active()) cancel();
    }

    @Override protected void onDraw(Canvas canvas) {
        if (width <= 0 || height <= 0) return;
        canvas.save();
        canvas.translate(left, top);
        art.draw(canvas, width, height, 0.5f, 0.5f, grip.axis(), grip.active());
        canvas.restore();
    }

    @Override public boolean onTouchEvent(MotionEvent event) {
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_CANCEL || (event.getFlags() & MotionEvent.FLAG_CANCELED) != 0) {
            cancel();
            return true;
        }
        if (width <= 0 || height <= 0) return false;
        int n = event.getPointerCount();
        int index = event.getActionIndex();
        Orientation previous = grip.applied();
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN:
                if (action == MotionEvent.ACTION_DOWN) grip.cancel();
                grip.down(event.getPointerId(index), (event.getX(index) - left) / width,
                        (event.getY(index) - top) / height);
                break;
            case MotionEvent.ACTION_MOVE:
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                // Pointer indices can be reordered. Feed each contact by stable ID.
                for (int i = 0; i < n; ++i) {
                    grip.move(event.getPointerId(i), (event.getX(i) - left) / width,
                            (event.getY(i) - top) / height);
                }
                if (action != MotionEvent.ACTION_MOVE) grip.up(event.getPointerId(index));
                if (action == MotionEvent.ACTION_UP) performClick();
                break;
            default:
                return false;
        }
        peak = Math.max(peak, n);
        invalidate();
        change.render(grip.applied() != previous);
        return true;
    }

    @Override public boolean performClick() {
        super.performClick();
        return true;
    }
}
