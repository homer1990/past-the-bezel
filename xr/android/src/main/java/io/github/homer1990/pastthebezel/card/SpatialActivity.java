// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.card;

import android.app.NativeActivity;
import android.app.PendingIntent;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.util.Log;

/** Native OpenXR viewer. The native thread calls back after closing its session. */
public final class SpatialActivity extends NativeActivity {
    public void returnToPanel() {
        runOnUiThread(() -> {
            Intent panel = new Intent(this, PanelActivity.class)
                    .setAction(Intent.ACTION_MAIN)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            PendingIntent launch = PendingIntent.getActivity(this, 0, panel,
                    PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
            // Horizon OS opens the window once Home is ready to host it.
            Intent home = new Intent(Intent.ACTION_MAIN)
                    .addCategory(Intent.CATEGORY_HOME)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                    .putExtra("extra_launch_in_home_pending_intent", launch);
            try {
                startActivity(home);
            } catch (ActivityNotFoundException | SecurityException error) {
                Log.w("PastTheBezel", "Cannot reopen the Home panel", error);
            }
        });
    }
}
