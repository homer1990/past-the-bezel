#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Regenerate the Android motion card with Pycairo, DejaVu Sans and FFmpeg/libx264."""

from math import cos, pi, sin, tau
from pathlib import Path
from subprocess import Popen, PIPE
import sys
from tempfile import TemporaryDirectory

import cairo

DEST = Path(__file__).resolve().parents[1] / "xr/android/src/main/assets/motion.mp4"
W, H, FPS, FRAMES = 1280, 720, 30, 120
INK, GRID, PAPER, MINT, CORAL = 0x0D1726, 0x2A3F54, 0xEBF4F9, 0x58E5C1, 0xFF765E
surface = cairo.ImageSurface(cairo.FORMAT_RGB24, W, H)
ctx = cairo.Context(surface)


def color(rgb):
    ctx.set_source_rgb(*((rgb >> shift & 255) / 255 for shift in (16, 8, 0)))


def label(x, y, text, size, rgb=PAPER, align=0):
    ctx.select_font_face("DejaVu Sans Mono", cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
    ctx.set_font_size(size)
    ctx.move_to(x - align * ctx.text_extents(text).x_advance, y)
    color(rgb)
    ctx.show_text(text)


def draw(frame):
    # Match the arrow, border, grid and targets in xr/panel/card.cpp.
    color(INK)
    ctx.paint()
    color(GRID)
    for x in range(80, W, 80):
        ctx.rectangle(x - 1, 0, 2, H)
    for y in range(40, H, 80):
        ctx.rectangle(0, y - 1, W, 2)
    ctx.fill()
    color(PAPER)
    ctx.rectangle(4, 4, W - 8, H - 8)
    ctx.set_line_width(8)
    ctx.stroke()
    ctx.move_to(640, 232)
    for point in [(752, 344), (664, 344), (664, 480), (616, 480), (616, 344), (528, 344)]:
        ctx.line_to(*point)
    ctx.fill()
    color(MINT)
    ctx.rectangle(112, 312, 96, 96)
    ctx.fill()
    color(CORAL)
    ctx.move_to(1120, 292)
    for point in [(1188, 360), (1120, 428), (1052, 360)]:
        ctx.line_to(*point)
    ctx.fill()

    label(48, 77, "PAST THE BEZEL", 28)
    label(W - 48, 77, "1280 × 720    30 FPS", 24, MINT, 1)
    label(160, 474, "LEFT", 25, MINT, 0.5)
    label(1120, 474, "RIGHT", 25, CORAL, 0.5)
    label(48, 658, "CLOCKWISE    4 s", 24)
    label(W - 48, 658, f"FRAME {frame + 1:03} / {FRAMES}", 26, PAPER, 1)

    # One tick per decoded frame. Never repeat the first position at the seam.
    ctx.save()
    ctx.translate(W / 2, H / 2)
    color(MINT)
    ctx.new_path()
    ctx.arc(0, 0, 237, 0, tau)
    ctx.set_line_width(6)
    ctx.stroke()
    for i in range(FRAMES):
        major = i % 10 == 0
        color(PAPER if major else 0x56718B)
        ctx.rectangle(-2 if major else -1, -220, 4 if major else 2, 16 if major else 7)
        ctx.fill()
        ctx.rotate(tau / FRAMES)
    a = tau * frame / FRAMES - pi / 2
    color(INK)
    ctx.arc(237 * cos(a), 237 * sin(a), 27, 0, tau)
    ctx.fill()
    color(CORAL)
    ctx.arc(237 * cos(a), 237 * sin(a), 19, 0, tau)
    ctx.fill_preserve()
    color(PAPER)
    ctx.set_line_width(4)
    ctx.stroke()
    ctx.restore()


def main():
    DEST.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=DEST.parent) as temp:
        clip = Path(temp) / DEST.name
        command = [
            "ffmpeg", "-v", "error", "-f", "rawvideo", "-s", f"{W}x{H}",
            "-pix_fmt", "bgr0" if sys.byteorder == "little" else "0rgb",
            "-framerate", str(FPS), "-i", "pipe:0", "-an", "-c:v", "libx264",
            "-vf", "scale=out_color_matrix=bt709:out_range=tv,format=yuv420p",
            "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709",
            "-profile:v", "baseline", "-level:v", "3.1", "-bf", "0", "-g", str(FRAMES),
            "-threads", "2", "-preset", "slow", "-crf", "18", "-movflags", "+faststart", clip,
        ]
        with Popen(command, stdin=PIPE) as encoder:
            for frame in range(FRAMES):
                draw(frame)
                surface.flush()
                encoder.stdin.write(surface.get_data())
        if encoder.returncode:
            raise SystemExit("FFmpeg could not encode the card")
        clip.replace(DEST)
    print(f"{DEST.name}  {DEST.stat().st_size:,} bytes")


if __name__ == "__main__":
    main()
