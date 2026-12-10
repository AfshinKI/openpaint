// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform/LinuxScreenCapture.h"
#include "BuildConfig.h"
#include "platform/PipeWireFrame.h"
#include <QDBusArgument>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QScreen>
#include <QUuid>
#include <QtConcurrentRun>
#include <optional>

namespace openpaint {
namespace {
const QString desktop = QStringLiteral("org.freedesktop.portal.Desktop");
const QString desktopPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString screenCast = QStringLiteral("org.freedesktop.portal.ScreenCast");
const QString requestIface = QStringLiteral("org.freedesktop.portal.Request");
const QString sessionIface = QStringLiteral("org.freedesktop.portal.Session");
QString token() {
    return QStringLiteral("openpaint") + QUuid::createUuid().toString(QUuid::Id128);
}
void closePortalObject(QDBusConnection& bus, const QString& path, const QString& interface) {
    if (!path.isEmpty())
        bus.send(QDBusMessage::createMethodCall(desktop, path, interface, QStringLiteral("Close")));
}
std::optional<QPoint> pair(const QVariant& value) {
    const auto arg = value.value<QDBusArgument>();
    if (arg.currentSignature() != QStringLiteral("(ii)"))
        return std::nullopt;
    int x = 0, y = 0;
    arg.beginStructure();
    arg >> x >> y;
    arg.endStructure();
    return QPoint(x, y);
}
QList<PortalMonitor> monitorList(const QVariant& value) {
    QList<PortalMonitor> monitors;
    const auto streams = value.value<QDBusArgument>();
    if (streams.currentSignature() != QStringLiteral("a(ua{sv})"))
        return {};
    const auto screens = QGuiApplication::screens();
    streams.beginArray();
    while (!streams.atEnd()) {
        quint32 node = 0;
        QVariantMap props;
        streams.beginStructure();
        streams >> node >> props;
        streams.endStructure();
        if (!node || monitors.size() >= screens.size() ||
            props.value(QStringLiteral("source_type"), 1u).toUInt() != 1u)
            return {};
        const auto origin = pair(props.value(QStringLiteral("position")));
        const auto size = pair(props.value(QStringLiteral("size")));
        QScreen* matched = nullptr;
        for (auto* screen : screens) {
            if (screens.size() == 1 || (origin && *origin == screen->geometry().topLeft())) {
                matched = screen;
                break;
            }
        }
        QRect geometry;
        if (origin && size)
            geometry = QRect(*origin, QSize(size->x(), size->y()));
        else if (matched)
            geometry = matched->geometry();
        else if (size)
            geometry.setSize(QSize(size->x(), size->y()));
        if (!geometry.isValid() && (size || !monitors.isEmpty()))
            return {};
        if (!monitors.isEmpty() && (!origin || monitors.first().frame.name.isEmpty()))
            return {};
        // An unnamed sole monitor can still be captured at its native resolution.
        const QString name = matched  ? matched->name()
                             : origin ? QStringLiteral("Screen %1").arg(monitors.size() + 1)
                                      : QString{};
        monitors.append({node,
                         props.value(QStringLiteral("pipewire-serial")).toULongLong(),
                         {name, geometry, {}}});
    }
    streams.endArray();
    return monitors;
}
} // namespace

void configurePortableCaptureRuntime() {
    const auto kind = QStringLiteral(OPENPAINT_INSTALL_KIND);
    if (kind != QStringLiteral("portable") && kind != QStringLiteral("appimage"))
        return;
    // Resolve the executing slot so a portable update can use its own library and modules
    // even when an older launcher starts the new binary directly.
    const auto executable = QFileInfo(QFileInfo(QStringLiteral("/proc/self/exe")).symLinkTarget());
    const auto root = executable.dir().absoluteFilePath(QStringLiteral("../lib/openpaint-capture"));
    if (!QFileInfo::exists(root + QStringLiteral("/client.conf")))
        return;
    if (!qEnvironmentVariableIsSet("PIPEWIRE_MODULE_DIR"))
        qputenv("PIPEWIRE_MODULE_DIR", QFile::encodeName(root + QStringLiteral("/pipewire-0.3")));
    if (!qEnvironmentVariableIsSet("SPA_PLUGIN_DIR"))
        qputenv("SPA_PLUGIN_DIR", QFile::encodeName(root + QStringLiteral("/spa-0.2")));
    if (!qEnvironmentVariableIsSet("PIPEWIRE_CONFIG_DIR"))
        qputenv("PIPEWIRE_CONFIG_DIR", QFile::encodeName(root));
}

LinuxScreenCapture::LinuxScreenCapture(QObject* parent)
    : LinuxScreenCapture(QDBusConnection::sessionBus(), parent) {}
LinuxScreenCapture::LinuxScreenCapture(QDBusConnection bus, QObject* parent)
    : QObject(parent), bus_(std::move(bus)) {
    timeout_.setSingleShot(true);
    connect(&timeout_, &QTimer::timeout, this, [this] {
        fail(tr("The screen sharing portal did not respond. Open Screenshot to try again."));
    });
}
LinuxScreenCapture::~LinuxScreenCapture() {
    cleanup();
}
QString LinuxScreenCapture::path(const QString& type, const QString& suffix) const {
    auto sender = bus_.baseService().mid(1);
    sender.replace('.', '_');
    return desktopPath + "/" + type + "/" + sender + "/" + suffix;
}
void LinuxScreenCapture::start(bool multiple) {
    cleanup();
    if (!bus_.isConnected()) {
        emit failed(tr("Connect to a desktop with a screen sharing portal to take a screenshot."));
        return;
    }
    multiple_ = multiple;
    stop_ = std::make_shared<std::atomic_bool>(false);
    const QString sessionToken = token();
    session_ = path(QStringLiteral("session"), sessionToken);
    bus_.connect(desktop, session_, sessionIface, QStringLiteral("Closed"), this,
                 SLOT(sessionClosed(QVariantMap, QDBusMessage)));
    request(Stage::Create, QStringLiteral("CreateSession"), {},
            {{QStringLiteral("session_handle_token"), sessionToken}});
}
void LinuxScreenCapture::request(Stage stage, const QString& method, QVariantList args,
                                 QVariantMap options) {
    stage_ = stage;
    const QString requestToken = token();
    request_ = path(QStringLiteral("request"), requestToken);
    options.insert(QStringLiteral("handle_token"), requestToken);
    if (!bus_.connect(desktop, request_, requestIface, QStringLiteral("Response"), this,
                      SLOT(response(uint, QVariantMap, QDBusMessage)))) {
        fail(tr("The screen sharing portal is unavailable."));
        return;
    }
    auto message = QDBusMessage::createMethodCall(desktop, desktopPath, screenCast, method);
    args.append(options);
    message.setArguments(args);
    const QString expected = request_;
    auto* watcher = new QDBusPendingCallWatcher(bus_.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, expected, watcher] {
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        if (request_ != expected)
            return; // An immediate Response or cancellation already advanced the session.
        if (reply.isError()) {
            fail(tr("The desktop screen sharing portal is unavailable. Check your desktop "
                    "permissions."));
            return;
        }
        const auto actual = reply.value().path();
        if (actual != expected) {
            // Older portal versions can choose a path independent of handle_token.
            unsubscribeRequest();
            request_ = actual;
            if (!bus_.connect(desktop, request_, requestIface, QStringLiteral("Response"), this,
                              SLOT(response(uint, QVariantMap, QDBusMessage))))
                fail(tr("The screen sharing portal could not return the capture."));
        }
    });
    timeout_.start(180000);
}
void LinuxScreenCapture::response(uint code, const QVariantMap& results,
                                  const QDBusMessage& message) {
    if (message.path() != request_)
        return;
    unsubscribeRequest();
    if (code == 1) {
        cancel();
        return;
    }
    if (code != 0) {
        fail(tr("Screen capture was denied or is unavailable on this desktop."));
        return;
    }
    const auto session = QVariant::fromValue(QDBusObjectPath(session_));
    switch (stage_) {
    case Stage::Create: {
        const auto handle = results.value(QStringLiteral("session_handle")).toString();
        if (handle != session_) {
            fail(tr("The screen sharing portal returned an invalid session."));
            return;
        }
        request(Stage::Select, QStringLiteral("SelectSources"), {session},
                {{QStringLiteral("types"), 1u}, {QStringLiteral("multiple"), multiple_}});
        break;
    }
    case Stage::Select:
        request(Stage::Start, QStringLiteral("Start"), {session, QString{}}, {});
        break;
    case Stage::Start:
        openRemote(results);
        break;
    default:
        break;
    }
}

void LinuxScreenCapture::openRemote(const QVariantMap& results) {
    const auto monitors = monitorList(results.value(QStringLiteral("streams")));
    if (monitors.isEmpty()) {
        fail(tr("The desktop did not provide a usable monitor layout. Try capturing one monitor."));
        return;
    }
    stage_ = Stage::Remote;
    auto message = QDBusMessage::createMethodCall(desktop, desktopPath, screenCast,
                                                  QStringLiteral("OpenPipeWireRemote"));
    message << QVariant::fromValue(QDBusObjectPath(session_)) << QVariantMap{};
    const auto stop = stop_;
    auto* watcher = new QDBusPendingCallWatcher(bus_.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, stop, monitors, watcher] {
        QDBusPendingReply<QDBusUnixFileDescriptor> reply = *watcher;
        watcher->deleteLater();
        if (*stop)
            return;
        if (reply.isError() || !reply.value().isValid()) {
            fail(tr("The desktop could not open a private screen capture stream."));
            return;
        }
        stage_ = Stage::Frames;
        auto* frames = new QFutureWatcher<PortalFrameResult>(this);
        connect(frames, &QFutureWatcher<PortalFrameResult>::finished, this, [this, stop, frames] {
            const auto result = frames->result();
            frames->deleteLater();
            if (*stop)
                return;
            if (!result.error.isEmpty()) {
                fail(result.error);
                return;
            }
            cleanup();
            emit captured(result.frames);
        });
        frames->setFuture(QtConcurrent::run([fd = reply.value(), monitors, stop] {
            return readPortalFrames(fd, monitors, *stop);
        }));
    });
}
void LinuxScreenCapture::unsubscribeRequest() {
    if (!request_.isEmpty())
        bus_.disconnect(desktop, request_, requestIface, QStringLiteral("Response"), this,
                        SLOT(response(uint, QVariantMap, QDBusMessage)));
    request_.clear();
}
void LinuxScreenCapture::cleanup() {
    timeout_.stop();
    if (stop_)
        stop_->store(true);
    closePortalObject(bus_, request_, requestIface);
    unsubscribeRequest();
    if (!session_.isEmpty()) {
        bus_.disconnect(desktop, session_, sessionIface, QStringLiteral("Closed"), this,
                        SLOT(sessionClosed(QVariantMap, QDBusMessage)));
        closePortalObject(bus_, session_, sessionIface);
        session_.clear();
    }
    stage_ = Stage::Idle;
}
void LinuxScreenCapture::cancel() {
    const bool active = stage_ != Stage::Idle;
    cleanup();
    if (active)
        emit cancelled();
}
void LinuxScreenCapture::fail(const QString& detail) {
    cleanup();
    emit failed(detail);
}
void LinuxScreenCapture::sessionClosed(const QVariantMap&, const QDBusMessage& message) {
    if (message.path() == session_)
        cancel();
}
} // namespace openpaint
