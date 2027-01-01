// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.home;

import android.content.Context;
import android.content.pm.ApplicationInfo;

import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.Executor;
import java.util.concurrent.Executors;

/** A single debug report in files/home-test.txt, readable through adb run-as. */
final class ProbeReport {
    private static final Executor WRITER = Executors.newSingleThreadExecutor();
    // Only the writer touches active and mode. Late callbacks from a previous
    // activity cannot append to the new report or close its writer.
    private static ProbeReport active;
    private int mode = Context.MODE_PRIVATE;
    private final Context app;

    ProbeReport(Context context) {
        boolean debug = (context.getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0;
        app = debug ? context.getApplicationContext() : null;
        if (app != null) WRITER.execute(() -> active = this);
    }

    void line(String text) {
        if (app == null) return;
        WRITER.execute(() -> {
            if (active != this) return;
            try (FileOutputStream output = app.openFileOutput("home-test.txt", mode)) {
                output.write((text + "\n").getBytes(StandardCharsets.UTF_8));
                mode = Context.MODE_APPEND;
            } catch (IOException | RuntimeException ignored) {
                // Storage can be unavailable. The on-screen test still works.
            }
        });
    }

    void close() {
        if (app != null) WRITER.execute(() -> {
            if (active == this) active = null;
        });
    }
}
