// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusUnixFileDescriptor>
#include <QEventLoop>
#include <cstdint>

namespace ptb {

// One opt-in capture. Pump Qt events on the calling thread while streaming.
class Portal final : public QObject {
    Q_OBJECT
public:
    Portal();
    ~Portal() override;
    void open(bool virtualOutput);
    int takeFd(); // Transfers ownership once. Returns -1 if unavailable.
    std::uint32_t node() const { return node_; }
    std::uint64_t serial() const { return serial_; } // Zero on older portals.
    bool closed() const;

public Q_SLOTS:
    void cancel(); // Call on the Qt thread, including during the picker.

private Q_SLOTS:
    void response(const QDBusMessage &message);
    void sessionClosed();

private:
    QVariantMap request(const QString &method, QVariantList args, QVariantMap options);
    void closeHandles();

    QDBusConnection bus_ = QDBusConnection::sessionBus();
    QString owner_, session_, pending_;
    QEventLoop wait_;
    QDBusMessage reply_;
    QDBusUnixFileDescriptor remote_;
    std::uint32_t node_ = 0;
    std::uint64_t serial_ = 0;
    bool closed_ = false;
    bool cancelled_ = false;
};

} // namespace ptb
