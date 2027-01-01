// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.home;

public final class FailureTextTest {
    public static void main(String[] args) {
        Throwable root = new SecurityException("No host token\n    at internal.frame");
        String text = FailureText.describe(new RuntimeException("Adding window failed", root));
        if (!text.equals("RuntimeException · Adding window failed → SecurityException · No host token"))
            throw new AssertionError(text);
        if (!FailureText.describe(new IllegalStateException()).equals("IllegalStateException"))
            throw new AssertionError("Missing throwable type");
        Throwable a = new RuntimeException("a");
        Throwable b = new RuntimeException("b", a);
        a.initCause(b);
        if (FailureText.describe(a).length() > 200) throw new AssertionError("Unbounded cause chain");
    }
}
