#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Check the exact video bundled by the Android experiment, without a headset."""

import json
import math
from pathlib import Path
import subprocess

CLIP = Path(__file__).resolve().parents[1] / "xr/android/src/main/assets/motion.mp4"
COUNT = 120
WIDTH, HEIGHT = 320, 180


def verify(condition, message):
    if not condition:
        raise SystemExit(message)


def verify_timing():
    probe = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-print_format", "json", "-show_streams",
        "-show_entries", "frame=pts_time,key_frame", CLIP,
    ]))
    verify(len(probe["streams"]) == 1, "The extractor expects exactly one track")
    track = probe["streams"][0]
    expected = {"codec_name": "h264", "width": 1280, "height": 720, "has_b_frames": 0,
                "pix_fmt": "yuv420p", "avg_frame_rate": "30/1"}
    for key, value in expected.items():
        verify(track.get(key) == value, f"Expected {key} = {value}")
    frames = probe["frames"]
    verify(len(frames) == COUNT and frames[0]["key_frame"], "Expected 120 frames starting on a keyframe")
    for n, frame in enumerate(frames):
        verify(abs(float(frame["pts_time"]) - n / 30) < 0.00001, f"Bad timestamp at frame {n + 1}")


def verify_motion():
    pixels = subprocess.check_output([
        "ffmpeg", "-v", "error", "-xerror", "-i", CLIP, "-vf", f"scale={WIDTH}:{HEIGHT}",
        "-pix_fmt", "rgb24", "-f", "rawvideo", "pipe:1",
    ])
    verify(len(pixels) == COUNT * WIDTH * HEIGHT * 3, "Incomplete decoded video")

    def color(n, x, y):
        offset = ((n * HEIGHT + y) * WIDTH + x) * 3
        return pixels[offset:offset+3]

    # Sample the entire circle. Its coral marker should move one tick per frame.
    for n in range(COUNT):
        hits = []
        for tick in range(COUNT):
            angle = math.tau * tick / COUNT
            x = round(WIDTH / 2 - 0.5 + 59.25 * math.sin(angle))
            y = round(HEIGHT / 2 - 0.5 - 59.25 * math.cos(angle))
            red, green, blue = color(n, x, y)
            if red > 200 and red - green > 70 and red - blue > 80:
                hits.append(tick)
        expected = {(n - 1) % COUNT, n, (n + 1) % COUNT}
        verify(set(hits) == expected, f"Marker out of position at frame {n + 1}")


if __name__ == "__main__":
    verify_timing()
    verify_motion()
    print("PASS 120 clockwise frames at 30 fps, one H.264 track, first frame seekable")
