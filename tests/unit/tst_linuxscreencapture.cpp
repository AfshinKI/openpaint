// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform/LinuxScreenCapture.h"
#include "platform/PipeWireFrame.h"
#include "platform/WaylandRegionChooser.h"
#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVirtualObject>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QtTest>
#include <array>
#include <spa/buffer/buffer.h>
#include <spa/param/video/raw.h>

using namespace openpaint;
namespace {
class Portal : public QDBusVirtualObject {
  public:
    QStringList calls;
    QString request, session;
    QVariantMap options;
    bool allowRemote = false;
    QString introspect(const QString&) const override {
        return {};
    }
    bool handleMessage(const QDBusMessage& message, const QDBusConnection& bus) override {
        calls.append(message.member());
        if (message.member() == "Close") {
            bus.send(message.createReply());
            return true;
        }
        if (message.member() == "OpenPipeWireRemote") {
            if (allowRemote) {
                QFile device(QProcess::nullDevice());
                if (!device.open(QIODevice::ReadOnly))
                    return false;
                return bus.send(message.createReply(
                    QVariant::fromValue(QDBusUnixFileDescriptor(device.handle()))));
            }
            return bus.send(
                message.createErrorReply(QDBusError::AccessDenied, "Generated fixture denial"));
        }
        options = qdbus_cast<QVariantMap>(message.arguments().last());
        auto sender = message.service().mid(1);
        sender.replace('.', '_');
        const QString base = QStringLiteral("/org/freedesktop/portal/desktop/");
        request = base + "request/" + sender + "/" + options.value("handle_token").toString();
        if (message.member() == "CreateSession")
            session =
                base + "session/" + sender + "/" + options.value("session_handle_token").toString();
        return bus.send(message.createReply(QVariant::fromValue(QDBusObjectPath(request))));
    }
    void respond(const QDBusConnection& bus, uint code, QVariantMap results = {}) {
        auto signal =
            QDBusMessage::createSignal(request, "org.freedesktop.portal.Request", "Response");
        signal << code << results;
        bus.send(signal);
    }
};
} // namespace

class LinuxScreenCaptureTest : public QObject {
    Q_OBJECT
  private slots:
    void regionChooserCoordinates() {
        const QList<CaptureFrame> layout{{"Left", {-640, -200, 640, 480}, {}},
                                         {"Right", {0, 0, 800, 600}, {}}};
        const auto parse = [&](QByteArray value) {
            return WaylandRegionChooser::parseRegion(value, layout);
        };
        QCOMPARE(parse("-632 -190 70 90\n"), QRect(-632, -190, 70, 90));
        QCOMPARE(parse("-36 12 99 72"), QRect(-36, 12, 99, 72));
        QVERIFY(parse("-650 -180 32 40").isNull());
        QVERIFY(parse("380 -180 32 40").isNull()); // Gap above the right monitor.
        QVERIFY(parse("12 48 0 3").isNull());
        QVERIFY(parse("12 48 2147483647 3").isNull());
        QVERIFY(parse("x 48 8 3").isNull());
    }
    void monitorIdentity() {
        const CaptureFrame left{"left", QRect(-900, 0, 900, 700), {}};
        const CaptureFrame right{"right", QRect(0, 0, 1200, 800), {}};
        const CaptureFrame sameSize{"upper", QRect(0, -800, 1200, 800), {}};
        const QList<CaptureFrame> outputs{left, right, sameSize};
        auto match = resolvePortalMonitor(outputs, QPoint(-900, 0), QSize(1800, 1400));
        QCOMPARE(match.name, left.name);
        QCOMPARE(match.geometry, left.geometry);
        QCOMPARE(resolvePortalMonitor(outputs, std::nullopt, QSize(900, 700)).name, left.name);
        QVERIFY(resolvePortalMonitor(outputs, std::nullopt, QSize(1200, 800)).geometry.isNull());
        QVERIFY(resolvePortalMonitor(outputs, std::nullopt, std::nullopt).geometry.isNull());
        QVERIFY(resolvePortalMonitor(outputs, QPoint(99, 99), QSize(900, 700)).geometry.isNull());
        const CaptureFrame mirror{"mirror", right.geometry, {}};
        QVERIFY(resolvePortalMonitor({right, mirror}, QPoint(), right.geometry.size())
                    .geometry.isNull());
        QCOMPARE(resolvePortalMonitor({right}, std::nullopt, std::nullopt).geometry,
                 right.geometry);
    }
    void pixelsRespectStrideAndFormat() {
        std::array<uchar, 24> bytes{0, 0, 0, 0, 30, 20, 10, 0, 6,  5,  4,  0,
                                    0, 0, 0, 0, 9,  8,  7,  0, 90, 80, 70, 0};
        spa_chunk chunk{4, 20, 12, 0};
        spa_data plane{};
        plane.chunk = &chunk;
        plane.maxsize = bytes.size();
        plane.data = bytes.data();
        spa_buffer buffer{};
        buffer.n_datas = 1;
        buffer.datas = &plane;
        auto image = copyPipeWireFrame(buffer, SPA_VIDEO_FORMAT_BGRx, {2, 2});
        QCOMPARE(image.size(), QSize(2, 2));
        QCOMPARE(image.pixel(0, 0), qRgb(10, 20, 30));
        QCOMPARE(image.pixel(1, 1), qRgb(70, 80, 90));
        bytes[6] = 42;
        QCOMPARE(image.pixel(0, 0), qRgb(10, 20, 30));
        chunk.stride = -12;
        QCOMPARE(copyPipeWireFrame(buffer, SPA_VIDEO_FORMAT_RGBA, {2, 2}).pixel(1, 0),
                 qRgb(90, 80, 70));
        chunk.size = 19;
        QVERIFY(copyPipeWireFrame(buffer, SPA_VIDEO_FORMAT_BGRx, {2, 2}).isNull());
        chunk.size = 20;
        chunk.flags = SPA_CHUNK_FLAG_CORRUPTED;
        QVERIFY(copyPipeWireFrame(buffer, SPA_VIDEO_FORMAT_BGRx, {2, 2}).isNull());
    }
    void portalLifecycle() {
        const auto daemon = QStandardPaths::findExecutable("dbus-daemon");
        if (daemon.isEmpty())
            QSKIP("A private dbus-daemon is required for the portal integration case.");
        QProcess process;
        process.start(daemon, {"--session", "--nofork", "--print-address=1"});
        QVERIFY(process.waitForStarted());
        auto stop = qScopeGuard([&] {
            process.terminate();
            process.waitForFinished(3000);
        });
        if (!process.waitForReadyRead(3000))
            QSKIP("A private session bus could not start in this environment.");
        const auto address = QString::fromUtf8(process.readLine()).trimmed();
        auto service = QDBusConnection::connectToBus(address, "openpaint-test-portal");
        auto client = QDBusConnection::connectToBus(address, "openpaint-test-client");
        auto disconnect = qScopeGuard([&] {
            QDBusConnection::disconnectFromBus(service.name());
            QDBusConnection::disconnectFromBus(client.name());
        });
        QVERIFY(service.isConnected());
        QVERIFY(client.isConnected());
        Portal portal;
        QVERIFY(service.registerVirtualObject("/org/freedesktop/portal/desktop", &portal,
                                              QDBusConnection::SubPath));
        QVERIFY(service.registerService("org.freedesktop.portal.Desktop"));
        LinuxScreenCapture capture(client, nullptr);
        QSignalSpy cancelled(&capture, &LinuxScreenCapture::cancelled);
        QSignalSpy failed(&capture, &LinuxScreenCapture::failed);
        QSignalSpy captured(&capture, &LinuxScreenCapture::captured);
        capture.start(true);
        QTRY_VERIFY(portal.calls.contains("CreateSession"));
        portal.respond(service, 0, {{"session_handle", portal.session}});
        QTRY_VERIFY(portal.calls.contains("SelectSources"));
        QCOMPARE(portal.options.value("types").toUInt(), 1u);
        QVERIFY(portal.options.value("multiple").toBool());
        QVERIFY(!portal.options.contains("restore_token"));
        portal.respond(service, 0);
        QTRY_VERIFY(portal.calls.contains("Start"));
        portal.respond(service, 1);
        QTRY_COMPARE(cancelled.count(), 1);
        QTRY_VERIFY(portal.calls.contains("Close"));
        QVERIFY(!portal.calls.contains("OpenPipeWireRemote"));
        portal.calls.clear();
        capture.start(false);
        QTRY_VERIFY(portal.calls.contains("CreateSession"));
        capture.cancel();
        QTRY_COMPARE(portal.calls.count("Close"), 2); // Request and session.
        portal.respond(service, 0, {{"session_handle", portal.session}});
        QCoreApplication::processEvents();
        QVERIFY(!portal.calls.contains("SelectSources"));
        QCOMPARE(cancelled.count(), 2);
        QVERIFY(captured.isEmpty());
        QVERIFY(failed.isEmpty());

        portal.calls.clear();
        capture.start(false);
        QTRY_VERIFY(portal.calls.contains("CreateSession"));
        portal.respond(service, 0, {{"session_handle", portal.session}});
        QTRY_VERIFY(portal.calls.contains("SelectSources"));
        QVERIFY(!portal.options.value("multiple").toBool());
        portal.respond(service, 0);
        QTRY_VERIFY(portal.calls.contains("Start"));
        using Streams = QList<std::pair<quint32, QVariantMap>>;
        qDBusRegisterMetaType<Streams::value_type>();
        qDBusRegisterMetaType<Streams>();
        Streams streams{
            {7, {{"position", QPoint(0, 0)}, {"size", QSize(128, 64)}, {"source_type", 1u}}}};
        portal.respond(service, 0, {{"streams", QVariant::fromValue(streams)}});
        QTRY_VERIFY(portal.calls.contains("OpenPipeWireRemote"));
        QTRY_COMPARE(failed.count(), 1);
        QTRY_VERIFY(portal.calls.contains("Close"));
        QVERIFY(captured.isEmpty());
        QCOMPARE(cancelled.count(), 2);

        LinuxScreenCapture previews(
            client, nullptr,
            [](const QDBusUnixFileDescriptor&, QList<PortalMonitor> monitors,
               const std::atomic_bool&, QSize bound) {
                auto frame = monitors.first().frame;
                frame.pixels =
                    QImage(bound.isValid() ? bound : QSize(320, 240), QImage::Format_RGB32);
                frame.pixels.fill(bound.isValid() ? Qt::red : Qt::blue);
                return PortalFrameResult{{frame}, {}};
            });
        QSignalSpy ready(&previews, &LinuxScreenCapture::previewsReady);
        QSignalSpy finished(&previews, &LinuxScreenCapture::captured);
        QSignalSpy previewCancelled(&previews, &LinuxScreenCapture::cancelled);
        QSignalSpy previewFailed(&previews, &LinuxScreenCapture::failed);
        portal.allowRemote = true;
        auto openPicker = [&] {
            portal.calls.clear();
            previews.startMonitorPreviews();
            QTRY_COMPARE(portal.calls.count("CreateSession"), 1);
            portal.respond(service, 0, {{"session_handle", portal.session}});
            QTRY_COMPARE(portal.calls.count("SelectSources"), 1);
            QVERIFY(portal.options.value("multiple").toBool());
            portal.respond(service, 0);
            QTRY_COMPARE(portal.calls.count("Start"), 1);
            portal.respond(service, 0, {{"streams", QVariant::fromValue(streams)}});
            QTRY_COMPARE(ready.count(), 1);
            QCOMPARE(portal.calls.count("OpenPipeWireRemote"), 1);
            QVERIFY(!portal.calls.contains("Close"));
        };
        openPicker();
        const auto thumbs = ready.takeFirst().at(0).value<QList<CaptureFrame>>();
        QCOMPARE(thumbs.size(), 1);
        QCOMPARE(thumbs.first().pixels.size(), QSize(240, 160));
        QCOMPARE(thumbs.first().pixels.pixelColor(0, 0), QColor(Qt::red));
        QVERIFY(finished.isEmpty());
        previews.captureMonitor(thumbs.first());
        QTRY_COMPARE(finished.count(), 1);
        const auto fresh = finished.takeFirst().at(0).value<QList<CaptureFrame>>().first();
        QCOMPARE(fresh.pixels.size(), QSize(320, 240));
        QCOMPARE(fresh.pixels.pixelColor(0, 0), QColor(Qt::blue));
        QCOMPARE(portal.calls.count("Start"), 1);
        QCOMPARE(portal.calls.count("OpenPipeWireRemote"), 2);
        QTRY_COMPARE(portal.calls.count("Close"), 1);
        openPicker();
        ready.clear();
        previews.cancel();
        QTRY_COMPARE(portal.calls.count("Close"), 1);
        QCOMPARE(previewCancelled.count(), 1);
        QCOMPARE(portal.calls.count("OpenPipeWireRemote"), 1);
        openPicker();
        previews.captureMonitor({"unshared", QRect(4, 6, 16, 12), {}});
        QTRY_COMPARE(portal.calls.count("Close"), 1);
        QCOMPARE(portal.calls.count("OpenPipeWireRemote"), 1);
        QCOMPARE(previewFailed.count(), 1);
        QVERIFY(finished.isEmpty());
    }
};

QTEST_MAIN(LinuxScreenCaptureTest)
#include "tst_linuxscreencapture.moc"
