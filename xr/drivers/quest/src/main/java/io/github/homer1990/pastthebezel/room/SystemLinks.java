// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.room;

import android.app.Activity;
import android.content.Intent;
import android.util.Log;

/** Public Horizon shortcuts. No arbitrary intent data from other apps. */
final class SystemLinks {
    private static final String SHELL = "com.oculus.vrshell";
    private record Link(String name, String target, String uri) {}
    private static final Link[] LINKS = {
        new Link("Browser", "browser", "https://github.com/homer1990/past-the-bezel"),
        new Link("Files", "file-manager", ""),
        new Link("Settings", "settings", ""),
        new Link("Store", "store", ""),
        new Link("Hand tracking", "settings", "/hands"),
        new Link("Downloads", "file-manager", "/downloads/"),
        new Link("Media", "file-manager", "/media/"),
        new Link("Report a bug", "bug_report", "")
    };

    private SystemLinks() {}

    static String[] names() {
        String[] result = new String[LINKS.length];
        for (int i = 0; i < LINKS.length; i++) result[i] = LINKS[i].name();
        return result;
    }

    static boolean open(Activity activity, int index) {
        if (index < 0 || index >= LINKS.length) return false;
        Link link = LINKS[index];
        try {
            Intent intent = activity.getPackageManager().getLaunchIntentForPackage(SHELL);
            if (intent == null) return false;
            intent.putExtra("intent_data", "systemux://" + link.target());
            if (!link.uri().isEmpty()) intent.putExtra("uri", link.uri());
            activity.startActivity(intent);
            return true;
        } catch (RuntimeException error) {
            Log.w("PastTheBezel", "Horizon declined " + link.name(), error);
            return false;
        }
    }
}
