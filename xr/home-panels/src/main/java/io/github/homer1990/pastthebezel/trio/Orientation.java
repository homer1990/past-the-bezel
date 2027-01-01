// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.trio;

/** Requested pose in metres, right-handed with +Y up and -Z forward. */
final class Orientation {
    enum Axis { ROLL, PITCH, YAW }

    static final float WIDTH = 0.56f, HEIGHT = 0.35f;
    private static final double MAX_DRIFT = 0.50;
    static final Orientation LEVEL = new Orientation(0, 0, 0, 0, 0, 0);

    private final int roll, pitch, yaw;
    private final double dx, dy, dz;
    // True for a gesture that exceeded the drift limit and lost its pivot.
    final boolean recentered;

    private Orientation(int roll, int pitch, int yaw, double dx, double dy, double dz) {
        this.roll = roll;
        this.pitch = pitch;
        this.yaw = yaw;
        recentered = dx * dx + dy * dy + dz * dz > MAX_DRIFT * MAX_DRIFT;
        this.dx = recentered ? 0 : dx;
        this.dy = recentered ? 0 : dy;
        this.dz = recentered ? 0 : dz;
    }

    int degrees(Axis axis) {
        return switch (axis) {
            case ROLL -> roll;
            case PITCH -> pitch;
            case YAW -> yaw;
        };
    }

    /** Set an absolute angle at the same default center for each comparison. */
    Orientation withDegrees(Axis axis, int degrees) {
        int limit = axis == Axis.ROLL ? 180 : 70;
        int angle = Math.max(-limit, Math.min(limit, degrees));
        return switch (axis) {
            case ROLL -> new Orientation(angle, pitch, yaw, 0, 0, 0);
            case PITCH -> new Orientation(roll, angle, yaw, 0, 0, 0);
            case YAW -> new Orientation(roll, pitch, angle, 0, 0, 0);
        };
    }

    /** Normalized pivot runs left to right and top to bottom on the upright card. */
    Orientation around(Axis axis, int newDegrees, float pivotX, float pivotY) {
        Orientation next = withDegrees(axis, newDegrees);
        double x = centered(pivotX) * WIDTH;
        double y = -centered(pivotY) * HEIGHT;
        double[] before = rotatedOffset(x, y);
        double[] after = next.rotatedOffset(x, y);
        // Keep center + rotated local offset fixed in the requested 3D frame.
        return new Orientation(next.roll, next.pitch, next.yaw,
                dx + (before[0] - after[0]), dy + (before[1] - after[1]),
                dz + (before[2] - after[2]));
    }

    private static double centered(float coordinate) {
        return Float.isFinite(coordinate) ? Math.max(0, Math.min(1, coordinate)) - 0.5 : 0;
    }

    float[] center() {
        return new float[]{(float) (0.62 + dx), (float) dy, (float) (-1.50 + dz)};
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

    // First two columns of the rotation matrix suffice for the card plane (local z = 0).
    private double[] rotatedOffset(double u, double v) {
        double[] q = rotation();
        double x = q[0], y = q[1], z = q[2], w = q[3];
        return new double[]{
                (1 - 2 * (y * y + z * z)) * u + 2 * (x * y - z * w) * v,
                2 * (x * y + z * w) * u + (1 - 2 * (x * x + z * z)) * v,
                2 * (x * z - y * w) * u + 2 * (y * z + x * w) * v
        };
    }
}
