// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.room;

import android.app.Activity;
import android.app.PendingIntent;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.util.Size;

import java.util.ArrayList;
import java.util.List;
import java.util.function.Consumer;

import metavr.app.ActivityExt;
import metavr.app.volumetricwindow.VolumetricWindowInfo;
import metavr.app.volumetricwindow.VolumetricWindowManager;
import metavr.app.volumetricwindow.VolumetricWindowPlacementParams;
import metavr.app.volumetricwindow.VolumetricWindowTransaction;
import metavr.graphics.Extent3f;
import metavr.graphics.Pose;
import metavr.graphics.Vector3f;
import metavr.graphics.Vector4f;
import metavr.view.VolumetricWindowToken;

/**
 * Two optional Android activity windows beside the OpenXR board. Main thread only.
 * A returned token means the OS added a window. Neither the requested pose nor
 * the target app's willingness to show content in that window is guaranteed.
 */
public final class HostedPanels {
    private static final String TAG = "PtbHosted";
    private final Activity activity;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Child[] slots = new Child[2];
    private final List<VolumetricWindowToken> pendingRemoval = new ArrayList<>();
    private VolumetricWindowManager manager;
    private VolumetricWindowManager.OnWindowChangeListener watcher;
    private long watchGeneration;
    private List<?> lastWindows = List.of();
    private Runnable countChanged = () -> {};
    private boolean closing;

    public HostedPanels(Activity activity) {
        this.activity = activity;
    }

    /** Includes reserved slots while an activity launch is pending. */
    public int count() {
        return (slots[0] == null ? 0 : 1) + (slots[1] == null ? 0 : 1);
    }

    public void setOnCountChanged(Runnable listener) { countChanged = listener; }

    /** Takes ownership of a one-shot, immutable activity PendingIntent from the launcher. */
    public void open(PendingIntent intent, Consumer<Boolean> result) {
        if (closing || count() == slots.length || activity.isFinishing() || activity.isDestroyed()) {
            intent.cancel();
            result.accept(false);
            return;
        }
        int slot = slots[0] == null ? 0 : 1;
        Child child = new Child(slot, intent, result);
        slots[slot] = child;
        try {
            if (metavr.os.Build.Version.getApiVersion() < 207)
                throw new IllegalStateException("Hosted windows require Meta VR OS API 207");
            VolumetricWindowToken parent = ActivityExt.getVolumetricWindowToken(activity);
            if (parent == null) throw new IllegalStateException("Immersive window has no token");
            // Each getHostedManager() creates a new owner. Keep one for the activity.
            if (manager == null) {
                VolumetricWindowManager service = activity.getSystemService(VolumetricWindowManager.class);
                manager = service == null ? null : service.getHostedManager();
                if (manager == null) throw new IllegalStateException("Hosted windows unavailable");
            }
            watch();
            // The public v207 transaction API has no live orientation setter.
            float x = slot == 0 ? -1.10f : 1.10f;
            float halfYaw = (float) Math.atan2(-x, 1.35) / 2;
            Pose pose = new Pose(new Vector4f(0, (float) Math.sin(halfYaw), 0, (float) Math.cos(halfYaw)),
                    new Vector3f(x, 0, -1.35f));
            VolumetricWindowPlacementParams params = new VolumetricWindowPlacementParams.Builder()
                    .setParentWindowToken(parent)
                    .setPendingIntent(intent)
                    .setRequestedSurfaceSize(new Size(1280, 800))
                    .setRequestedBounds(new Extent3f(0.84f, 0.525f, 0.005f))
                    .setRequestedPose(pose)
                    .build();
            handler.postDelayed(child.timeout, 8_000);
            manager.addWindow(params, activity.getMainExecutor(), child);
        } catch (RuntimeException | LinkageError error) {
            Log.w(TAG, "Activity hosting unavailable", error);
            child.reject();
        }
        countChanged.run();
    }

    public void closeAll() {
        if (closing) return;
        closing = true;
        try {
            stopWatching();
            for (VolumetricWindowToken token : new ArrayList<>(pendingRemoval))
                if (remove(token)) pendingRemoval.remove(token);
            for (Child child : slots) {
                if (child == null) continue;
                if (child.token == null) child.reject();
                else if (remove(child.token)) slots[child.slot] = null;
                // Keep a denied removal in its slot so another Close can retry.
            }
            countChanged.run();
        } finally {
            closing = false;
        }
    }

    private boolean remove(VolumetricWindowToken token) {
        try {
            manager.applyTransaction(new VolumetricWindowTransaction.Builder().remove(token).build());
            return true;
        } catch (RuntimeException | LinkageError error) {
            Log.w(TAG, "Could not remove hosted window", error);
            return false;
        }
    }

    // Some builds may not deliver a tree of hosted windows. Only a token that
    // previously appeared in a snapshot can be retired from its disappearance.
    private void watch() {
        if (watcher != null) return;
        long generation = ++watchGeneration;
        try {
            watcher = windows -> {
                // A notification queued before Close can arrive after reopening.
                if (watcher == null || generation != watchGeneration || windows == null) return;
                lastWindows = windows;
                for (Child child : slots) {
                    if (child == null || child.token == null) continue;
                    if (contains(windows, child.token)) child.seen = true;
                    else if (child.seen) slots[child.slot] = null;
                }
                countChanged.run();
            };
            manager.addOnWindowChangeListener(activity, activity.getMainExecutor(), watcher);
        } catch (RuntimeException | LinkageError error) {
            watcher = null;
            Log.w(TAG, "Window updates unavailable", error);
        }
    }

    private static boolean contains(List<?> windows, VolumetricWindowToken token) {
        for (Object value : windows) {
            if (!(value instanceof VolumetricWindowInfo info)) continue;
            if (token.equals(info.getVolumetricWindowToken())) return true;
            if (info.getChildren() != null && contains(info.getChildren(), token)) return true;
        }
        return false;
    }

    private void stopWatching() {
        if (watcher == null) return;
        ++watchGeneration;
        try {
            manager.removeOnWindowChangeListener(activity, watcher);
        } catch (RuntimeException | LinkageError error) {
            Log.w(TAG, "Unable to unregister window updates", error);
        }
        watcher = null;
        lastWindows = List.of();
    }

    private final class Child implements VolumetricWindowManager.VolumetricWindowPlacementCallback {
        final int slot;
        final PendingIntent intent;
        final Consumer<Boolean> result;
        VolumetricWindowToken token;
        boolean seen;
        final Runnable timeout = () -> {
            Log.w(TAG, "Activity placement timed out");
            reject();
        };

        Child(int slot, PendingIntent intent, Consumer<Boolean> result) {
            this.slot = slot;
            this.intent = intent;
            this.result = result;
        }

        @Override public void onSuccess(VolumetricWindowToken added) {
            if (added == null) {
                reject();
                return;
            }
            if (slots[slot] != this || token != null || activity.isFinishing() || activity.isDestroyed()) {
                // A late success still creates a real window. Never touch the replacement's slot.
                if (!added.equals(token) && !remove(added)) pendingRemoval.add(added);
                reject();
                return;
            }
            handler.removeCallbacks(timeout);
            token = added;
            seen = contains(lastWindows, token);
            result.accept(true);
        }

        @Override public void onFailure(int code, String message) {
            Log.w(TAG, "Activity placement declined (" + code + ")");
            reject();
        }

        void reject() {
            if (slots[slot] != this || token != null) return;
            handler.removeCallbacks(timeout);
            intent.cancel();
            slots[slot] = null;
            result.accept(false);
            countChanged.run();
        }
    }
}
