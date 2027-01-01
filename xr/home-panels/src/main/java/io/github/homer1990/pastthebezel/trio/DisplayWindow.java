// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.trio;

import android.app.Activity;
import android.os.Handler;
import android.os.Looper;
import android.util.Size;
import android.view.SurfaceControlViewHost;

import io.github.homer1990.pastthebezel.home.FailureText;
import io.github.homer1990.pastthebezel.home.HostSurface;
import metavr.app.ActivityExt;
import metavr.app.volumetricwindow.VolumetricWindowLayoutParams;
import metavr.app.volumetricwindow.VolumetricWindowManager;
import metavr.app.volumetricwindow.VolumetricWindowPlacementParams;
import metavr.app.volumetricwindow.VolumetricWindowTransaction;
import metavr.graphics.Extent3f;
import metavr.graphics.Pose;
import metavr.graphics.Vector3f;
import metavr.graphics.Vector4f;
import metavr.view.VolumetricWindowToken;

/** One child of A. Serialize add/remove calls and keep only the latest unsubmitted pose. */
final class DisplayWindow {
    interface Listener { void update(String message, boolean error); }
    private final Activity parent;
    private final String letter;
    private final int accent;
    private final Listener listener;
    private final VolumetricWindowManager manager;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable submit = this::submitLatest;
    private Entry current;
    private Orientation next;
    private boolean anchored;

    DisplayWindow(Activity parent, String letter, int accent, Listener listener) {
        this.parent = parent;
        this.letter = letter;
        this.accent = accent;
        this.listener = listener;
        if (metavr.os.Build.Version.getApiVersion() < 207)
            throw new IllegalStateException("Linked display needs Meta OS API 207");
        manager = parent.getSystemService(VolumetricWindowManager.class);
        if (manager == null) throw new IllegalStateException("Home window manager unavailable");
    }

    void show(Orientation pose, boolean anchor) {
        next = pose;
        anchored = anchor;
        listener.update("Requesting linked display…", false);
        handler.removeCallbacks(submit);
        if (current == null) {
            handler.postDelayed(submit, 140);
        } else if (current.token != null) {
            retire();
        } else {
            // The token is not known yet. A second request here could create two children.
            current.superseded = true;
            if (current.timedOut)
                listener.update("Still waiting for Home. Reopen A if this persists.", true);
        }
    }

    void close() {
        next = null;
        handler.removeCallbacks(submit);
        if (current == null) return;
        current.superseded = true;
        if (current.token != null) retire();
        else current.release();
    }

    private void submitLatest() {
        if (next == null || current != null || parent.isDestroyed() || parent.isFinishing()) return;
        Orientation pose = next;
        next = null;
        Entry entry = new Entry();
        current = entry;
        try {
            entry.open(pose);
        } catch (RuntimeException | LinkageError failure) {
            entry.failed(entry.step + " · " + FailureText.describe(failure));
        }
    }

    private void retire() {
        Entry old = current;
        try {
            manager.applyTransaction(new VolumetricWindowTransaction.Builder().remove(old.token).build());
        } catch (RuntimeException | LinkageError failure) {
            next = null;
            listener.update("Removal failed · " + FailureText.describe(failure), true);
            if (parent.isFinishing() || parent.isDestroyed()) old.release();
            return; // Hold the token for a retry. Never accumulate windows after a denial.
        }
        old.release();
        current = null;
        if (next != null) handler.postDelayed(submit, 250);
    }

    private final class Entry implements VolumetricWindowManager.VolumetricWindowPlacementCallback {
        private SurfaceControlViewHost host;
        private SurfaceControlViewHost.SurfacePackage surface;
        private VolumetricWindowToken token;
        private String step = "Parent";
        private boolean superseded, timedOut;
        private final Runnable timeout = () -> {
            if (current != this || token != null) return;
            timedOut = true;
            boolean report = !superseded || next != null;
            superseded = true;
            next = null;
            release();
            if (report) listener.update("No reply after 10 s. Reopen A to retry.", true);
        };

        void open(Orientation pose) {
            VolumetricWindowToken root = ActivityExt.getVolumetricWindowToken(parent);
            if (root == null) throw new IllegalStateException("Wait for A to appear and retry");
            step = "Android host";
            host = HostSurface.create(parent);
            step = "Card view";
            host.setView(new TrioCard(parent, letter, accent), 960, 600);
            surface = host.getSurfacePackage();
            if (surface == null) throw new IllegalStateException("Missing surface");
            step = "Placement";
            float[] q = pose.quaternion(), p = pose.center();
            VolumetricWindowPlacementParams.Builder builder = new VolumetricWindowPlacementParams.Builder()
                    .setParentWindowToken(root)
                    .setSurfacePackage(surface)
                    .setRequestedSurfaceSize(new Size(960, 600))
                    .setRequestedBounds(new Extent3f(Orientation.WIDTH, Orientation.HEIGHT, 0.005f))
                    .setRequestedPose(new Pose(new Vector4f(q[0], q[1], q[2], q[3]),
                            new Vector3f(p[0], p[1], p[2])));
            if (anchored) builder.setLayoutParams(new VolumetricWindowLayoutParams.Builder()
                    .setAttachFrom(VolumetricWindowLayoutParams.GRAVITY_START)
                    .setAttachTo(VolumetricWindowLayoutParams.GRAVITY_END).build());
            handler.postDelayed(timeout, 10_000);
            manager.addWindow(builder.build(), parent.getMainExecutor(), this);
        }

        @Override public void onSuccess(VolumetricWindowToken added) {
            handler.removeCallbacks(timeout);
            if (added == null) {
                failed("Missing display token");
                return;
            }
            token = added;
            if (superseded || parent.isFinishing() || parent.isDestroyed()) {
                retire();
                return;
            }
            listener.update("Created · Check the outer edge of the linked A", false);
        }

        @Override public void onFailure(int code, String message) {
            failed("Home " + code + (message == null ? " · Request rejected" : " · " + message));
        }

        void failed(String reason) {
            handler.removeCallbacks(timeout);
            if (current != this) return;
            release();
            current = null;
            if (next != null) handler.postDelayed(submit, 250);
            else if (!superseded) listener.update(reason, true);
        }

        void release() {
            if (surface != null) {
                surface.release();
                surface = null;
            }
            if (host != null) {
                try { host.release(); }
                catch (RuntimeException | LinkageError ignored) { /* Partially attached view. */ }
                host = null;
            }
        }
    }
}
