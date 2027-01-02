// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "hints.hpp"
#include "panel.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <string_view>
#include <utility>

namespace ptb {
namespace {
using Color = std::array<std::uint8_t, 3>;
constexpr Color ink{13, 23, 38}, paper{235, 244, 249}, mint{88, 229, 193};
constexpr Color coral{255, 118, 94}, edge{59, 85, 109};

struct Point { float x, y; };

struct Atlas {
    std::vector<std::uint8_t> pixels;

    // Cover a one-pixel fringe at each edge. Keep RGB unassociated with alpha
    // so the same reticles work over both light and dark imagery.
    void paint(float left, float top, float right, float bottom, Color color, auto distance) {
        const int x0 = std::max(0, int(left) - 1), y0 = std::max(0, int(top) - 1);
        const int x1 = std::min(Panel::width, int(right) + 2);
        const int y1 = std::min(Panel::height, int(bottom) + 2);
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const float d = distance(float(x) + 0.5f, float(y) + 0.5f);
                const float a = std::clamp(0.5f - d, 0.f, 1.f);
                if (a == 0) continue;
                auto* p = pixels.data() + (y * Panel::width + x) * 4;
                const float b = (1 - a) * p[3] / 255;
                for (std::size_t i = 0; i < color.size(); ++i)
                    p[i] = std::uint8_t((a * color[i] + b * p[i]) / (a + b) + 0.5f);
                p[3] = std::uint8_t((a + b) * 255 + 0.5f);
            }
        }
    }

    void box(float x, float y, float w, float h, float radius, Color color) {
        paint(x, y, x + w, y + h, color, [=](float u, float v) {
            const float dx = std::max(std::abs(u - x - w/2) - w/2 + radius, 0.f);
            const float dy = std::max(std::abs(v - y - h/2) - h/2 + radius, 0.f);
            return std::sqrt(dx*dx + dy*dy) - radius;
        });
    }

    void line(Point a, Point b, float radius, Color color) {
        const float dx = b.x - a.x, dy = b.y - a.y;
        paint(std::min(a.x, b.x) - radius, std::min(a.y, b.y) - radius,
              std::max(a.x, b.x) + radius, std::max(a.y, b.y) + radius, color,
              [=](float u, float v) {
                  u -= a.x;
                  v -= a.y;
                  const float t = std::clamp((u*dx + v*dy) / (dx*dx + dy*dy), 0.f, 1.f);
                  u -= t * dx;
                  v -= t * dy;
                  return std::sqrt(u*u + v*v) - radius;
              });
    }

    // Original single-stroke capitals on an 8 × 12 grid. Keep the controller
    // labels legible without shipping a font or relying on a platform renderer.
    void text(float x, float y, std::string_view word, bool key = false) {
        const float sx = key ? 1.55f : 1.8f, sy = key ? 1.75f : 2.f;
        auto stroke = [&](std::initializer_list<Point> path) {
            auto at = [&](Point p) { return Point{x + sx*p.x, y + sy*(p.y - 6)}; };
            for (auto it = path.begin() + 1; it != path.end(); ++it)
                line(at(it[-1]), at(*it), key ? 2.f : 2.2f, key ? ink : paper);
        };
        for (const char c : word) {
            switch (c) {
            case 'A': stroke({{0,12},{4,0},{8,12}}); stroke({{2,8},{6,8}}); break;
            case 'B': stroke({{0,12},{0,0},{6,0},{8,2},{8,4},{6,6},{0,6}});
                      stroke({{6,6},{8,8},{8,10},{6,12},{0,12}}); break;
            case 'C': stroke({{8,1},{6,0},{2,0},{0,2},{0,10},{2,12},{6,12},{8,11}}); break;
            case 'D': stroke({{0,0},{5,0},{8,3},{8,9},{5,12},{0,12},{0,0}}); break;
            case 'F': stroke({{0,12},{0,0},{8,0}}); stroke({{0,6},{7,6}}); break;
            case 'E': stroke({{8,0},{0,0},{0,12},{8,12}}); stroke({{0,6},{6,6}}); break;
            case 'G': stroke({{8,1},{6,0},{2,0},{0,2},{0,10},{2,12},{8,12},{8,6},{5,6}}); break;
            case 'H': stroke({{0,0},{0,12}}); stroke({{0,6},{8,6}}); stroke({{8,0},{8,12}}); break;
            case 'I': stroke({{1,0},{7,0}}); stroke({{4,0},{4,12}}); stroke({{1,12},{7,12}}); break;
            case 'K': stroke({{0,0},{0,12}}); stroke({{8,0},{0,7}}); stroke({{3,5},{8,12}}); break;
            case 'L': stroke({{0,0},{0,12},{8,12}}); break;
            case 'M': stroke({{0,12},{0,0},{4,7},{8,0},{8,12}}); break;
            case 'N': stroke({{0,12},{0,0},{8,12},{8,0}}); break;
            case 'O': stroke({{2,0},{6,0},{8,2},{8,10},{6,12},{2,12},{0,10},{0,2},{2,0}}); break;
            case 'R': stroke({{4,6},{8,12}}); [[fallthrough]];
            case 'P': stroke({{0,12},{0,0},{6,0},{8,2},{8,4},{6,6},{0,6}}); break;
            case 'S': stroke({{8,1},{6,0},{2,0},{0,2},{0,4},{2,6},{6,6},{8,8},{8,10},{6,12},{2,12},{0,11}}); break;
            case 'T': stroke({{0,0},{8,0}}); stroke({{4,0},{4,12}}); break;
            case 'U': stroke({{0,0},{0,10},{2,12},{6,12},{8,10},{8,0}}); break;
            case 'V': stroke({{0,0},{4,12},{8,0}}); break;
            case 'W': stroke({{0,0},{1,12},{4,6},{7,12},{8,0}}); break;
            case 'X': stroke({{0,0},{8,12}}); stroke({{8,0},{0,12}}); break;
            case 'Y': stroke({{0,0},{4,6},{8,0}}); stroke({{4,6},{4,12}}); break;
            case 'Z': stroke({{0,0},{8,0},{0,12},{8,12}}); break;
            case '/': stroke({{1,13},{7,-1}}); break;
            }
            x += key ? 19 : 22;
        }
    }

    void backdrop(float y) {
        box(2, y - 46, 1276, 92, 24, edge);
        box(4, y - 44, 1272, 88, 22, ink);
    }

    void key(float x, float y, std::string_view word) {
        box(x, y - 25, 19 * float(word.size()) + 21, 50, 11, mint);
        text(x + 14, y, word, true);
    }

    void strip(float y, bool paused, bool optical, [[maybe_unused]] bool singleHand = false) {
        backdrop(y);
#ifdef PTB_ORBIT
        if (optical && singleHand) {
            key(44, y, "FIST");
            text(168, y, "MOVE AND TURN");
        } else
#endif
        if (optical) {
            key(44, y, "PINCH");
            text(182, y, "MOVE");
            box(309, y - 22, 2, 44, 1, edge);
            key(350, y, "HOLD");
            text(469, y, "TOOLS");
        } else {
            key(22, y, "GRIP");
            text(154, y, "MOVE/TILT");
            box(363, y - 22, 2, 44, 1, edge);
            key(382, y, "STICK");
            text(514, y, "SIZE");
        }

        // Match the three hit regions in Placement::hit.
        auto button = [&](float x, std::string_view label, Color bg, bool dark) {
            box(x, y - 33, 204, 66, 16, bg);
            const float span = (float(label.size()) - 1) * (dark ? 19 : 22) + (dark ? 12.4f : 14.4f);
            text(x + 102 - span/2, y, label, dark);
        };
        button(630, "CENTER", edge, false);
        button(844, paused ? "RESUME" : "PAUSE", paused ? mint : coral, true);
#ifdef PTB_ROOM
        button(1058, "HIDE", paper, true);
#else
        button(1058, "HOME", paper, true);
#endif
    }

    void grabGuide() {
        constexpr float y = 496;
        backdrop(y);
        for (float x : {426.f, 853.f}) box(x - 1, y - 22, 2, 44, 1, edge);
        key(71, y, "CORNER");
        text(228, y, "ROTATE");
        key(539, y, "EDGE");
        text(658, y, "TILT");
        key(946, y, "INSIDE");
        text(1103, y, "SIZE");
    }

    void frame() {
        // The outer eighth of each dimension is a handle. End the brackets
        // at those boundaries and leave the picture between them clear.
        for (float radius : {2.f, 1.f}) {
            const Color accent = radius == 2 ? ink : mint;
            const Color marker = radius == 2 ? ink : Color{137, 189, 190};
            for (float dx : {-1.f, 1.f}) {
                const float x = 144 + dx * 141;
                for (float dy : {-1.f, 1.f}) {
                    const float y = 633 + dy * 78;
                    line({x, y}, {144 + dx * 109, y}, radius, accent);
                    line({x, y}, {x, 633 + dy * 62}, radius, accent);
                }
                line({x, 624}, {x, 642}, radius, marker);
                const float y = 633 + dx * 78;
                line({130, y}, {158, y}, radius, marker);
            }
        }
    }

    void tool(float x, float y, std::string_view label, Color accent) {
        box(x + 74, y + 9, 158, 54, 15, accent);
        box(x + 76, y + 11, 154, 50, 13, ink);
        text(x + 157 - 11 * float(label.size()), y + 36, label);

        // Both the ring and glyph have dark outlines over light video.
        auto center = [=](Point p) { return Point{x + 36 + p.x, y + 36 + p.y}; };
        for (bool outline : {true, false}) {
            const Color color = outline ? ink : accent;
            paint(x, y, x + 72, y + 72, color, [=](float u, float v) {
                const float r = std::hypot(u - x - 36, v - y - 36);
                return std::abs(r - 23) - (outline ? 6.f : 3.f);
            });
            auto segment = [&](Point a, Point b) {
                line(center(a), center(b), outline ? 3.6f : 1.8f, color);
            };
            if (label == "ROTATE") {
                Point p{8, 6};
                for (Point q : {Point{3, 10}, {-4, 9}, {-9, 4}, {-9, -4}, {-4, -9},
                                {3, -10}, {8, -6}, {10, -1}}) {
                    segment(p, q);
                    p = q;
                }
                segment({10, -1}, {3, -3});
                segment({10, -1}, {12, -8});
            } else if (label == "SIZE") {
                segment({-8, 8}, {8, -8});
                segment({-8, 8}, {-8, 0});
                segment({-8, 8}, {0, 8});
                segment({8, -8}, {8, 0});
                segment({8, -8}, {0, -8});
            } else {
                // The user pushes or pulls the edge in depth. Show perspective
                // on the corresponding axis instead of suggesting a planar drag.
                auto tilt = [&](float u, float v) {
                    return label == "TILT X" ? Point{u, v} : Point{v, u};
                };
                segment(tilt(-6, -9), tilt(6, -9));
                segment(tilt(-11, 8), tilt(11, 8));
                segment(tilt(-11, 8), tilt(-6, -9));
                segment(tilt(11, 8), tilt(6, -9));
            }
        }
    }
};
} // namespace

std::vector<std::uint8_t> hintAtlas(bool singleHand) {
    Atlas atlas{std::vector<std::uint8_t>(Panel::bytes)};
    atlas.strip(48, false, false);
    atlas.strip(144, true, false);
    atlas.strip(304, false, true, singleHand);
    atlas.strip(400, true, true, singleHand);
    atlas.grabGuide();
    atlas.frame();
    for (float y : {552.f, 632.f}) {
        const Color color = y == 552 ? mint : coral;
        atlas.tool(320, y, "ROTATE", color);
        atlas.tool(560, y, "TILT X", color);
        atlas.tool(800, y, "TILT Y", color);
        atlas.tool(1040, y, "SIZE", color);
    }
    // Dark rims keep the pointer visible over white and matching colors.
    auto ring = [](float x, float y) {
        return std::abs(std::hypot(x - 32, y - 224) - 20);
    };
    atlas.paint(0, 192, 64, 256, ink, [&](float x, float y) { return ring(x, y) - 7; });
    atlas.paint(0, 192, 64, 256, mint, [&](float x, float y) { return ring(x, y) - 3.5f; });
    for (const auto& [r, color] : {std::pair{27.f, ink}, {23.f, paper}, {19.f, coral}})
        atlas.box(96 - r, 224 - r, 2*r, 2*r, r, color);
#ifdef PTB_ROOM
    // A watch-sized recall button, with the same overlapping panes as the board.
    atlas.box(162, 194, 60, 60, 18, ink);
    atlas.box(171, 218, 26, 22, 5, mint);
    atlas.box(174, 221, 20, 16, 3, ink);
    atlas.box(184, 207, 27, 23, 5, mint);
#endif
    return std::move(atlas.pixels);
}

} // namespace ptb
