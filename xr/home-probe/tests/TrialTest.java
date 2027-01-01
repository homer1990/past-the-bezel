// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.home;

/** Host-only test. No Android classes or JVM assertion flags required. */
public final class TrialTest {
    private static void check(Trial trial, String field, double actual, double expected) {
        if (!(Math.abs(actual - expected) < 1e-6))
            throw new AssertionError(trial + " " + field + " expected " + expected + ", got " + actual);
    }

    private static void row(Trial.Axis axis, Trial.Mode mode, boolean reverse, int... angles) {
        double[] positions = {-0.51, 0, 0.51};
        for (int slot = 0; slot < 3; slot++) {
            Trial trial = new Trial(axis, mode, reverse, slot);
            int angle = angles[slot];
            check(trial, "degrees", trial.degrees(), angle);
            check(trial, "x", trial.x(), positions[slot]);
            check(trial, "y", trial.y(), 0.36);
            check(trial, "z", trial.z(), -1.5);

            // Reference values for ±30° unit quaternions in (x, y, z, w) order.
            double s = Integer.signum(angle) * 0.2588190451;
            float[] q = trial.quaternion();
            check(trial, "components", q.length, 4);
            check(trial, "qx", q[0], axis == Trial.Axis.PITCH ? s : 0);
            check(trial, "qy", q[1], axis == Trial.Axis.YAW ? s : 0);
            check(trial, "qz", q[2], axis == Trial.Axis.ROLL ? s : 0);
            check(trial, "qw", q[3], angle == 0 ? 1 : 0.9659258263);
        }
    }

    public static void main(String[] args) {
        for (Trial.Mode mode : Trial.Mode.values()) {
            for (Trial.Axis axis : Trial.Axis.values()) {
                if (axis == Trial.Axis.LEVEL || mode == Trial.Mode.ANCHORS) {
                    row(axis, mode, false, 0, 0, 0);
                    row(axis, mode, true, 0, 0, 0);
                } else {
                    row(axis, mode, false, -30, 0, 30);
                    row(axis, mode, true, 30, 0, -30);
                }
            }
        }
    }
}
