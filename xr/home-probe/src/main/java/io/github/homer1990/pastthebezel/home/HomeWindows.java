// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.home;

import android.app.Activity;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.util.Log;
import android.util.Size;
import android.view.SurfaceControlViewHost;
import android.widget.Toast;

import java.util.ArrayList;
import java.util.List;

import metavr.app.ActivityExt;
import metavr.app.volumetricwindow.VolumetricWindowLayoutParams;
import metavr.app.volumetricwindow.VolumetricWindowManager;
import metavr.app.volumetricwindow.VolumetricWindowManager.VolumetricWindowPlacementCallback;
import metavr.app.volumetricwindow.VolumetricWindowPlacementParams;
import metavr.app.volumetricwindow.VolumetricWindowTransaction;
import metavr.graphics.Extent3f;
import metavr.graphics.Pose;
import metavr.graphics.Vector3f;
import metavr.graphics.Vector4f;
import metavr.view.VolumetricWindowToken;

/** Only this class references the v207 window API. Load it after checking the OS. */
final class HomeWindows implements HomeActivity.Windows {
    private static final int WIDTH = 640, HEIGHT = 400;
    private static final String TAG = "PtbHome";
    private final Activity parent;
    private final VolumetricWindowManager manager;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Child[] children = new Child[3];
    private final HomeActivity.Results results;
    private final List<VolumetricWindowToken> pendingRemoval = new ArrayList<>();

    static int version() {
        return metavr.os.Build.Version.getApiVersion();
    }

    HomeWindows(Activity parent, HomeActivity.Results results) {
        this.parent = parent;
        this.results = results;
        manager = parent.getSystemService(VolumetricWindowManager.class);
        if (manager == null) throw new IllegalStateException("Window manager unavailable");
    }

    private static VolumetricWindowLayoutParams anchor(int slot) {
        // Keep the control positions distinct even if Home ignores requested poses.
        final long start = VolumetricWindowLayoutParams.GRAVITY_START;
        final long end = VolumetricWindowLayoutParams.GRAVITY_END;
        final long top = VolumetricWindowLayoutParams.GRAVITY_TOP;
        final long bottom = VolumetricWindowLayoutParams.GRAVITY_BOTTOM;
        return new VolumetricWindowLayoutParams.Builder()
                .setAttachFrom(slot == 0 ? end : slot == 1 ? bottom : start)
                .setAttachTo(slot == 0 ? start : slot == 1 ? top : end)
                .build();
    }

    @Override public void place(Trial trial) {
        int i = trial.slot;
        if (children[i] != null) return;
        Child child = new Child(trial);
        children[i] = child;
        try {
            child.open();
        } catch (RuntimeException | LinkageError error) {
            child.failed(HomeActivity.explain(error));
        }
    }

    private void removeWindow(VolumetricWindowToken token) {
        try {
            manager.applyTransaction(new VolumetricWindowTransaction.Builder().remove(token).build());
        } catch (RuntimeException | LinkageError error) {
            Log.w(TAG, "Child removal · " + HomeActivity.explain(error));
            if (pendingRemoval.isEmpty() && !parent.isFinishing() && !parent.isDestroyed()) {
                Toast.makeText(parent, "Home could not remove a card. Tap Clear to retry.",
                        Toast.LENGTH_LONG).show();
            }
            pendingRemoval.add(token);
        }
    }

    @Override public void clear() {
        List<VolumetricWindowToken> retry = new ArrayList<>(pendingRemoval);
        pendingRemoval.clear();
        for (VolumetricWindowToken token : retry) removeWindow(token);
        for (Child child : children) {
            if (child == null) continue;
            children[child.trial.slot] = null;
            child.remove();
        }
    }

    private final class Child implements VolumetricWindowPlacementCallback {
        private final Trial trial;
        private SurfaceControlViewHost host;
        private SurfaceControlViewHost.SurfacePackage surface;
        private VolumetricWindowToken token;
        private final Runnable timeout = () -> failed("No response after 10 s");

        Child(Trial trial) { this.trial = trial; }

        @SuppressWarnings("deprecation")
        void open() {
            VolumetricWindowToken root = ActivityExt.getVolumetricWindowToken(parent);
            if (root == null) throw new IllegalStateException("No Home window token. Retry once visible.");

            // Display-only surfaces. Each gets the same pixels and no simulated tilt.
            host = new SurfaceControlViewHost(parent, parent.getDisplay(), (IBinder) null);
            host.setView(new CardView(parent), WIDTH, HEIGHT);
            surface = host.getSurfacePackage();
            if (surface == null) throw new IllegalStateException("Missing card surface");
            VolumetricWindowPlacementParams.Builder request = new VolumetricWindowPlacementParams.Builder()
                    .setParentWindowToken(root)
                    .setSurfacePackage(surface)
                    .setRequestedSurfaceSize(new Size(WIDTH, HEIGHT));
            if (trial.mode != Trial.Mode.ANCHORS) {
                float[] q = trial.quaternion();
                request.setRequestedPose(new Pose(new Vector4f(q[0], q[1], q[2], q[3]),
                        new Vector3f(trial.x(), trial.y(), trial.z())));
                request.setRequestedBounds(new Extent3f(0.40f, 0.25f, 0.005f));
            }
            if (trial.mode != Trial.Mode.POSE) request.setLayoutParams(anchor(trial.slot));
            handler.postDelayed(timeout, 10_000);
            manager.addWindow(request.build(), parent.getMainExecutor(), this);
        }

        @Override public void onSuccess(VolumetricWindowToken added) {
            handler.removeCallbacks(timeout);
            if (added == null) {
                failed("Missing child window token");
                return;
            }
            token = added;
            // A delayed success from a cleared or timed-out run still owns a window.
            if (children[trial.slot] != this) {
                remove();
                return;
            }
            results.show(trial.slot, "Created", true);
        }

        @Override public void onFailure(int code, String message) {
            String name = code == ERROR_INVALID_PARENT ? "Invalid parent"
                    : code == ERROR_INVALID_PARAMS ? "Invalid request"
                    : code == ERROR_POLICY_VIOLATION ? "Policy denied"
                    : code == ERROR_NON_HOSTED_MANAGER ? "Hosted manager required"
                    : code == ERROR_SURFACE_PACKAGE_PLACEMENT_FAILURE ? "Surface rejected"
                    : code == ERROR_ACTIVITY_LAUNCH_FAILURE ? "Activity launch failed"
                    : "Placement failed";
            failed(name + " (" + code + ")" + (message == null || message.isEmpty() ? "" : " · " + message));
        }

        void failed(String reason) {
            if (children[trial.slot] != this) return;
            children[trial.slot] = null;
            remove();
            results.show(trial.slot, reason, false);
        }

        void remove() {
            handler.removeCallbacks(timeout);
            if (token != null) {
                removeWindow(token);
                token = null;
            }
            if (surface != null) {
                surface.release();
                surface = null;
            }
            if (host != null) {
                host.release();
                host = null;
            }
        }
    }
}
