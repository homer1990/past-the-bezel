// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.home;

import android.annotation.TargetApi;
import android.app.Activity;
import android.os.Build;
import android.os.IBinder;
import android.view.AttachedSurfaceControl;
import android.view.Display;
import android.view.SurfaceControlViewHost;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.window.InputTransferToken;

/** Even a display-only card needs a host input token when setView creates its input channel. */
public final class HostSurface {
    private static final Object TOKEN_VIEW = new Object();

    private HostSurface() {}

    public static SurfaceControlViewHost create(Activity activity) {
        View decor = activity.getWindow().getDecorView();
        if (!decor.isAttachedToWindow())
            throw new IllegalStateException("Activity window is not attached");
        Display display = decor.getDisplay();
        if (display == null) throw new IllegalStateException("Activity window has no display");
        if (Build.VERSION.SDK_INT >= 35) return Api35.create(activity, display, decor);
        return legacyHost(activity, display, decor);
    }

    @SuppressWarnings("deprecation")
    private static SurfaceControlViewHost legacyHost(Activity activity, Display display, View decor) {
        // SurfaceView exposes the containing window's input token once attached.
        // Keep one invisible view per activity, with no static reference to the activity.
        SurfaceView source = decor.findViewWithTag(TOKEN_VIEW);
        if (source == null) {
            source = new SurfaceView(activity);
            source.setTag(TOKEN_VIEW);
            source.setVisibility(View.INVISIBLE);
            activity.addContentView(source, new ViewGroup.LayoutParams(1, 1));
        }
        if (!source.isAttachedToWindow())
            throw new IllegalStateException("Input token view is not attached");
        IBinder token = source.getHostToken();
        if (token == null) throw new IllegalStateException("SurfaceView has no host input token");
        return new SurfaceControlViewHost(activity, display, token);
    }

    @TargetApi(35)
    private static final class Api35 {
        static SurfaceControlViewHost create(Activity activity, Display display, View decor) {
            AttachedSurfaceControl root = decor.getRootSurfaceControl();
            if (root == null) throw new IllegalStateException("Activity window has no root surface");
            InputTransferToken token = root.getInputTransferToken();
            if (token == null) throw new IllegalStateException("Root surface has no input transfer token");
            return new SurfaceControlViewHost(activity, display, token);
        }
    }
}
