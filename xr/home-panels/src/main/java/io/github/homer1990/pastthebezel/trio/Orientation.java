// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.trio;

/** Requested pose in metres, right-handed with +Y up and -Z forward. */
final class Orientation {
    enum Axis { ROLL, PITCH, YAW }

    static final float WIDTH = 0.56f, HEIGHT = 0.35f;
    static final Orientation LEVEL = new Orientation(0, 0, 0, 0, 0);

    private final int roll, pitch, yaw;
    // Millimetres from the default center in the request frame. Never rotate this vector.
    final int dx, dy;

    private Orientation(int roll, int pitch, int yaw, int dx, int dy) {
        this.roll = roll;
        this.pitch = pitch;
        this.yaw = yaw;
        this.dx = dx;
        this.dy = dy;
    }

    int degrees(Axis axis) {
        return switch (axis) {
            case ROLL -> roll;
            case PITCH -> pitch;
            case YAW -> yaw;
        };
    }

    /** Set an absolute angle without changing the current center. */
    Orientation withDegrees(Axis axis, int degrees) {
        int limit = axis == Axis.ROLL ? 180 : 70;
        int angle = Math.max(-limit, Math.min(limit, degrees));
        return switch (axis) {
            case ROLL -> new Orientation(angle, pitch, yaw, dx, dy);
            case PITCH -> new Orientation(roll, angle, yaw, dx, dy);
            case YAW -> new Orientation(roll, pitch, angle, dx, dy);
        };
    }

    Orientation at(int x, int y) {
        // Keep the requested center within reach of the control panel.
        int nextX = Math.max(-1800, Math.min(600, x));
        int nextY = Math.max(-850, Math.min(850, y));
        if (dx == nextX && dy == nextY) return this;
        return new Orientation(roll, pitch, yaw, nextX, nextY);
    }

    float[] center() {
        return new float[]{(620 + dx) / 1000f, dy / 1000f, -1.50f};
    }

    /** Quaternion in x, y, z, w order. Qy * Qx * Qz applies roll, then pitch, then yaw. */
    float[] quaternion() {
        double[] q = rotation();
        return new float[]{(float) q[0], (float) q[1], (float) q[2], (float) q[3]};
    }

    private double[] rotation() {
        double x = Math.toRadians(pitch) / 2, y = Math.toRadians(yaw) / 2, z = Math.toRadians(roll) / 2;
        double sx = Math.sin(x), sy = Math.sin(y), sz = Math.sin(z);
        double cx = Math.cos(x), cy = Math.cos(y), cz = Math.cos(z);
        return new double[]{
                cy * sx * cz + sy * cx * sz,
                sy * cx * cz - cy * sx * sz,
                cy * cx * sz - sy * sx * cz,
                cy * cx * cz + sy * sx * sz
        };
    }
}
