// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "wire.hpp"

#include <QCoreApplication>
#include <QImage>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

namespace {
constexpr auto ticket = "1234567890abcdef1234567890abcdef";
const QByteArray input = QByteArray(ticket) + '\n';
const QByteArray hello = QByteArray("PTB1") + ticket;

void expect(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

// Exercise the executable, including its synthetic source, over a real local
// socket. The test never opens a desktop portal or contacts an ADB device.
struct Run {
    QTemporaryDir directory;
    QLocalServer server;
    QProcess sender;
    QLocalSocket* socket{};

    explicit Run(const QByteArray& data = input) {
        expect(directory.isValid() && server.listen(directory.filePath("receiver")), "Listen failed");
        sender.setProcessChannelMode(QProcess::MergedChannels);
        sender.start(QCoreApplication::arguments().at(1), {"--test-card", server.fullServerName()});
        expect(sender.waitForStarted(2000), "Cannot start sender");
        sender.write(data);
        sender.closeWriteChannel();
        expect(sender.waitForBytesWritten(2000), "Cannot supply test ticket");
    }

    void accept() {
        expect(server.waitForNewConnection(4000), "Sender failed to connect");
        socket = server.nextPendingConnection();
        expect(socket != nullptr, "No sender");
    }

    void write(const QByteArray& data) const {
        expect(socket->write(data) == data.size() && socket->waitForBytesWritten(1000), "Write failed");
    }

    QByteArray read(qint64 size) const {
        while (socket->bytesAvailable() < size)
            expect(socket->waitForReadyRead(2000), "Frame timed out");
        return socket->read(size);
    }

    void frame() const {
        const auto header = read(4);
        std::array<std::uint8_t, 4> bytes{};
        std::copy_n(header.data(), 4, bytes.data());
        const auto size = ptb::relay::length(bytes);
        expect(size > 0 && size <= ptb::relay::maxFrame, "Bad JPEG length");
        const auto image = QImage::fromData(read(size), "JPEG");
        expect(image.size() == QSize(1280,720), "Bad JPEG geometry");
        const auto white = image.pixelColor(32,32);
        expect(white.red()>180 && white.green()>180 && white.blue()>180, "Wrong test pattern");
    }

    void finish(int code, const char* diagnostic) {
        expect(sender.waitForFinished(4000), "Sender did not stop");
        const auto output = sender.readAll();
        expect(!output.contains(ticket), "Sender exposed a ticket");
        if (sender.exitStatus()!=QProcess::NormalExit || sender.exitCode()!=code || !output.contains(diagnostic)) {
            std::cerr << output.constData();
            throw std::runtime_error("Wrong sender result");
        }
    }
};

void rejected() {
    for (const auto& data : {input.toUpper(), input.chopped(1), input + 'x'}) {
        Run run(data);
        run.finish(1, "invalid Relay ticket");
        expect(!run.server.waitForNewConnection(10), "Malformed ticket reached the receiver");
    }
    Run run;
    run.accept();
    run.write(hello.chopped(1) + '0');
    run.finish(1, "Wrong Relay session");
    run.socket->waitForReadyRead(100);
    expect(!run.socket->bytesAvailable(), "Wrong receiver saw capture bytes");
}

void flow() {
    Run run;
    run.accept();
    run.write(hello.left(5));
    expect(!run.socket->waitForReadyRead(60), "Sent before the complete greeting");
    run.write(hello.mid(5));
    run.frame();
    expect(!run.socket->bytesAvailable() && !run.socket->waitForReadyRead(125), "Queued an unacknowledged frame");
    run.write("V");
    run.frame();
    run.sender.terminate();
    run.finish(0, "acknowledged the first submitted frame");
}

void loss() {
    for (int i=0; i<3; ++i) {
        Run run;
        run.accept();
        run.write(hello);
        run.frame();
        if (i==0) run.socket->abort();
        if (i==1) run.write("K");
        run.finish(1, i==0 ? "disconnected" : i==1 ? "Unexpected Relay acknowledgement" : "timed out");
    }
}
} // namespace

int main(int argc, char** argv) try {
    QCoreApplication app(argc, argv);
    expect(argc==2, "Pass the ptb-send executable as the only argument");
    rejected();
    flow();
    loss();
    std::cout << "PASS Relay ticket, synthetic JPEG, flow control, shutdown and connection loss\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
