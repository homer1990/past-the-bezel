// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.trio;

import io.github.homer1990.pastthebezel.trio.Orientation.Axis;

/** Pointer IDs identify contacts, not hands. All coordinates are fractions of the upright pad. */
final class Grip {
    private static final double ASPECT = 1.6;
    private static final double TILT_GAIN = 120; // Quarter-pad travel requests 30 degrees.
    private static final double MIN_RADIUS = 0.06; // In units of pad height.
    private int anchor = -1, handle = -1;
    private Axis axis;
    private static final float CENTER = 0.5f;
    private float originX, originY, handX, handY;
    private float startX, startY, lastX, lastY;
    private Orientation applied, preview;

    Grip(Orientation start) { applied = preview = start; }

    Orientation preview() { return preview; }
    Orientation applied() { return applied; }
    Axis axis() { return axis; }
    boolean active() { return anchor >= 0 || handle >= 0; }


    private static boolean inside(float x, float y) {
        return x >= 0 && x <= 1 && y >= 0 && y <= 1;
    }

    static Axis hit(float x, float y) {
        if (!inside(x, y)) return null;
        boolean side = x <= 0.2f || x >= 0.8f;
        boolean end = y <= 0.2f || y >= 0.8f;
        if (side && end) return Axis.ROLL;
        return side ? Axis.YAW : end ? Axis.PITCH : null;
    }

    void down(int id, float x, float y) {
        if (id < 0 || id == anchor || handle >= 0 || !inside(x, y)) return;
        Axis target = hit(x, y);
        if (target == null) {
            if (anchor >= 0) return;
            anchor = id;
            originX = handX = x;
            originY = handY = y;
            return;
        }
        if (target == Axis.ROLL && Math.hypot((x - CENTER) * ASPECT, CENTER - y) < MIN_RADIUS) return;
        handle = id;
        axis = target;
        startX = lastX = x;
        startY = lastY = y;
    }

    void move(int id, float x, float y) {
        if (id < 0 || !Float.isFinite(x) || !Float.isFinite(y)) return;
        if (id == anchor) {
            // Moving from any point inside translates the geometric center by the same delta.
            handX = x;
            handY = y;
            int dx = millimeters(x - originX, Orientation.WIDTH);
            int dy = millimeters(originY - y, Orientation.HEIGHT);
            preview = unchanged(preview.at(applied.dx + dx, applied.dy + dy));
            return;
        }
        if (id != handle) return;
        double delta;
        if (axis == Axis.ROLL) {
            // A drag through the center has no unique direction. Discard this drag.
            if (crossesCenter(x, y)) {
                preview = anchor < 0 ? applied : unchanged(preview.withDegrees(axis, applied.degrees(axis)));
                releaseHandle();
                return;
            }
            lastX = x;
            lastY = y;
            // Invert screen Y and correct for the rectangular pad before measuring angles.
            double u = (startX - CENTER) * ASPECT, v = CENTER - startY;
            double a = (x - CENTER) * ASPECT, b = CENTER - y;
            delta = Math.toDegrees(Math.atan2(u * b - v * a, u * a + v * b));
        } else {
            delta = (axis == Axis.PITCH ? startY - y : x - startX) * TILT_GAIN;
        }
        // Always start at the committed angle so pointer noise cannot accumulate.
        int step = Math.abs(delta) < 2 ? 0 : (int) Math.round(Math.max(-180, Math.min(180, delta)));
        int before = applied.degrees(axis);
        int angle = before + step;
        if (axis == Axis.ROLL) {
            if (angle > 180) angle -= 360;
            if (angle < -180) angle += 360;
        }
        if (angle == preview.degrees(axis)) return;
        preview = unchanged(preview.withDegrees(axis, angle));
    }

    private static int millimeters(float delta, float extent) {
        return Math.abs(delta) < 0.015f ? 0
                : Math.round(Math.max(-4, Math.min(4, delta)) * extent * 1000);
    }

    private Orientation unchanged(Orientation value) {
        if (value.dx != applied.dx || value.dy != applied.dy) return value;
        for (Axis a : Axis.values()) if (value.degrees(a) != applied.degrees(a)) return value;
        return applied;
    }

    // Test the whole last movement segment so a sparse input stream cannot skip over the center.
    private boolean crossesCenter(float x, float y) {
        double a = (lastX - CENTER) * ASPECT, b = lastY - CENTER;
        double dx = (x - (double) lastX) * ASPECT, dy = y - (double) lastY;
        double length2 = dx * dx + dy * dy;
        if (length2 == 0) return false;
        double t = Math.max(0, Math.min(1, -(a * dx + b * dy) / length2));
        return Math.hypot(a + t * dx, b + t * dy) < MIN_RADIUS;
    }

    void up(int id) {
        if (id < 0 || (id != handle && id != anchor)) return;
        if (id == anchor) {
            anchor = -1;
            if (handle >= 0) return; // Finish the combined change on the handle release.
        } else {
            releaseHandle();
        }
        applied = preview;
        originX = handX;
        originY = handY;
    }

    private void releaseHandle() {
        handle = -1;
        axis = null;
    }

    void cancel() {
        anchor = -1;
        preview = applied;
        releaseHandle();
    }
}
