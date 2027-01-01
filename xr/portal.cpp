// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "portal.hpp"
#include "selection.hpp"

#include <QDBusArgument>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QScopeGuard>
#include <QTimer>
#include <QUuid>
#include <stdexcept>
#include <utility>

namespace ptb {
namespace {
constexpr auto service = "org.freedesktop.portal.Desktop";
constexpr auto desktop = "/org/freedesktop/portal/desktop";
constexpr auto screenCast = "org.freedesktop.portal.ScreenCast";
constexpr auto requestInterface = "org.freedesktop.portal.Request";
constexpr auto sessionInterface = "org.freedesktop.portal.Session";
constexpr int callTimeout = 10000;

QString token()
{
    return "ptb_" + QUuid::createUuid().toString(QUuid::Id128);
}

QString handle(const QDBusConnection &bus, const QString &kind, const QString &id)
{
    const auto sender = bus.baseService().mid(1).replace('.', '_');
    return QString(desktop) + "/" + kind + "/" + sender + "/" + id;
}

} // namespace

Portal::Portal()
{
    auto *watcher = new QDBusServiceWatcher(service, bus_, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &previous, const QString &) {
                if (!previous.isEmpty() && previous == owner_) sessionClosed();
            });
}

Portal::~Portal()
{
    closeHandles();
}

void Portal::closeHandles()
{
    if (!pending_.isEmpty())
        bus_.send(QDBusMessage::createMethodCall(owner_, pending_, requestInterface, "Close"));
    if (!session_.isEmpty())
        bus_.send(QDBusMessage::createMethodCall(owner_, session_, sessionInterface, "Close"));
    pending_.clear();
    session_.clear();
    remote_ = {};
    closed_ = true;
}

bool Portal::closed() const
{
    return closed_ || !bus_.isConnected();
}

int Portal::takeFd()
{
    return closed() || !remote_.isValid() ? -1 : remote_.takeFileDescriptor();
}

void Portal::cancel()
{
    cancelled_ = true;
    wait_.quit();
    closeHandles();
}

void Portal::sessionClosed()
{
    closed_ = true;
    wait_.quit();
}

void Portal::response(const QDBusMessage &message)
{
    if (message.path() != pending_ || reply_.type() != QDBusMessage::InvalidMessage) return;
    reply_ = message;
    wait_.quit();
}

QVariantMap Portal::request(const QString &method, QVariantList args, QVariantMap options)
{
    // The response can arrive before the synchronous method reply.
    const auto id = token();
    options.insert("handle_token", id);
    args.append(options);
    pending_ = handle(bus_, "request", id);
    reply_ = {};
    if (!bus_.connect(owner_, pending_, requestInterface, "Response", this, SLOT(response(QDBusMessage))))
        throw std::runtime_error("Cannot listen for the desktop's sharing decision.");

    auto call = QDBusMessage::createMethodCall(owner_, desktop, screenCast, method);
    call.setArguments(args);
    QDBusReply<QDBusObjectPath> path = bus_.call(call, QDBus::Block, callTimeout);
    if (!path.isValid() || path.value().path() != pending_)
        throw std::runtime_error("The desktop could not start this sharing request.");

    QTimer timeout;
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, &wait_, &QEventLoop::quit);
    timeout.start(120000);
    if (!closed() && reply_.type() == QDBusMessage::InvalidMessage) wait_.exec();
    if (cancelled_) throw std::runtime_error("Sharing cancelled.");
    if (closed()) throw std::runtime_error("The desktop ended the sharing session.");
    if (reply_.type() == QDBusMessage::InvalidMessage)
        throw std::runtime_error("The sharing request timed out or was interrupted.");
    pending_.clear();
    if (reply_.signature() != "ua{sv}")
        throw std::runtime_error("The desktop returned an invalid sharing decision.");
    const auto values = reply_.arguments();
    if (values[0].toUInt() == 1) throw std::runtime_error("Sharing cancelled.");
    if (values[0].toUInt() != 0) throw std::runtime_error("The desktop declined the sharing request.");
    return qdbus_cast<QVariantMap>(values[1]);
}

void Portal::open(bool virtualOutput)
{
    if (closed() || !owner_.isEmpty())
        throw std::runtime_error("A fresh portal session and a running desktop are required.");
    auto cleanup = qScopeGuard([this] { closeHandles(); });

    // Activate the portal, then pin all calls and signals to the same owner.
    auto query = QDBusMessage::createMethodCall(service, desktop, "org.freedesktop.DBus.Properties", "GetAll");
    query << QString(screenCast);
    const auto answer = bus_.call(query, QDBus::Block, callTimeout);
    QDBusReply<QVariantMap> properties = answer;
    if (!properties.isValid() || !answer.service().startsWith(':'))
        throw std::runtime_error("No desktop screen sharing portal is available.");
    owner_ = answer.service();
    const auto caps = properties.value();
    const uint type = virtualOutput ? 4u : 2u; // VIRTUAL or WINDOW, never MONITOR.
    if (!(caps.value("AvailableSourceTypes").toUInt() & type))
        throw std::runtime_error(virtualOutput ? "The desktop cannot create a virtual display."
                                              : "The desktop cannot share a single window.");

    const auto id = token();
    session_ = handle(bus_, "session", id);
    if (!bus_.connect(owner_, session_, sessionInterface, "Closed", this, SLOT(sessionClosed())))
        throw std::runtime_error("Cannot monitor the sharing session.");
    const auto created = request("CreateSession", {}, {{"session_handle_token", id}});
    if (created.value("session_handle").toString() != session_)
        throw std::runtime_error("The desktop returned an unexpected sharing session.");

    const auto session = QVariant::fromValue(QDBusObjectPath(session_));
    QVariantMap options{{"types", type}, {"multiple", false}};
    if (caps.value("AvailableCursorModes").toUInt() & 2u) options.insert("cursor_mode", 2u);
    if (caps.value("version").toUInt() >= 4) options.insert("persist_mode", 0u);
    request("SelectSources", {session}, options);
    const auto started = request("Start", {session, QString()}, {});
    const auto streams = started.value("streams").value<QDBusArgument>();
    if (streams.currentSignature() != "a(ua{sv})")
        throw std::runtime_error("The desktop returned no usable stream.");
    const auto [node, serial] = detail::selectedStream(qdbus_cast<detail::Streams>(streams), type);

    auto call = QDBusMessage::createMethodCall(owner_, desktop, screenCast, "OpenPipeWireRemote");
    call << session << QVariantMap{};
    QDBusReply<QDBusUnixFileDescriptor> fd = bus_.call(call, QDBus::Block, callTimeout);
    if (closed() || !fd.isValid() || !fd.value().isValid())
        throw std::runtime_error("Could not open the selected PipeWire stream.");
    remote_ = fd.value();
    node_ = node;
    serial_ = serial;
    cleanup.dismiss();
}

} // namespace ptb
