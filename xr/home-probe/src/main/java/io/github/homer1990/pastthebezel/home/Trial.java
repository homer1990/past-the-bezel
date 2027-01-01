// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.home;

/** One immutable request. Coordinates follow metavr.graphics.Pose (+Y up, -Z forward). */
final class Trial {
    enum Axis { ROLL, PITCH, YAW, LEVEL }
    enum Mode { POSE, BOTH, ANCHORS }
    enum Content { SURFACE, ACTIVITY }

    final Axis axis;
    final Mode mode;
    final boolean reverse;
    final int slot;
    final Content content;

    Trial(Axis axis, Mode mode, boolean reverse, int slot) {
        this(axis, mode, reverse, slot, Content.SURFACE);
    }

    Trial(Axis axis, Mode mode, boolean reverse, int slot, Content content) {
        this.axis = axis;
        this.mode = mode;
        this.reverse = reverse;
        this.slot = slot;
        this.content = content;
    }

    int degrees() {
        return mode == Mode.ANCHORS || axis == Axis.LEVEL ? 0 : (slot - 1) * (reverse ? -30 : 30);
    }

    String label() {
        if (mode == Mode.ANCHORS) return "Anchor only";
        return (degrees() > 0 ? "+" : "") + degrees() + "°";
    }

    float[] quaternion() {
        double half = Math.toRadians(degrees()) / 2;
        float s = (float) Math.sin(half);
        return new float[]{axis == Axis.PITCH ? s : 0, axis == Axis.YAW ? s : 0,
                           axis == Axis.ROLL ? s : 0, (float) Math.cos(half)};
    }

    // Requested card width 40 cm, height 25 cm. Allow clearance even at ±30°.
    float x() { return (slot - 1) * 0.51f; }
    float y() { return 0.36f; }
    float z() { return -1.5f; }

    @Override public String toString() {
        return "Slot " + (slot + 1) + " / " + content + " / " + mode + (mode == Mode.ANCHORS ? "" :
                " / " + axis + " " + label() + " / m (" + x() + ", " + y() + ", " + z() + ")");
    }
}
