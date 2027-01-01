// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.home;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Typeface;
import android.view.View;

/** Flat reference geometry drawn in window pixels without any pose transform. */
final class CardView extends View {
    private static final int NAVY = 0xff0d1726, GRID = 0xff293f55, PAPER = 0xffebf4f9;
    private static final int MINT = 0xff58e5c1, CORAL = 0xffff765e;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path path = new Path();

    CardView(Context context) {
        super(context);
        paint.setTypeface(Typeface.create(Typeface.MONOSPACE, Typeface.BOLD));
        paint.setTextAlign(Paint.Align.CENTER);
        setContentDescription("Flat square grid with an up arrow, mint square on the left "
                + "and coral diamond on the right.");
    }

    private void stroke(int color, float width) {
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(width);
        paint.setColor(color);
    }

    private void fill(int color) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(color);
    }

    @Override protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        canvas.drawColor(NAVY);
        float w = getWidth(), h = getHeight(), cx = w / 2, cy = h / 2;
        if (w < 1 || h < 1) return;

        // A single unit for both axes keeps the grid square and the target
        // circular on any surface. Extra space reveals more grid cells.
        float s = Math.min(w / 640, h / 400);
        float pitch = Math.max(1, Math.round(40 * s));
        float inset = 10 * s;
        stroke(GRID, Math.max(1, 1.3f * s));
        for (float x = inset + (cx - inset) % pitch; x < w - inset; x += pitch)
            canvas.drawLine(x, inset, x, h - inset, paint);
        for (float y = inset + (cy - inset) % pitch; y < h - inset; y += pitch)
            canvas.drawLine(inset, y, w - inset, y, paint);

        stroke(PAPER, 4 * s);
        canvas.drawRect(2 * s, 2 * s, w - 2 * s, h - 2 * s, paint);
        stroke(MINT, 1.8f * s);
        canvas.drawRect(inset, inset, w - inset, h - inset, paint);
        stroke(PAPER, 4 * s);
        for (int dx = -1; dx <= 1; dx += 2) {
            for (int dy = -1; dy <= 1; dy += 2) {
                float x = cx + dx * (cx - 23 * s), y = cy + dy * (cy - 23 * s);
                path.rewind();
                path.moveTo(x - dx * 27 * s, y);
                path.lineTo(x, y);
                path.lineTo(x, y - dy * 27 * s);
                canvas.drawPath(path, paint);
            }
        }

        stroke(MINT, 4 * s);
        canvas.drawCircle(cx, cy, 120 * s, paint);
        stroke(PAPER, 2 * s);
        float reach = 133 * s;
        canvas.drawLine(cx - reach, cy, cx + reach, cy, paint);
        canvas.drawLine(cx, cy - reach, cx, cy - 109 * s, paint);
        canvas.drawLine(cx, cy - 16 * s, cx, cy + reach, paint);
        fill(NAVY);
        canvas.drawCircle(cx, cy, 9 * s, paint);
        fill(CORAL);
        canvas.drawCircle(cx, cy, 5 * s, paint);

        fill(PAPER);
        path.rewind();
        path.moveTo(cx, cy - 97 * s);
        path.lineTo(cx + 43 * s, cy - 54 * s);
        path.lineTo(cx + 11 * s, cy - 54 * s);
        path.lineTo(cx + 11 * s, cy - 28 * s);
        path.lineTo(cx - 11 * s, cy - 28 * s);
        path.lineTo(cx - 11 * s, cy - 54 * s);
        path.lineTo(cx - 43 * s, cy - 54 * s);
        path.close();
        canvas.drawPath(path, paint);

        float left = w * 0.15f, right = w - left, half = 27 * s;
        paint.setTextSize(20 * s);
        fill(MINT);
        canvas.drawRect(left - half, cy - half, left + half, cy + half, paint);
        canvas.drawText("LEFT", left, cy + 66 * s, paint);
        fill(CORAL);
        path.rewind();
        path.moveTo(right, cy - 38 * s);
        path.lineTo(right + 38 * s, cy);
        path.lineTo(right, cy + 38 * s);
        path.lineTo(right - 38 * s, cy);
        path.close();
        canvas.drawPath(path, paint);
        canvas.drawText("RIGHT", right, cy + 66 * s, paint);

        fill(PAPER);
        paint.setTextSize(17 * s);
        canvas.drawText("PAST THE BEZEL", cx, h - 32 * s, paint);
    }
}
