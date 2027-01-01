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
        Orientation right = LEVEL.around(ROLL, 90, 1, 0.5f);
        center(right, 0.90, -0.28, -1.50);
        center(right.around(ROLL, 0, 1, 0.5f), 0.62, 0, -1.50);
        center(right.around(YAW, 55, 0.5f, 0.5f), 0.90, -0.28, -1.50);
        center(LEVEL.around(PITCH, 60, 0.5f, 0), 0.62, 0.0875, -1.50 - 0.175 * Math.sin(Math.PI/3));
        center(LEVEL.around(YAW, 30, 1, 0.5f), 0.90 - 0.28 * Math.cos(Math.PI/6), 0, -1.36);
        center(LEVEL.around(ROLL, 90, 8, Float.NaN), 0.90, -0.28, -1.50);
        Orientation reset = right.withDegrees(YAW, -40);
        center(reset, 0.62, 0, -1.50);
        check(reset.degrees(ROLL) == 90 && reset.degrees(YAW) == -40, "preserve other axes");
        check(!LEVEL.around(ROLL, 180, 0.94f, 0.5f).recentered, "within limit");
        Orientation far = LEVEL.around(ROLL, 180, 0.95f, 0.5f);
        check(far.recentered && far.degrees(ROLL) == 180, "recenter keeps angle");
        center(far, 0.62, 0, -1.50);
        check(!far.around(ROLL, 90, 0.5f, 0.5f).recentered, "warning clears");
        for (Orientation.Axis axis : Orientation.Axis.values()) {
            int limit = axis == ROLL ? 180 : 70;
            check(LEVEL.withDegrees(axis, Integer.MIN_VALUE).degrees(axis) == -limit, "lower limit");
            check(LEVEL.around(axis, Integer.MAX_VALUE, 0.5f, 0.5f).degrees(axis) == limit, "upper limit");
        }
    }

    public static void main(String[] args) {
        examples();
        Random random = new Random(207);
        Orientation pose = LEVEL;
        int resets = 0;
        for (int i = 0; i < 10000; ++i) {
            float u = random.nextFloat(), v = random.nextFloat();
            Orientation.Axis axis = Orientation.Axis.values()[i % 3];
            Orientation next = pose.around(axis, random.nextInt(361) - 180, u, v);
            checkQuaternion(next);
            double[] before = point(pose, u, v), after = point(next, u, v);
            float[] c = next.center(), home = LEVEL.center();
            double driftSquared = 0;
            for (int j = 0; j < 3; j++) {
                double requested = c[j] + before[j] - after[j] - home[j];
                driftSquared += requested * requested;
            }
            if (next.recentered) {
                ++resets;
                check(driftSquared > 0.25 - 1e-6, "spurious reset");
                center(next, 0.62, 0, -1.50);
            } else {
                check(driftSquared <= 0.25 + 1e-6, "excess drift");
                for (int j = 0; j < 3; j++) near(after[j], before[j]);
            }
            pose = next;
        }
        check(resets > 0 && resets < 5000, "exercise both branches");
        System.out.println("PASS 10000 composed orientation changes, including " + resets + " drift resets");
    }
}
