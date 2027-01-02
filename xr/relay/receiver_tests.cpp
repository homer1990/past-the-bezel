// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "receiver.hpp"
#include "wire.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <poll.h>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

namespace {
using namespace ptb::relay;
using namespace std::chrono_literals;

void expect(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct Directory {
    char name[32] = "ptb-test-XXXXXX";
    Directory() { expect(mkdtemp(name), "Cannot create temp directory"); }
    ~Directory() { rmdir(name); }
    std::string path() const { return std::string(name) + "/ptb-relay"; }
};

struct Session {
    std::string name, ticket;
    explicit Session(const Directory& dir) {
        struct stat info{};
        expect(!stat(dir.path().c_str(), &info) && (info.st_mode & 0777) == 0600, "Ticket permissions");
        std::ifstream input(dir.path());
        input >> name >> ticket;
        constexpr auto hex = "0123456789abcdef";
        constexpr std::string_view prefix = "ptb.relay.";
        expect(name.starts_with(prefix) && name.size() == prefix.size() + 32 &&
               name.find_first_not_of(hex, prefix.size()) == std::string::npos, "Malformed socket name");
        expect(ticket.size() == 32 && ticket.find_first_not_of(hex) == std::string::npos &&
               !name.ends_with(ticket) && input.get() == '\n' && input.peek() == EOF, "Malformed ticket");
    }
};

struct Client {
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    explicit Client(const Session& session) {
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::memcpy(address.sun_path + 1, session.name.data(), session.name.size());
        const auto size = offsetof(sockaddr_un, sun_path) + 1 + session.name.size();
        expect(!connect(fd, reinterpret_cast<sockaddr*>(&address), size), "Connect failed");
        for (char c : "PTB1" + session.ticket) expect(byte() == c, "Invalid greeting");
    }
    ~Client() { close(fd); }

    bool readable(int ms) const {
        pollfd io{fd, POLLIN, 0};
        return poll(&io, 1, ms) == 1;
    }
    int byte(int ms = 1000) const {
        expect(readable(ms), "Read timed out");
        unsigned char c;
        return recv(fd, &c, 1, 0) == 1 ? c : -1;
    }
    void write(std::span<const std::uint8_t> bytes) const {
        expect(send(fd, bytes.data(), bytes.size(), MSG_NOSIGNAL) == static_cast<ssize_t>(bytes.size()),
               "Write failed");
    }
    void frame(std::uint8_t id) const {
        write(length(3));
        write(std::array<std::uint8_t, 3>{1, 2, id});
    }
};

// A small deterministic stand-in for the NDK decoder.
bool decode(std::span<const std::uint8_t> input, std::vector<std::uint8_t>& output) {
    if (input.size() != 3 || input[2] == 0) return false;
    output = {input[2]};
    return true;
}

std::shared_ptr<const Frame> waitFor(const Receiver& receiver, int id) {
    auto deadline = std::chrono::steady_clock::now() + 1s;
    do {
        auto frame = receiver.current();
        if (frame ? frame->pixels.at(0) == id : !id) return frame;
        std::this_thread::sleep_for(1ms);
    } while (std::chrono::steady_clock::now() < deadline);
    throw std::runtime_error("Missed frame or loss");
}

void sessionTests(const Directory& dir) {
    auto receiver = std::make_unique<Receiver>(dir.name, decode);
    Session session(dir);
    expect(!receiver->current(), "Unexpected startup frame");
    std::shared_ptr<const Frame> old;
    {
        Client client(session);
        client.write(std::array<std::uint8_t, 5>{0,0,0,3,1});
        expect(!client.readable(25) && !receiver->current(), "Partial image published");
        client.write(std::array<std::uint8_t, 2>{2,3});
        auto first = waitFor(*receiver, 3);
        expect(!client.readable(25), "Early acknowledgement");
        receiver->submitted(first);
        receiver->submitted(first);
        expect(client.byte() == 'V', "Missing presentation acknowledgement");
        client.write(length(0));
        expect(client.byte() == 'K' && receiver->current() == first, "Heartbeat lost the still image");
        client.frame(4);
        old = waitFor(*receiver, 4);
        receiver->submitted(first);
        expect(!client.readable(25), "Stale submission");
    }
    waitFor(*receiver, 0);
    {
        Client client(session);
        client.frame(5);
        auto current = waitFor(*receiver, 5);
        receiver->submitted(old);
        expect(!client.readable(25), "Cross-session acknowledgement");
        receiver->submitted(current);
        expect(client.byte() == 'V', "Reconnect failed");
        client.write(length(maxFrame + 1));
        expect(client.byte() == -1, "Oversized frame accepted");
        waitFor(*receiver, 0);
    }
    {
        Client client(session);
        client.frame(0);
        expect(client.byte() == -1 && !receiver->current(), "Decode failure ignored");
    }
    {
        Client client(session);
        client.frame(6);
        waitFor(*receiver, 6);
        client.write(length(0));
        expect(client.byte() == -1, "Pipelined data accepted");
        waitFor(*receiver, 0);
    }
    {
        Client client(session);
        client.frame(7);
        receiver->submitted(waitFor(*receiver, 7));
        expect(client.byte() == 'V', "No frame before stalled message");
        client.write(length(3));
        std::this_thread::sleep_for(1200ms);
        client.write(std::array<std::uint8_t, 1>{1});
        expect(client.byte(1500) == -1 && !receiver->current(), "Partial read renewed the deadline");
    }
    Client client(session);
    client.frame(8);
    waitFor(*receiver, 8);
    Receiver replacement(dir.name, decode);
    Session next(dir);
    expect(next.ticket != session.ticket && next.name != session.name, "Reused ticket");
    auto start = std::chrono::steady_clock::now();
    receiver.reset();
    expect(std::chrono::steady_clock::now() - start < 500ms && client.byte() == -1, "Slow shutdown");
    expect(Session(dir).name == next.name, "Old activity removed new ticket");
}
} // namespace

int main() {
    Directory dir;
    sessionTests(dir);
    expect(access(dir.path().c_str(), F_OK) == -1, "Ticket survived shutdown");
    std::cout << "PASS Relay connection, acknowledgements, timeout, masking and shutdown\n";
}
