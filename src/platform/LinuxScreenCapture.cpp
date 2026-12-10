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
#include <algorithm>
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
    QList<CaptureFrame> outputs;
    for (const auto* screen : QGuiApplication::screens())
        outputs.append({screen->name(), screen->geometry(), {}});
    streams.beginArray();
    while (!streams.atEnd()) {
        quint32 node = 0;
        QVariantMap props;
        streams.beginStructure();
        streams >> node >> props;
        streams.endStructure();
        if (!node || monitors.size() >= outputs.size() ||
            props.value(QStringLiteral("source_type"), 1u).toUInt() != 1u)
            return {};
        const auto origin = pair(props.value(QStringLiteral("position")));
        const auto size = pair(props.value(QStringLiteral("size")));
        const auto logicalSize = size ? std::optional<QSize>({size->x(), size->y()}) : std::nullopt;
        const auto frame = resolvePortalMonitor(outputs, origin, logicalSize);
        if (!frame.geometry.isValid())
            return {};
        for (const auto& monitor : monitors) {
            if (monitor.node == node || monitor.frame.geometry == frame.geometry)
                return {};
        }
        monitors.append(
            {node, props.value(QStringLiteral("pipewire-serial")).toULongLong(), frame});
    }
    streams.endArray();
    return monitors;
}
} // namespace

CaptureFrame resolvePortalMonitor(const QList<CaptureFrame>& outputs,
                                  std::optional<QPoint> position,
                                  std::optional<QSize> logicalSize) {
    if (outputs.isEmpty() || (logicalSize && logicalSize->isEmpty()))
        return {};
    if (outputs.size() == 1)
        return outputs.first();
    // Portal IDs are opaque. Match an explicit compositor origin before using an optional
    // size to disambiguate mirrored origins. Without an origin, accept only a unique size.
    QList<CaptureFrame> matches;
    for (const auto& output : outputs) {
        if (position ? output.geometry.topLeft() == *position
                     : logicalSize && output.geometry.size() == *logicalSize)
            matches.append(output);
    }
    if (matches.size() > 1 && logicalSize)
        matches.removeIf(
            [logicalSize](const auto& frame) { return frame.geometry.size() != *logicalSize; });
    // Keep Qt's coordinate space even if the reported compositor size differs under scaling.
    return matches.size() == 1 ? matches.first() : CaptureFrame{};
}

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
LinuxScreenCapture::LinuxScreenCapture(QDBusConnection bus, QObject* parent, FrameReader readFrames)
    : QObject(parent), bus_(std::move(bus)), readFrames_(readFrames) {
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
    begin(multiple, false);
}
void LinuxScreenCapture::startMonitorPreviews() {
    begin(true, true);
}
void LinuxScreenCapture::begin(bool multiple, bool previews) {
    cleanup();
    if (!bus_.isConnected()) {
        emit failed(tr("Connect to a desktop with a screen sharing portal to take a screenshot."));
        return;
    }
    multiple_ = multiple;
    previews_ = previews;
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
    case Stage::Start: {
        auto monitors = monitorList(results.value(QStringLiteral("streams")));
        if (monitors.isEmpty()) {
            fail(tr("The desktop did not identify the shared monitor reliably. Check the display "
                    "layout and try again."));
            return;
        }
        if (previews_)
            approved_ = monitors;
        openRemote(std::move(monitors));
        break;
    }
    default:
        break;
    }
}

void LinuxScreenCapture::captureMonitor(const CaptureFrame& monitor) {
    if (stage_ != Stage::ChoosingMonitor)
        return;
    const auto chosen = std::ranges::find_if(approved_, [&](const auto& entry) {
        return entry.frame.geometry == monitor.geometry && entry.frame.name == monitor.name;
    });
    if (chosen == approved_.end()) {
        fail(tr("This monitor was not shared. Choose Monitor again to change the selection."));
        return;
    }
    previews_ = false;
    openRemote({*chosen});
}
void LinuxScreenCapture::openRemote(QList<PortalMonitor> monitors) {
    stage_ = Stage::Remote;
    timeout_.start(30000);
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
            if (previews_) {
                timeout_.stop();
                stage_ = Stage::ChoosingMonitor;
                emit previewsReady(result.frames);
                return;
            }
            cleanup();
            emit captured(result.frames);
        });
        frames->setFuture(QtConcurrent::run(
            [fd = reply.value(), monitors, stop, read = readFrames_, previews = previews_] {
                return read(fd, monitors, *stop, previews ? QSize(240, 160) : QSize{});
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
    approved_.clear();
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
