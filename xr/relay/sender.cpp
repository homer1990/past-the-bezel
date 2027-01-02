// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "wire.hpp"
#include "capture.hpp"
#include "portal.hpp"

#include <QBuffer>
#include <QCoreApplication>
#include <QImage>
#include <QScopeGuard>
#include <QTimer>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <iostream>
#include <optional>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
namespace wire = ptb::relay;
constexpr auto usage =
    "ptb-send (--test-card | --window) /absolute/path/to/forwarded-socket\n"
    "Read one Relay ticket from standard input. Press Ctrl+C to stop.\n";

volatile std::sig_atomic_t interrupted = 0;
void interrupt(int) { interrupted = 1; }
struct Stopped {};

std::string ticket() {
    // Limit both the amount read and the time spent waiting for the wrapper.
    std::array<char, wire::ticketSize + 2> data{};
    std::size_t n = 0;
    const auto deadline = Clock::now() + 2s;
    while (n < data.size()) {
        if (interrupted) throw Stopped{};
        if (Clock::now() >= deadline) throw std::runtime_error("Relay ticket timed out");
        pollfd pipe{STDIN_FILENO, POLLIN, 0};
        const int ready = poll(&pipe, 1, 25);
        if (!ready || (ready < 0 && errno == EINTR)) continue;
        if (ready < 0) throw std::runtime_error("Cannot poll Relay ticket");
        const auto count = read(STDIN_FILENO, data.data()+n, data.size()-n);
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) throw std::runtime_error("Cannot read Relay ticket");
        if (!count) break;
        n += count;
    }
    const std::string value(data.data(), wire::ticketSize);
    if (n != wire::ticketSize + 1 || data[wire::ticketSize] != '\n' ||
        value.find_first_not_of("0123456789abcdef") != std::string::npos)
        throw std::runtime_error("Missing or invalid Relay ticket");
    return std::string(wire::magic) + value;
}

QByteArray encode(const std::vector<std::uint8_t>& pixels) {
    constexpr int width = 1280, height = 720;
    if (pixels.size() != width*height*4) throw std::runtime_error("Invalid capture size");
    const QImage image(pixels.data(), width, height, width*4, QImage::Format_RGBA8888);
    QBuffer jpeg;
    if (!jpeg.open(QIODevice::WriteOnly) || !image.save(&jpeg, "JPEG", 85))
        throw std::runtime_error("JPEG encoding failed. Check Qt 6 JPEG plugin availability.");
    if (!jpeg.size() || jpeg.size() > qint64(wire::maxFrame))
        throw std::runtime_error("Invalid JPEG size");
    return jpeg.data();
}

// Keep the portal responsive even when ADB stops reading mid-frame. Use one
// absolute deadline for the entire message so partial progress cannot extend it.
struct Link {
    int fd;
    const ptb::Portal* portal;

    void pump() const {
        QCoreApplication::processEvents();
        if (interrupted || (portal && portal->closed())) throw Stopped{};
    }

    void wait(short events, Clock::time_point deadline) const {
        for (;;) {
            pump();
            if (Clock::now() >= deadline) throw std::runtime_error("Relay timed out");
            pollfd io{fd, short(events | POLLIN), 0};
            const int result = poll(&io, 1, 10);
            if (!result || (result < 0 && errno == EINTR)) continue;
            if (result < 0 || (io.revents & (POLLERR | POLLHUP | POLLNVAL)))
                throw std::runtime_error("Relay disconnected");
            if (events == POLLOUT && (io.revents & POLLIN))
                throw std::runtime_error("Unexpected Relay data before sending");
            if (io.revents & events) return;
        }
    }

    void receive(char* data, std::size_t left, Clock::time_point deadline) const {
        while (left) {
            wait(POLLIN, deadline);
            const auto count = recv(fd, data, left, 0);
            if (count < 0 && (errno == EINTR || errno == EAGAIN)) continue;
            if (count <= 0) throw std::runtime_error("Relay stopped sending");
            left -= count;
            data += count;
        }
    }

    void sendFrame(const QByteArray& jpeg) const {
        const auto header = wire::length(static_cast<std::uint32_t>(jpeg.size()));
        const auto deadline = Clock::now() + 2s;
        for (auto block : {QByteArrayView(reinterpret_cast<const char*>(header.data()), 4),
                           QByteArrayView(jpeg)}) {
            while (!block.isEmpty()) {
                wait(POLLOUT, deadline);
                pump();
                const auto count = send(fd, block.data(), block.size(), MSG_NOSIGNAL);
                if (count < 0 && (errno == EINTR || errno == EAGAIN)) continue;
                if (count <= 0) throw std::runtime_error("Relay stopped receiving");
                block = block.sliced(count);
            }
        }
        char ack;
        receive(&ack, 1, deadline);
        if (ack != (jpeg.isEmpty() ? wire::alive : wire::displayed))
            throw std::runtime_error("Unexpected Relay acknowledgement");
    }

    void stream(ptb::Capture& source, const std::string& expected) const {
        std::string hello(expected.size(), '\0');
        receive(hello.data(), hello.size(), Clock::now() + 2s);
        if (hello != expected) throw std::runtime_error("Wrong Relay session. Start sharing again.");

        std::vector<std::uint8_t> pixels;
        bool first = true;
        auto nextFrame = Clock::now(), heartbeat = nextFrame + 500ms;
        const auto firstDeadline = nextFrame + 8s;
        for (;;) {
            pump();
            auto now = Clock::now();
            if (first && now >= firstDeadline) throw std::runtime_error("No first capture frame");
            if (now >= nextFrame && source.next(pixels)) {
                nextFrame = now + 50ms;
                sendFrame(encode(pixels));
                if (first) std::cout << "Headset acknowledged the first submitted frame.\n" << std::flush;
                first = false;
            } else if (now >= heartbeat) {
                sendFrame({});
            } else {
                // Capture keeps only its newest sample. Never queue another
                // image while the headset is still displaying the previous one.
                pollfd io{fd, POLLIN, 0};
                const int result = poll(&io, 1, 5);
                if (result > 0 || (result < 0 && errno != EINTR))
                    throw std::runtime_error("Relay disconnected or sent unexpected data");
                continue;
            }
            heartbeat = Clock::now() + 500ms;
        }
    }
};
} // namespace

int main(int argc, char** argv) try {
    const std::string_view mode = argc > 1 ? argv[1] : "";
    if (argc == 2 && mode == "--help") {
        std::cout << usage;
        return 0;
    }
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (argc != 3 || (mode != "--test-card" && mode != "--window") ||
        argv[2][0] != '/' || std::strlen(argv[2]) >= sizeof(address.sun_path)) {
        std::cerr << usage;
        return 2;
    }
    std::memcpy(address.sun_path, argv[2], std::strlen(argv[2])+1);
    std::signal(SIGINT, interrupt);
    std::signal(SIGTERM, interrupt);
    const auto expected = ticket();
    QCoreApplication app(argc, argv);
    gst_init(nullptr, nullptr);
    std::optional<ptb::Portal> portal;
    if (mode == "--window") {
        portal.emplace();
        QTimer stop;
        QObject::connect(&stop, &QTimer::timeout, [&] { if (interrupted) portal->cancel(); });
        stop.start(50);
        std::cout << "Choose one window to share, view only.\n" << std::flush;
        portal->open(false);
    }
    ptb::Capture source(portal ? portal->takeFd() : -1,
                        portal ? portal->node() : 0, portal ? portal->serial() : 0);
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) throw std::runtime_error("Cannot open local socket");
    const auto closeSocket = qScopeGuard([fd] { close(fd); });
    if (connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0)
        throw std::runtime_error("Cannot connect to the local ADB forward");
    std::cout << "Waiting for Relay. Press Ctrl+C to stop.\n" << std::flush;
    Link{fd, portal ? &*portal : nullptr}.stream(source, expected);
    return 0;
} catch (const Stopped&) {
    std::cout << "Sharing stopped.\n";
    return 0;
} catch (const std::exception& error) {
    if (interrupted) return 0;
    std::cerr << "ptb-send: " << error.what() << '\n';
    return 1;
}
