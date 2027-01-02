// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "presentation.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QImage>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QTemporaryDir>
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>

using namespace std::chrono_literals;
using namespace ptb::relay;

namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

// On Linux Qt takes the place of Android's NDK decoder.
bool decode(std::span<const std::uint8_t> data, std::vector<std::uint8_t>& out) {
    auto image = QImage::fromData(data.data(), int(data.size()), "JPEG");
    if (image.size() != QSize(1280,720)) return false;
    image = image.convertToFormat(QImage::Format_RGBA8888);
    out.assign(image.constBits(), image.constBits() + image.sizeInBytes());
    return true;
}

// Forward bytes like ADB, without an Android device. The two endpoints are
// the production sender and receiver (accepting the test user's UID here).
void forward(QLocalSocket& from, QLocalSocket& to) {
    auto data = from.readAll();
    if (data.isEmpty()) return;
    require(to.write(data) == data.size(), "Forward failed");
    to.flush();
}

void run(const QString& executable) {
    QTemporaryDir directory;
    require(directory.isValid(), "No working directory");
    Presentation link(directory.path().toStdString(), decode);
    auto now = Presentation::Clock::now();
    auto tick = [&] { return link.update(true, true, false, now); };
    require(tick() == View::waiting && link.changed(), "Receiver not ready");
    link.submitted();
    require(tick() == View::waiting && !link.changed(), "Repeated status upload");

    QFile record(directory.filePath("ptb-relay"));
    require(record.open(QIODevice::ReadOnly), "Missing ticket");
    const auto fields = record.readAll().split(' ');
    require(fields.size() == 2, "Malformed ticket");
    record.close();
    QLocalServer server;
    require(server.listen(directory.filePath("forward")), "Cannot listen");
    QProcess sender;
    sender.start(executable, {"--test-card", server.fullServerName()});
    require(sender.waitForStarted(3000), "Cannot start sender");
    sender.write(fields[1]);
    sender.closeWriteChannel();
    require(sender.waitForBytesWritten(2000), "Cannot supply ticket");
    require(server.waitForNewConnection(4000), "Sender failed to connect");
    auto* desktop = server.nextPendingConnection();
    require(desktop, "Missing desktop connection");

    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    require(std::size_t(fields[0].size()) < sizeof(address.sun_path), "Oversized address");
    std::memcpy(address.sun_path + 1, fields[0].constData(), fields[0].size());
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    require(fd >= 0 && !connect(fd, reinterpret_cast<sockaddr*>(&address),
            offsetof(sockaddr_un, sun_path)+1+fields[0].size()), "Cannot connect to receiver");
    QLocalSocket headset;
    require(headset.setSocketDescriptor(fd), "Cannot forward to receiver");
    const auto limit = Presentation::Clock::now() + 6s;
    int count = 0;
    while (count < 4 && Presentation::Clock::now() < limit) {
        QCoreApplication::processEvents();
        forward(headset, *desktop);
        forward(*desktop, headset);
        if (tick() == View::live && link.changed()) {
            const auto& pixels = link.pixels();
            require(pixels.size() == 1280*720*4 && pixels[0] > 170, "Wrong test pattern");
            link.submitted();
            ++count;
        }
        std::this_thread::sleep_for(2ms);
    }
    require(count == 4, "Expected four frame round trips");
    sender.terminate();
    require(sender.waitForFinished(3000) && sender.exitCode()==0, "Sender shutdown failed");
    headset.abort();
    for (int i=0; i<500 && tick()==View::live; ++i) std::this_thread::sleep_for(2ms);
    require(tick() == View::offline && link.changed(), "Unmasked on disconnect");
    link.submitted();
    now += 14999ms;
    require(tick() == View::offline && !link.changed(), "Expired early");
    now += 1ms;
    require(tick() == View::hidden && !record.exists(), "Stale listener or placeholder");

    require(tick() == View::waiting, "Cannot start second session");
    require(link.update(true,true,true,now) == View::paused && !record.exists(), "Pause leaked listener");
    require(tick() == View::waiting && record.exists(), "Cannot resume");
    require(link.update(true,false,false,now) == View::inactive && !record.exists(), "Focus leak");
    require(link.update(false,true,false,now) == View::hidden && !record.exists(), "Hide leak");
}
} // namespace

int main(int argc, char** argv) try {
    QCoreApplication app(argc, argv);
    require(argc == 2, "Pass the sender executable");
    run(QCoreApplication::arguments().at(1));
    std::cout << "PASS capture, JPEG, delivery, acknowledgement, disconnect, expiry and focus\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
