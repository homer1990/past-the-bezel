// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.trio;

import static io.github.homer1990.pastthebezel.trio.Orientation.Axis.*;
import static io.github.homer1990.pastthebezel.trio.Orientation.LEVEL;

public final class GripTest {
    private static void check(boolean ok, String label) {
        if (!ok) throw new AssertionError(label);
    }

    private static void targets() {
        float[] edges = {0, 0.2f, 0.8f, 1};
        for (float edge : edges) {
            for (float other : edges) check(Grip.hit(edge, other) == ROLL, "corner priority");
            check(Grip.hit(0.5f, edge) == PITCH, "top and bottom tilt X");
            check(Grip.hit(edge, 0.5f) == YAW, "sides tilt Y");
        }
        check(Grip.hit(0.201f, 0.799f) == null, "interior");
        Grip g = new Grip(LEVEL);
        g.down(-1, 0, 0);
        g.down(1, -0.01f, 0.1f);
        g.down(2, 0.1f, 1.01f);
        g.down(3, Float.NaN, 0.1f);
        g.down(4, 0.4f, Float.POSITIVE_INFINITY);
        check(!g.active() && g.axis() == null, "bad down");
    }

    private static void pinned() {
        Grip g = new Grip(LEVEL);
        g.down(6, 0.33f, 0.4f);
        check(g.active() && g.axis() == null, "pin only");
        g.move(6, 0.9f, 0.1f);
        g.up(6);
        check(!g.active() && g.pivotX() == 0.33f && g.pivotY() == 0.4f, "single tap pins");
        g.down(6, 0.9f, 0.4f);
        g.move(6, 1.15f, 0.1f);
        Orientation expected = LEVEL.around(YAW, 30, 0.33f, 0.4f);
        check(g.axis() == YAW && g.preview().degrees(YAW) == 30, "side and outside travel");
        check(java.util.Arrays.equals(expected.center(), g.preview().center()), "off-center pivot");
        check(g.applied() == LEVEL, "pending until release");
        Orientation next = g.preview();
        g.up(6);
        check(g.applied() == next && !g.active(), "committed reference");
        g.down(12, 0.61f, 0.6f);
        g.down(7, 0.5f, 0.1f);
        g.move(7, 0.5f, 0.6f);
        g.cancel();
        check(!g.active() && g.axis() == null && g.applied() == next && g.preview() == next,
                "cancel rolls back");
        check(g.pivotX() == 0.33f && g.pivotY() == 0.4f, "cancel restores pin");
    }

    private static void contacts() {
        Grip g = new Grip(LEVEL);
        g.down(8, 0.4f, 0.3f);
        g.down(8, 0.2f, 0.8f);
        g.down(2, 0.5f, 0.9f);
        g.down(1, 0.05f, 0.9f);
        g.move(1, 0.9f, 0.1f);
        g.move(8, 0.38f, 0.33f);
        g.up(1);
        check(g.axis() == PITCH && g.preview() == LEVEL, "third and duplicate contacts ignored");
        g.move(2, 0.1f, 0.65f);
        check(g.preview().degrees(PITCH) == 30, "upward tilt, axis stays locked");
        g.up(2);
        check(g.active() && g.axis() == null && g.applied().degrees(PITCH) == 30, "pin retained");
        g.down(22, 0.09f, 0.4f);
        g.move(22, -0.16f, 0.55f);
        g.up(8);
        check(g.active() && g.axis() == YAW && g.applied().degrees(YAW) == 0, "pin lifted first");
        g.down(3, 0.4f, 0.6f);
        g.move(22, -0.41f, 0.55f);
        g.up(22);
        g.up(22);
        check(!g.active() && g.applied().degrees(PITCH) == 30 && g.applied().degrees(YAW) == -60,
                "release order and non-accumulating travel");
        check(g.pivotX() == 0.4f && g.pivotY() == 0.3f, "fixed pivot");
    }

    private static void corners() {
        Grip g = new Grip(LEVEL);
        check(g.pivotX() == 0.5f && g.pivotY() == 0.5f, "default center");
        g.down(0, 0.875f, 0.125f);
        g.move(0, 0.265625f, -0.1f);
        check(g.preview().degrees(ROLL) == 90, "aspect-correct CCW");
        g.move(0, 0.875f, 0.125f);
        check(g.preview() == LEVEL, "return to origin");
        g.move(0, 0.734375f, 1.1f);
        g.up(0);
        check(g.applied().degrees(ROLL) == -90, "clockwise");
        g = new Grip(LEVEL.withDegrees(ROLL, 170));
        g.down(9, 0.1f, 0.1f);
        g.move(9, 0.1f, 0.9f);
        check(g.preview().degrees(ROLL) == -126, "wrap past 180");
        g.cancel();
        g.down(4, 0.1f, 0.1f);
        g.move(4, 0.9f, 0.9f);
        g.up(4);
        check(!g.active() && g.applied().degrees(ROLL) == 170, "sparse pivot crossing");
        g.down(5, 0.9f, 0.9f);
        g.move(5, 0.51f, 0.5f);
        check(!g.active() && g.preview() == g.applied(), "ambiguous angle");
    }

    private static void noise() {
        Grip g = new Grip(LEVEL);
        g.down(9, 0.5f, 0.1f);
        for (int i = 0; i < 50; ++i) g.move(9, 0.59f, 0.1f + (i % 3 - 1) * 0.01f);
        g.move(9, Float.NaN, 0.9f);
        g.move(9, 0.4f, Float.NEGATIVE_INFINITY);
        g.up(9);
        check(g.applied() == LEVEL, "noise does not commit");
        g.down(6, 0.1f, 0.3f);
        g.move(6, Float.MAX_VALUE, 0.4f);
        g.up(6);
        Orientation limited = g.applied();
        check(limited.degrees(YAW) == 70, "extreme drag saturates");
        g.down(6, 0.9f, 0.4f);
        g.move(6, 1.4f, 0.4f);
        g.up(6);
        check(g.applied() == limited, "limit does not duplicate commit");
    }

    public static void main(String[] args) {
        targets();
        pinned();
        contacts();
        corners();
        noise();
        System.out.println("PASS grip hit targets, pinning, two contacts, roll, limits, cancellation and jitter");
    }
}
