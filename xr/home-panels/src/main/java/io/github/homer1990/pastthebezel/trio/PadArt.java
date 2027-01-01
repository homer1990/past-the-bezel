// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.trio;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Typeface;

import io.github.homer1990.pastthebezel.trio.Orientation.Axis;

/** Flat gesture controls. The grid and labels stay upright for every requested orientation. */
final class PadArt {
    private static final int NAVY = 0xff0d1726, MINT = 0xff58e5c1, CORAL = 0xffff896f;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path marks = new Path();

    PadArt() {
        paint.setTypeface(Typeface.DEFAULT_BOLD);
        paint.setTextAlign(Paint.Align.CENTER);
        paint.setTextSize(15);
        paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setStrokeJoin(Paint.Join.ROUND);
    }

    void draw(Canvas canvas, float width, float height, float pivotX, float pivotY,
              Axis active, boolean pressed) {
        if (width <= 0 || height <= 0) return;
        // The pad uses 320 × 200 design units. Its first and last fifths match Grip.hit.
        int saved = canvas.save();
        canvas.scale(width / 320, height / 200);
        canvas.clipRect(0, 0, 320, 200);
        fill(NAVY);
        canvas.drawRect(0, 0, 320, 200, paint);
        for (int i = 0; i < 2; i++) {
            float left = 256 * i, top = 160 * i;
            key(canvas, left, 0, 64, 40, Axis.ROLL, active);
            key(canvas, left, 160, 64, 40, Axis.ROLL, active);
            key(canvas, 64, top, 192, 40, Axis.PITCH, active);
            key(canvas, left, 40, 64, 120, Axis.YAW, active);
        }
        grid(canvas);
        pivot(canvas, 320 * pivotX, 200 * pivotY, pressed);
        canvas.restoreToCount(saved);
    }

    private void key(Canvas c, float x, float y, float w, float h, Axis axis, Axis active) {
        boolean roll = axis == Axis.ROLL, selected = active == axis;
        int accent = roll ? CORAL : MINT;
        fill(selected ? accent : roll ? 0xff422a32 : 0xff16343e);
        c.drawRoundRect(x + 2, y + 2, x + w - 2, y + h - 2, 7, 7, paint);
        stroke(selected ? 0xffebf4f9 : roll ? 0xff90574f : 0xff30746f, selected ? 1.6f : 1);
        c.drawRoundRect(x + 2, y + 2, x + w - 2, y + h - 2, 7, 7, paint);
        float cx = x + w / 2, cy = y + h / 2;
        int ink = selected ? NAVY : accent;
        stroke(ink, 1.7f);
        marks.rewind();
        if (roll) {
            float ax = cx - 18;
            c.drawArc(ax - 6, cy - 6, ax + 6, cy + 6, 40, 275, false, paint);
            marks.moveTo(ax + 4, cy - 8);
            marks.lineTo(ax + 4, cy - 4);
            marks.lineTo(ax, cy - 4);
            cx += 8;
        } else if (axis == Axis.PITCH) {
            arrow(cx - 24, cy, 0, 1);
            cx += 7;
        } else {
            arrow(cx, cy - 11, 1, 0);
            cy += 7;
        }
        c.drawPath(marks, paint);
        fill(ink);
        String label = roll ? "Roll" : axis == Axis.PITCH ? "Tilt X" : "Tilt Y";
        c.drawText(label, cx, cy - (paint.ascent() + paint.descent()) / 2, paint);
    }

    private void arrow(float x, float y, int dx, int dy) {
        marks.moveTo(x - dx * 8, y - dy * 8);
        marks.lineTo(x + dx * 8, y + dy * 8);
        for (int s = -1; s <= 1; s += 2) {
            marks.moveTo(x + dx * s * 4 - dy * 4, y + dy * s * 4 - dx * 4);
            marks.lineTo(x + dx * s * 8, y + dy * s * 8);
            marks.lineTo(x + dx * s * 4 + dy * 4, y + dy * s * 4 + dx * 4);
        }
    }

    private void grid(Canvas c) {
        stroke(0xff22364c, 0.8f);
        for (int x = 80; x <= 240; x += 16) c.drawLine(x, 44, x, 156, paint);
        for (int y = 52; y <= 148; y += 16) c.drawLine(68, y, 252, y, paint);
        stroke(0xff425f75, 1);
        c.drawLine(160, 44, 160, 156, paint);
        c.drawLine(68, 100, 252, 100, paint);
        stroke(0xff7c9ab3, 1.6f);
        for (int dx = -1; dx <= 1; dx += 2) {
            for (int dy = -1; dy <= 1; dy += 2) {
                float x = 160 + dx * 90, y = 100 + dy * 54;
                c.drawLine(x, y, x - dx * 8, y, paint);
                c.drawLine(x, y, x, y - dy * 8, paint);
            }
        }
    }

    private void pivot(Canvas c, float x, float y, boolean pressed) {
        if (pressed) {
            fill(0x4058e5c1);
            c.drawCircle(x, y, 22, paint);
        }
        fill(NAVY);
        c.drawCircle(x, y, 12, paint);
        stroke(MINT, pressed ? 3 : 1.6f);
        c.drawCircle(x, y, 10, paint);
        stroke(0xffebf4f9, 1.6f);
        for (int s = -1; s <= 1; s += 2) {
            c.drawLine(x + s * 7, y, x + s * 16, y, paint);
            c.drawLine(x, y + s * 7, x, y + s * 16, paint);
        }
        fill(CORAL);
        c.drawCircle(x, y, pressed ? 5 : 3.8f, paint);
    }

    private void fill(int color) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(color);
    }

    private void stroke(int color, float width) {
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(width);
        paint.setColor(color);
    }
}
