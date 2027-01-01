// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.trio;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Rect;
import android.graphics.Typeface;
import android.view.View;

/** Upright reference marks for comparing the positions of separate Home windows. */
final class TrioCard extends View {
    private static final int NAVY = 0xff0d1726, PAPER = 0xffebf4f9;
    private static final int GRID = 0xff23394e, AXIS = 0xff516c83;
    private final String letter;
    private final int accent;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path marks = new Path();
    private final Rect ink = new Rect();

    TrioCard(Context context, String letter, int accent) {
        super(context);
        this.letter = letter;
        this.accent = accent;
        paint.setTypeface(Typeface.DEFAULT_BOLD);
        setContentDescription("Calibration card " + letter);
    }

    private void stroke(int color, float width) {
        paint.setStyle(Paint.Style.STROKE);
        paint.setColor(color);
        paint.setStrokeWidth(width);
    }

    @Override protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        canvas.drawColor(NAVY);
        float w = getWidth(), h = getHeight(), cx = w / 2, cy = h / 2;
        if (w == 0 || h == 0) return;

        // Anchor the grid to the center so each resize keeps the cells square.
        float s = Math.min(w, h) / 300;
        float edge = 7 * s, pitch = Math.max(1, Math.round(25 * s));
        stroke(GRID, Math.max(1, s));
        for (float x = edge + (cx - edge) % pitch; x < w - edge; x += pitch)
            canvas.drawLine(x, edge, x, h - edge, paint);
        for (float y = edge + (cy - edge) % pitch; y < h - edge; y += pitch)
            canvas.drawLine(edge, y, w - edge, y, paint);
        stroke(AXIS, 1.5f * s);
        canvas.drawLine(edge, cy, w - edge, cy, paint);
        canvas.drawLine(cx, edge, cx, h - edge, paint);

        stroke(accent, 2 * s);
        canvas.drawRect(edge, edge, w - edge, h - edge, paint);
        marks.rewind();
        for (int dx = -1; dx <= 1; dx += 2) {
            for (int dy = -1; dy <= 1; dy += 2) {
                float x = cx + dx * (cx - 19 * s), y = cy + dy * (cy - 19 * s);
                marks.moveTo(x - dx * 23 * s, y);
                marks.lineTo(x, y);
                marks.lineTo(x, y - dy * 23 * s);
            }
        }
        stroke(PAPER, 4 * s);
        canvas.drawPath(marks, paint);

        paint.setStyle(Paint.Style.FILL);
        paint.setColor(NAVY);
        canvas.drawCircle(cx, cy, 104 * s, paint);
        stroke(accent, 4 * s);
        canvas.drawCircle(cx, cy, 96 * s, paint);
        marks.rewind();
        marks.moveTo(cx, cy - 132 * s);
        marks.lineTo(cx + 15 * s, cy - 111 * s);
        marks.lineTo(cx - 15 * s, cy - 111 * s);
        marks.close();
        paint.setStyle(Paint.Style.FILL);
        canvas.drawPath(marks, paint);
        for (int side = -1; side <= 1; side += 2)
            canvas.drawCircle(cx + side * 115 * s, cy, 5 * s, paint);

        paint.setColor(PAPER);
        paint.setTextSize(159 * s);
        paint.getTextBounds(letter, 0, letter.length(), ink);
        canvas.drawText(letter, cx - ink.exactCenterX(), cy - ink.exactCenterY(), paint);
    }
}
