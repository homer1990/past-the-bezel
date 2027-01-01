// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.home;

/** Keep the Android wrapper and the underlying reason visible on the headset. */
public final class FailureText {
    private FailureText() {}

    public static String describe(Throwable error) {
        StringBuilder text = new StringBuilder();
        // Remote exceptions can include a multiline stack trace. Keep the report concise.
        for (int i = 0; error != null && i < 6; ++i, error = error.getCause()) {
            if (i != 0) text.append(" → ");
            text.append(error.getClass().getSimpleName());
            String message = error.getMessage();
            if (message == null) continue;
            String first = message.trim().split("[\\r\\n]", 2)[0];
            if (!first.isEmpty()) {
                text.append(" · ").append(first.length() > 240 ? first.substring(0, 240) + "…" : first);
            }
        }
        return text.toString();
    }
}
