// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

package io.github.homer1990.pastthebezel.card;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.res.AssetFileDescriptor;
import android.content.res.ColorStateList;
import android.graphics.Matrix;
import android.graphics.SurfaceTexture;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.media.MediaPlayer;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.Surface;
import android.view.TextureView;
import android.view.View;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import java.io.IOException;

import static android.view.ViewGroup.LayoutParams.MATCH_PARENT;
import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;

/** A resizable Home window. Android delivers pointer and hand taps as touch events. */
public final class PanelActivity extends Activity implements TextureView.SurfaceTextureListener {
    private static final int NAVY = 0xff0d1726, TILE = 0xff192b40, PAPER = 0xffebf4f9;
    private static final int MINT = 0xff58e5c1, CORAL = 0xffff765e;
    private static final String[] AXES = {"Tilt X", "Tilt Y", "Rotation"};
    private static final int[] LIMIT = {60, 60, 180};
    private final int[] angle = new int[3];
    private final SeekBar[] sliders = new SeekBar[3];
    private TextureView video;
    private TextView status;
    private Button playback;
    private MediaPlayer player;
    private Surface surface;
    private boolean active, prepared, paused;
    private int position;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        SharedPreferences prefs = getPreferences(MODE_PRIVATE);
        for (int i = 0; i < angle.length; i++) {
            String key = "axis" + i;
            int value = state == null ? prefs.getInt(key, 0) : state.getInt(key);
            angle[i] = Math.max(-LIMIT[i], Math.min(LIMIT[i], value));
        }
        paused = state == null ? prefs.getBoolean("paused", false) : state.getBoolean("paused");
        position = state == null ? prefs.getInt("position", 0) : state.getInt("position");

        LinearLayout root = row();
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(NAVY);
        LinearLayout header = row();
        TextView title = label("Hinge 3D · Video preview", 22, PAPER);
        header.addView(title, new LinearLayout.LayoutParams(0, MATCH_PARENT, 1));
        playback = button(paused ? "Resume" : "Pause", CORAL, v -> togglePlayback());
        Button reset = button("Reset", TILE, v -> {
            for (SeekBar slider : sliders) slider.setProgress(0);
        });
        reset.setContentDescription("Reset all three angles");
        Button immersive = button("Open in 3D", MINT, v -> openIn3D());
        Button[] actions = {playback, reset, immersive};
        for (Button action : actions) header.addView(action);
        root.addView(header, MATCH_PARENT, dp(56));

        FrameLayout stage = new FrameLayout(this);
        stage.setBackground(shape(0xff070e19, 18));
        video = new TextureView(this);
        video.setOpaque(false);
        video.setSurfaceTextureListener(this);
        video.setContentDescription("Motion test with a clockwise marker and an upward arrow");
        FrameLayout.LayoutParams picture = new FrameLayout.LayoutParams(MATCH_PARENT, MATCH_PARENT);
        picture.setMargins(dp(10), dp(10), dp(10), dp(10));
        stage.addView(video, picture);
        status = label("Loading motion test…", 18, PAPER);
        status.setGravity(Gravity.CENTER);
        status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        stage.addView(status, MATCH_PARENT, MATCH_PARENT);
        LinearLayout.LayoutParams space = new LinearLayout.LayoutParams(MATCH_PARENT, 0, 1);
        space.setMargins(0, dp(12), 0, dp(12));
        root.addView(stage, space);
        LinearLayout controls = row();
        root.addView(controls, MATCH_PARENT, WRAP_CONTENT);

        // Reflow only the controls. Keep the decoder's TextureView attached on resize.
        root.addOnLayoutChangeListener((v, l, t, r, b, oldL, oldT, oldR, oldB) -> {
            boolean narrow = r - l < dp(680);
            if (oldR > oldL && narrow == (oldR - oldL < dp(680))) return;
            int pad = dp(narrow ? 12 : 20);
            root.setPadding(pad, pad, pad, pad);
            title.setVisibility(narrow ? View.GONE : View.VISIBLE);
            for (int i = 0; i < actions.length; i++) {
                int width = dp(i == 2 ? 156 : 116);
                LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(
                        narrow ? 0 : width, MATCH_PARENT, narrow ? (i == 2 ? 1.4f : 1f) : 0f);
                if (i > 0) p.setMarginStart(dp(10));
                actions[i].setLayoutParams(p);
            }
            controls.removeAllViews();
            controls.setOrientation(narrow ? LinearLayout.VERTICAL : LinearLayout.HORIZONTAL);
            for (int i = 0; i < 3; i++) {
                LinearLayout.LayoutParams p = narrow
                        ? new LinearLayout.LayoutParams(MATCH_PARENT, dp(58))
                        : new LinearLayout.LayoutParams(0, dp(94), 1);
                if (i > 0 && narrow) p.topMargin = dp(6);
                if (i > 0 && !narrow) p.setMarginStart(dp(12));
                controls.addView(axis(i, narrow), p);
            }
        });
        setContentView(root);
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private LinearLayout row() {
        LinearLayout layout = new LinearLayout(this);
        layout.setGravity(Gravity.CENTER_VERTICAL);
        layout.setOrientation(LinearLayout.HORIZONTAL);
        return layout;
    }

    private GradientDrawable shape(int color, int radius) {
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(color);
        bg.setCornerRadius(dp(radius));
        return bg;
    }

    private TextView label(String text, int size, int color) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextColor(color);
        view.setTextSize(size);
        view.setTypeface(Typeface.DEFAULT_BOLD);
        view.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
        return view;
    }

    private Button button(String text, int color, View.OnClickListener click) {
        Button button = new Button(this);
        button.setAllCaps(false);
        button.setText(text);
        button.setSingleLine();
        button.setAutoSizeTextTypeUniformWithConfiguration(12, 18, 1, TypedValue.COMPLEX_UNIT_SP);
        button.setTypeface(Typeface.DEFAULT_BOLD);
        button.setTextColor(color == TILE ? PAPER : NAVY);
        button.setBackground(new RippleDrawable(ColorStateList.valueOf(0x55ffffff), shape(color, 15), null));
        button.setPadding(dp(6), 0, dp(6), 0);
        button.setOnClickListener(click);
        return button;
    }

    private View axis(int index, boolean narrow) {
        LinearLayout group = row();
        group.setBackground(shape(TILE, 16));
        group.setPadding(dp(12), 0, dp(12), 0);
        TextView name = label(AXES[index], 17, PAPER);
        TextView degrees = label(angle[index] + "°", 18, MINT);
        degrees.setGravity(Gravity.END | Gravity.CENTER_VERTICAL);
        SeekBar slider = new SeekBar(this);
        sliders[index] = slider;
        slider.setContentDescription(AXES[index]);
        slider.setMin(-LIMIT[index]);
        slider.setMax(LIMIT[index]);
        slider.setProgress(angle[index]);
        slider.setKeyProgressIncrement(1);
        slider.setStateDescription(degrees.getText());
        slider.setProgressTintList(ColorStateList.valueOf(MINT));
        slider.setProgressBackgroundTintList(ColorStateList.valueOf(0xff536c83));
        GradientDrawable thumb = shape(MINT, 13);
        thumb.setSize(dp(26), dp(26));
        slider.setThumb(thumb);
        slider.setPadding(dp(16), 0, dp(16), 0);
        slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar bar, int value, boolean user) {
                angle[index] = value;
                degrees.setText(value + "°");
                bar.setStateDescription(degrees.getText());
                transform();
            }
            @Override public void onStartTrackingTouch(SeekBar bar) {}
            @Override public void onStopTrackingTouch(SeekBar bar) {}
        });
        if (narrow) {
            group.addView(name, dp(80), MATCH_PARENT);
            group.addView(slider, new LinearLayout.LayoutParams(0, MATCH_PARENT, 1));
            group.addView(degrees, dp(60), MATCH_PARENT);
        } else {
            group.setOrientation(LinearLayout.VERTICAL);
            LinearLayout values = row();
            values.setPadding(dp(4), dp(6), dp(4), 0);
            values.addView(name, new LinearLayout.LayoutParams(0, MATCH_PARENT, 1));
            values.addView(degrees, WRAP_CONTENT, MATCH_PARENT);
            group.addView(values, MATCH_PARENT, dp(38));
            group.addView(slider, MATCH_PARENT, dp(56));
        }
        return group;
    }

    private void transform() {
        int w = video.getWidth(), h = video.getHeight();
        if (w == 0 || h == 0) return;
        // TextureView normally stretches the movie to its whole rectangle.
        // Project a 16:9 card through X, Y and Z, then fit its four corners.
        float[] src = {0, 0, w, 0, w, h, 0, h};
        float[] dst = {-8, -4.5f, 8, -4.5f, 8, 4.5f, -8, 4.5f};
        double x = Math.toRadians(angle[0]), y = Math.toRadians(angle[1]);
        double z = Math.toRadians(angle[2]);
        double cx = Math.cos(x), sx = Math.sin(x), cy = Math.cos(y), sy = Math.sin(y);
        double cz = Math.cos(z), sz = Math.sin(z);
        float left = 0, right = 0, top = 0, bottom = 0;
        for (int i = 0; i < 8; i += 2) {
            double u = dst[i], v = dst[i + 1];
            double a = u * cy + v * sx * sy, b = v * cx;
            double depth = v * sx * cy - u * sy;
            double perspective = 28 / (28 - depth);
            dst[i] = (float) ((a * cz - b * sz) * perspective);
            dst[i + 1] = (float) ((a * sz + b * cz) * perspective);
            left = Math.min(left, dst[i]);
            right = Math.max(right, dst[i]);
            top = Math.min(top, dst[i + 1]);
            bottom = Math.max(bottom, dst[i + 1]);
        }
        float scale = Math.min(w / Math.max(16, right - left), h / Math.max(9, bottom - top));
        for (int i = 0; i < 8; i += 2) {
            dst[i] = w / 2f + scale * (dst[i] - (left + right) / 2);
            dst[i + 1] = h / 2f + scale * (dst[i + 1] - (top + bottom) / 2);
        }
        Matrix matrix = new Matrix();
        if (matrix.setPolyToPoly(src, 0, dst, 0, 4)) video.setTransform(matrix);
    }

    private void openIn3D() {
        Intent intent = new Intent(this, SpatialActivity.class)
                .setAction(Intent.ACTION_MAIN)
                .addCategory("com.oculus.intent.category.VR")
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        try {
            startActivity(intent);
            finishAndRemoveTask();
        } catch (ActivityNotFoundException | SecurityException unavailable) {
            Toast.makeText(this, "Could not open the 3D view", Toast.LENGTH_LONG).show();
        }
    }

    private void openMovie() {
        if (!active || player != null || !video.isAvailable()) return;
        status.setText("Loading motion test…");
        status.setVisibility(View.VISIBLE);
        playback.setEnabled(false);
        try (AssetFileDescriptor clip = getAssets().openFd("motion.mp4")) {
            surface = new Surface(video.getSurfaceTexture());
            player = new MediaPlayer();
            player.setSurface(surface);
            player.setDataSource(clip.getFileDescriptor(), clip.getStartOffset(), clip.getLength());
            player.setLooping(true);
            player.setOnErrorListener((mp, what, extra) -> {
                if (mp == player) fail();
                return true;
            });
            player.setOnPreparedListener(mp -> {
                if (!active || mp != player) return;
                try {
                    prepared = true;
                    if (position > 0 || paused) mp.seekTo(position, MediaPlayer.SEEK_CLOSEST);
                    if (!paused) mp.start();
                    status.setVisibility(View.GONE);
                    playback.setText(paused ? "Resume" : "Pause");
                    playback.setEnabled(true);
                } catch (IllegalStateException error) {
                    fail();
                }
            });
            player.prepareAsync();
        } catch (IOException | RuntimeException error) {
            fail();
        }
    }

    private void togglePlayback() {
        if (player == null) {
            openMovie();
        } else if (prepared) {
            try {
                if (paused) player.start();
                else player.pause();
                paused = !paused;
                playback.setText(paused ? "Resume" : "Pause");
            } catch (IllegalStateException error) {
                fail();
            }
        }
    }

    private void fail() {
        releaseMovie();
        position = 0;
        status.setText("The motion test could not play.");
        status.setVisibility(View.VISIBLE);
        playback.setText("Retry");
        playback.setEnabled(true);
    }

    private void rememberPosition() {
        if (prepared && player != null) {
            try {
                position = Math.max(0, player.getCurrentPosition());
            } catch (IllegalStateException ignored) {
                // A failed decoder may already have left its playable state.
            }
        }
    }

    private void releaseMovie() {
        rememberPosition();
        prepared = false;
        if (player != null) {
            player.release();
            player = null;
        }
        if (surface != null) {
            surface.release();
            surface = null;
        }
    }

    @Override protected void onResume() {
        super.onResume();
        active = true;
        openMovie();
    }

    @Override protected void onPause() {
        active = false;
        releaseMovie();
        SharedPreferences.Editor edit = getPreferences(MODE_PRIVATE).edit();
        for (int i = 0; i < angle.length; i++) edit.putInt("axis" + i, angle[i]);
        edit.putBoolean("paused", paused).putInt("position", position).apply();
        super.onPause();
    }

    @Override protected void onSaveInstanceState(Bundle out) {
        rememberPosition();
        for (int i = 0; i < angle.length; i++) out.putInt("axis" + i, angle[i]);
        out.putBoolean("paused", paused);
        out.putInt("position", position);
        super.onSaveInstanceState(out);
    }

    @Override public void onSurfaceTextureAvailable(SurfaceTexture texture, int w, int h) {
        transform();
        openMovie();
    }

    @Override public void onSurfaceTextureSizeChanged(SurfaceTexture texture, int w, int h) {
        transform();
    }

    @Override public boolean onSurfaceTextureDestroyed(SurfaceTexture texture) {
        releaseMovie();
        return true;
    }

    @Override public void onSurfaceTextureUpdated(SurfaceTexture texture) {}
}
