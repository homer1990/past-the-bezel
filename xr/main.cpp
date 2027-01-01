// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "capture.hpp"
#include "panel/card.hpp"
#include "panel/panel.hpp"
#include "portal.hpp"

#include <QCoreApplication>
#include <QTimer>
#include <chrono>
#include <csignal>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace {
volatile std::sig_atomic_t interrupted = 0;
void interrupt(int) { interrupted = 1; }

constexpr auto usage =
    "ptb-xr [--test-card | --window | --virtual]\n"
    "  --test-card  Show an orientation card, no desktop sharing (default).\n"
    "  --window     Ask the desktop portal for one window, view only.\n"
    "  --virtual    Ask for a new virtual display. Everything on it is visible.\n"
    "Connect an OpenXR headset first. Press Ctrl+C to stop.\n";
} // namespace

int main(int argc, char** argv) try {
    const std::string_view mode = argc > 1 ? argv[1] : "--test-card";
    if (argc == 2 && mode == "--help") {
        std::cout << usage;
        return 0;
    }
    if (argc > 2 || (mode != "--test-card" && mode != "--window" && mode != "--virtual")) {
        std::cerr << usage;
        return 2;
    }
    QCoreApplication app(argc, argv);
    std::signal(SIGINT, interrupt);
    std::signal(SIGTERM, interrupt);
    ptb::Panel panel;
    std::optional<ptb::Portal> portal;
    std::optional<ptb::Capture> capture;
    std::vector<std::uint8_t> pixels;
    if (mode == "--test-card") {
        pixels = ptb::testCard();
    } else {
        gst_init(nullptr, nullptr);
        portal.emplace();
        QTimer stop;
        QObject::connect(&stop, &QTimer::timeout, [&] {
            if (interrupted) portal->cancel();
        });
        stop.start(100);
        std::cout << (mode == "--virtual" ? "The entire virtual display will be visible.\n"
                                          : "Choose one window to share.\n") << std::flush;
        portal->open(mode == "--virtual");
        capture.emplace(portal->takeFd(), portal->node(), portal->serial());
    }

    std::cout << "Waiting for the headset. Press Ctrl+C to stop.\n" << std::flush;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    bool first = true;
    while (!interrupted) {
        QCoreApplication::processEvents();
        if (portal && portal->closed()) break;
        const auto state = panel.poll();
        if (state == ptb::Panel::State::finished) break;
        // Keep a pending image if the runtime skipped rendering last time.
        // A newer capture supersedes it. Static windows need no repeat upload.
        if (capture) capture->next(pixels);
        if (first && std::chrono::steady_clock::now() > deadline)
            throw std::runtime_error("Timed out waiting for a visible headset and first frame");
        if (state == ptb::Panel::State::waiting) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        if (panel.present(pixels)) {
            pixels.clear();
            if (first) std::cout << "First panel submitted to OpenXR.\n" << std::flush;
            first = false;
        }
    }
    return 0;
} catch (const std::exception& error) {
    if (interrupted) return 0;
    std::cerr << "ptb-xr: " << error.what() << '\n';
    return 1;
}
