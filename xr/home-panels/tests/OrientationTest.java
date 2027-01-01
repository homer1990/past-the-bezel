// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.trio;

import java.util.Random;

import static io.github.homer1990.pastthebezel.trio.Orientation.Axis.*;
import static io.github.homer1990.pastthebezel.trio.Orientation.LEVEL;

public final class OrientationTest {
    private static void check(boolean ok, String name) {
        if (!ok) throw new AssertionError(name);
    }

    private static void near(double actual, double expected) {
        if (!(Math.abs(actual - expected) < 1e-6))
            throw new AssertionError("Expected " + expected + ", got " + actual);
    }

    private static void center(Orientation pose, double x, double y, double z) {
        float[] c = pose.center();
        near(c[0], x);
        near(c[1], y);
        near(c[2], z);
    }

    // Independent reference: rotate the local point about Z, then X, then Y.
    private static double[] point(Orientation pose, float u, float v) {
        double x = (u - 0.5) * 0.56, y = (0.5 - v) * 0.35;
        double roll = Math.toRadians(pose.degrees(ROLL));
        double pitch = Math.toRadians(pose.degrees(PITCH));
        double yaw = Math.toRadians(pose.degrees(YAW));
        double rx = x * Math.cos(roll) - y * Math.sin(roll);
        double ry = x * Math.sin(roll) + y * Math.cos(roll);
        double rz = ry * Math.sin(pitch);
        float[] c = pose.center();
        return new double[]{
                c[0] + rx * Math.cos(yaw) + rz * Math.sin(yaw),
                c[1] + ry * Math.cos(pitch),
                c[2] - rx * Math.sin(yaw) + rz * Math.cos(yaw)
        };
    }

    private static void checkQuaternion(Orientation pose) {
        float[] q = pose.quaternion(), c = pose.center();
        double x = q[0], y = q[1], z = q[2], w = q[3];
        near(x*x + y*y + z*z + w*w, 1);
        // Rotate two independent in-plane vectors using v + 2 q_xyz × (q_xyz × v + w v).
        for (int i = 0; i < 2; i++) {
            double u = i == 0 ? 0.28 : 0, v = i == 0 ? 0 : 0.175;
            double[] expected = point(pose, i == 0 ? 1 : 0.5f, i == 0 ? 0.5f : 0);
            double a = w*u - z*v, b = w*v + z*u, d = x*v - y*u;
            near(c[0] + u + 2 * (y*d - z*b), expected[0]);
            near(c[1] + v + 2 * (z*a - x*d), expected[1]);
            near(c[2] + 2 * (x*b - y*a), expected[2]);
        }
    }

    private static void examples() {
        center(LEVEL, 0.62, 0, -1.50);
        near(Orientation.WIDTH, 0.56);
        near(Orientation.HEIGHT, 0.35);
        LEVEL.quaternion()[3] = 0;
        LEVEL.center()[0] = 100;
        near(LEVEL.quaternion()[3], 1);
        center(LEVEL, 0.62, 0, -1.50);
        Orientation right = LEVEL.at(150, -80).withDegrees(ROLL, 90);
        center(right, 0.77, -0.08, -1.50);
        center(right.withDegrees(YAW, 55), 0.77, -0.08, -1.50);
        center(LEVEL.at(Integer.MAX_VALUE, Integer.MIN_VALUE), 1.22, -0.85, -1.50);
        center(LEVEL.at(Integer.MIN_VALUE, Integer.MAX_VALUE), -1.18, 0.85, -1.50);
        check(right.withDegrees(PITCH, 60).degrees(ROLL) == 90, "preserve other axes");
        for (Orientation.Axis axis : Orientation.Axis.values()) {
            int limit = axis == ROLL ? 180 : 70;
            check(LEVEL.withDegrees(axis, Integer.MIN_VALUE).degrees(axis) == -limit, "lower limit");
            check(LEVEL.withDegrees(axis, Integer.MAX_VALUE).degrees(axis) == limit, "upper limit");
        }
    }

    public static void main(String[] args) {
        examples();
        Random random = new Random(207);
        Orientation pose = LEVEL;
        for (int i = 0; i < 10000; ++i) {
            Orientation.Axis axis = Orientation.Axis.values()[i % 3];
            int x = random.nextInt(2401) - 1800, y = random.nextInt(1701) - 850;
            int angle = random.nextInt(361) - 180;
            Orientation moved = pose.at(x, y);
            check(java.util.Arrays.equals(moved.quaternion(), pose.quaternion()), "move changed rotation");
            Orientation next = moved.withDegrees(axis, angle);
            center(next, 0.62 + x / 1000.0, y / 1000.0, -1.50);
            check(java.util.Arrays.equals(next.quaternion(), pose.withDegrees(axis, angle).at(x,y).quaternion()),
                    "order of move and rotation changed orientation");
            checkQuaternion(next);
            pose = next;
        }
        System.out.println("PASS 10000 independent center translations and composed rotations");
    }
}
