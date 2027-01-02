// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "receiver.hpp"
#include "wire.hpp"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <poll.h>
#include <stdexcept>
#include <sys/eventfd.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

namespace ptb::relay {
namespace {
using Clock = std::chrono::steady_clock;
constexpr auto timeout = std::chrono::seconds(2);

struct Fd {
    explicit Fd(int value) : fd(value) {}
    ~Fd() { if (fd >= 0) close(fd); }
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    int fd;
};

std::string randomHex() {
    constexpr char digits[] = "0123456789abcdef";
    std::array<unsigned char, ticketSize / 2> bytes{};
    if (getrandom(bytes.data(), bytes.size(), 0) != static_cast<ssize_t>(bytes.size()))
        throw std::runtime_error("Cannot initialize Relay randomness");
    std::string result;
    for (auto byte : bytes) {
        result += digits[byte >> 4];
        result += digits[byte & 15];
    }
    return result;
}

bool fromAdb(int fd) {
    ucred peer{};
    socklen_t size = sizeof(peer);
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &size) || size != sizeof(peer)) return false;
#if defined(PTB_RECEIVER_TEST) && !defined(__ANDROID__)
    return peer.uid == getuid();
#else
    return peer.uid == 2000; // Android shell UID, the peer of an adb forward.
#endif
}
} // namespace

struct Receiver::State {
    Fd listener{socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)};
    Fd wake{eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC)};
    std::string path, hello;
    struct stat published{};
    Decode decode{};
    std::thread worker;
    std::atomic<bool> stopping{};
    std::mutex lock;
    std::shared_ptr<const Frame> image;
    bool awaiting = false;

    void start(const std::string& dir, Decode callback) {
        if (dir.empty() || !callback || listener.fd < 0 || wake.fd < 0)
            throw std::runtime_error("Cannot open Relay");
        decode = callback;
        const auto name = "ptb.relay." + randomHex();
        const auto ticket = randomHex();
        hello = std::string(magic) + ticket;
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        // Abstract names include the leading NUL and no trailing NUL.
        std::memcpy(address.sun_path + 1, name.data(), name.size());
        const auto size = offsetof(sockaddr_un, sun_path) + 1 + name.size();
        if (bind(listener.fd, reinterpret_cast<sockaddr*>(&address), size) || listen(listener.fd, 1))
            throw std::runtime_error("Cannot bind Relay socket");

        // Publish only after bind. A reader sees either a complete ticket or none.
        path = dir + "/ptb-relay";
        const auto temp = dir + "/" + name;
        const auto record = name + " " + ticket + "\n";
        Fd file(open(temp.c_str(), O_CREAT | O_EXCL | O_CLOEXEC | O_WRONLY, 0600));
        if (file.fd < 0) throw std::runtime_error("Cannot create Relay ticket");
        if (write(file.fd, record.data(), record.size()) != static_cast<ssize_t>(record.size()) ||
            fstat(file.fd, &published) || rename(temp.c_str(), path.c_str())) {
            unlink(temp.c_str());
            throw std::runtime_error("Cannot publish Relay ticket");
        }
        worker = std::thread([this] { run(); });
    }

    void signal() const {
        const std::uint64_t one = 1;
        while (write(wake.fd, &one, sizeof(one)) < 0 && errno == EINTR) {}
    }

    ~State() {
        // A replacement activity may already have published a new ticket.
        struct stat now{};
        if (!path.empty() && !lstat(path.c_str(), &now) &&
            now.st_dev == published.st_dev && now.st_ino == published.st_ino)
            unlink(path.c_str());
        stopping = true;
        signal();
        if (worker.joinable()) worker.join();
    }

    // One deadline for the entire message, including fragmented reads.
    // While awaiting submission a hangup or pipelined input aborts the frame.
    bool wait(int fd, Clock::time_point deadline, bool submission = false) {
        while (!stopping) {
            pollfd events[]{{fd, POLLIN | POLLRDHUP, 0}, {wake.fd, POLLIN, 0}};
            int millis = -1;
            if (deadline != Clock::time_point::max()) {
                auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
                if (remaining.count() <= 0) return false;
                millis = static_cast<int>(remaining.count());
            }
            int result = poll(events, 2, millis);
            if (result < 0 && errno == EINTR) continue;
            if (result <= 0 || stopping || (events[0].revents & (POLLERR | POLLHUP | POLLRDHUP | POLLNVAL)))
                return false;
            if (events[0].revents & POLLIN) return !submission;
            if (events[1].revents & POLLIN) {
                std::uint64_t count;
                while (read(wake.fd, &count, sizeof(count)) < 0 && errno == EINTR) {}
                if (submission) {
                    std::lock_guard guard(lock);
                    if (!awaiting) return true;
                }
            }
        }
        return false;
    }

    bool receive(int fd, std::span<std::uint8_t> bytes, Clock::time_point deadline) {
        while (!bytes.empty()) {
            if (!wait(fd, deadline)) return false;
            const auto n = recv(fd, bytes.data(), bytes.size(), 0);
            if (n < 0 && (errno == EAGAIN || errno == EINTR)) continue;
            if (n <= 0) return false;
            bytes = bytes.subspan(n);
        }
        return true;
    }

    void stream(int fd) {
        if (!fromAdb(fd) || send(fd, hello.data(), hello.size(), MSG_NOSIGNAL) != static_cast<ssize_t>(hello.size()))
            return;
        std::vector<std::uint8_t> compressed;
        for (;;) {
            auto deadline = Clock::now() + timeout;
            std::array<std::uint8_t, 4> header;
            if (!receive(fd, header, deadline)) return;
            auto size = length(header);
            if (size > maxFrame) return;
            char ack = alive;
            if (size) {
                compressed.resize(size);
                if (!receive(fd, compressed, deadline)) return;
                auto next = std::make_shared<Frame>();
                if (!decode(compressed, next->pixels)) return;
                {
                    std::lock_guard guard(lock);
                    image = std::move(next);
                    awaiting = true;
                }
                if (!wait(fd, Clock::now() + timeout, true)) return;
                ack = displayed;
            }
            if (send(fd, &ack, 1, MSG_NOSIGNAL) != 1) return;
        }
    }

    void run() {
        while (wait(listener.fd, Clock::time_point::max())) {
            Fd client(accept4(listener.fd, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK));
            if (client.fd < 0) {
                if (errno == EINTR || errno == EAGAIN || errno == ECONNABORTED) continue;
                break;
            }
            try {
                stream(client.fd);
            } catch (...) {
                // Allocation or decode failure ends only this connection.
            }
            std::lock_guard guard(lock);
            image.reset();
            awaiting = false;
        }
    }
};

Receiver::Receiver(const std::string& filesDir, Decode decode) : state_(std::make_unique<State>()) {
    state_->start(filesDir, decode);
}
Receiver::~Receiver() = default;

std::shared_ptr<const Frame> Receiver::current() const {
    std::lock_guard guard(state_->lock);
    return state_->image;
}

void Receiver::submitted(const std::shared_ptr<const Frame>& frame) {
    std::lock_guard guard(state_->lock);
    if (state_->awaiting && state_->image == frame) {
        state_->awaiting = false;
        state_->signal();
    }
}

} // namespace ptb::relay
