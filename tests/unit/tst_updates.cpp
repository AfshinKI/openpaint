// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateTestOwnership.h"
#include "updates/UpdateService.h"
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QtTest>
#include <algorithm>
#include <archive.h>
#include <archive_entry.h>
#include <cstring>

struct Response {
    QByteArray body = R"({"tag_name":"v999.0.0","draft":false,"prerelease":false})";
    int status = 200;
    QNetworkReply::NetworkError error = QNetworkReply::NoError;
    QList<QPair<QByteArray, QByteArray>> headers;
    bool finish = true;
    QUrl redirect;
    std::function<void()> afterFinish;
};
class FakeReply : public QNetworkReply {
  public:
    FakeReply(const QNetworkRequest& request, Response response, QObject* parent)
        : QNetworkReply(parent), body_(response.body) {
        setRequest(request);
        setUrl(request.url());
        setOperation(QNetworkAccessManager::GetOperation);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, response.status);
        if (!response.redirect.isEmpty())
            setAttribute(QNetworkRequest::RedirectionTargetAttribute, response.redirect);
        for (const auto& header : response.headers)
            setRawHeader(header.first, header.second);
        open(QIODevice::ReadOnly);
        if (response.finish)
            QTimer::singleShot(0, this, [this, response] {
                if (isFinished())
                    return;
                if (response.error != NoError)
                    setError(response.error, "Synthetic failure");
                emit readyRead();
                if (isFinished())
                    return;
                setFinished(true);
                emit finished();
                if (response.afterFinish)
                    response.afterFinish();
            });
    }
    void abort() override {
        if (isFinished())
            return;
        setError(OperationCanceledError, "Cancelled");
        setFinished(true);
        emit finished();
    }
    qint64 bytesAvailable() const override {
        return body_.size() - offset_ + QNetworkReply::bytesAvailable();
    }

  protected:
    qint64 readData(char* data, qint64 maximum) override {
        const auto count = (std::min)(maximum, qint64(body_.size() - offset_));
        if (count <= 0)
            return -1;
        std::memcpy(data, body_.constData() + offset_, size_t(count));
        offset_ += count;
        return count;
    }

  private:
    QByteArray body_;
    qint64 offset_ = 0;
};
class FakeNetwork : public QNetworkAccessManager {
  public:
    Response next;
    QList<Response> queued;
    QList<QNetworkRequest> requests;

  protected:
    QNetworkReply* createRequest(Operation operation, const QNetworkRequest& request,
                                 QIODevice* outgoing) override {
        Q_ASSERT(operation == GetOperation && !outgoing);
        requests.append(request);
        return new FakeReply(request, queued.isEmpty() ? next : queued.takeFirst(), this);
    }
};
class UpdatesTest : public QObject {
    Q_OBJECT
  private slots:
    void automaticDownloadStagesForNextLaunch() {
#if !defined(Q_OS_LINUX) && !defined(Q_OS_WIN)
        QSKIP("Automatic installers currently target Linux portable and Windows packages.");
#endif
        ScopedUpdateTestOwner owner;
        QVERIFY(owner.valid());
        QTemporaryDir directory;
#ifdef Q_OS_WIN
        const QByteArray installedMarker(
            R"({"schema":1,"version":"3.0.0","architecture":"x64","platform":"windows"})");
        const QByteArray candidateMarker(
            R"({"schema":1,"version":"999.0.0","architecture":"x64","platform":"windows"})");
        const QString prefix("OpenPaint-999.0.0-windows-x64"), name(prefix + "-portable.zip"),
            executable("app/openpaint.exe");
#else
        const QByteArray installedMarker(
            R"({"schema":1,"version":"3.0.0","architecture":"x86_64"})");
        const QByteArray candidateMarker(
            R"({"schema":1,"version":"999.0.0","architecture":"x86_64"})");
        const QString prefix("OpenPaint-999.0.0-linux-x86_64"), name(prefix + ".tar.gz"),
            executable("usr/bin/openpaint");
#endif
        QFile marker(directory.filePath("openpaint-portable.json"));
        QVERIFY(marker.open(QIODevice::WriteOnly));
        QCOMPARE(marker.write(installedMarker), installedMarker.size());
        marker.close();
        QByteArray archiveBytes(64 * 1024, '\0');
        size_t written = 0;
        auto* writer = archive_write_new();
#ifdef Q_OS_WIN
        QCOMPARE(archive_write_set_format_zip(writer), ARCHIVE_OK);
#else
        QCOMPARE(archive_write_set_format_pax_restricted(writer), ARCHIVE_OK);
        QCOMPARE(archive_write_add_filter_gzip(writer), ARCHIVE_OK);
#endif
        QCOMPARE(archive_write_open_memory(writer, archiveBytes.data(), size_t(archiveBytes.size()),
                                           &written),
                 ARCHIVE_OK);
        const QList<QPair<QString, QByteArray>> files{{"openpaint-portable.json", candidateMarker},
                                                      {executable, "synthetic executable fixture"}};
        for (const auto& file : files) {
            auto* entry = archive_entry_new();
            archive_entry_set_pathname(entry, (prefix + '/' + file.first).toUtf8().constData());
            archive_entry_set_filetype(entry, AE_IFREG);
            archive_entry_set_perm(entry, file.first == executable ? 0755 : 0644);
            archive_entry_set_size(entry, file.second.size());
            QCOMPARE(archive_write_header(writer, entry), ARCHIVE_OK);
            QCOMPARE(
                archive_write_data(writer, file.second.constData(), size_t(file.second.size())),
                file.second.size());
            archive_entry_free(entry);
        }
        QCOMPARE(archive_write_close(writer), ARCHIVE_OK);
        archive_write_free(writer);
        archiveBytes.resize(qsizetype(written));
        const QJsonObject asset{
            {"name", name},
            {"state", "uploaded"},
            {"size", archiveBytes.size()},
            {"digest",
             "sha256:" +
                 QString::fromLatin1(
                     QCryptographicHash::hash(archiveBytes, QCryptographicHash::Sha256).toHex())},
            {"browser_download_url",
             "https://github.com/AfshinKI/openpaint/releases/download/v999.0.0/" + name}};
        Response metadata;
        metadata.body = QJsonDocument(QJsonObject{{"tag_name", "v999.0.0"},
                                                  {"draft", false},
                                                  {"prerelease", false},
                                                  {"assets", QJsonArray{asset}}})
                            .toJson();
        Response redirect;
        redirect.body.clear();
        redirect.status = 302;
        redirect.redirect = QUrl("https://release-assets.githubusercontent.com/generated-fixture");
        Response download;
        download.body = archiveBytes;
        download.headers = {{"Content-Length", QByteArray::number(archiveBytes.size())}};
        FakeNetwork network;
        qint64 now = 1700000000;
        UpdateService service(
            &network, directory.filePath("settings.ini"), [&] { return now; }, nullptr,
            directory.path());
        QVERIFY(service.installSupported());
        bool completionObserved = false;
        download.afterFinish = [&] {
            // finishDownload has submitted staging. Finish the worker without
            // delivering the queued QFutureWatcher notification on this thread.
            QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
            QVERIFY(!service.readyToLaunch());
            QVERIFY(service.busy());
            QVERIFY(service.downloading());
            const auto requests = network.requests.size();
            now += 86401;
            service.check();
            service.refresh();
            service.checkAutomatic();
            QVERIFY(!service.skipVersion());
            QCOMPARE(network.requests.size(), requests);
            completionObserved = true;
        };
        network.queued = {metadata, redirect, download};
        service.check();
        // The worker can stop before its queued finished callback publishes the
        // result. Wait for a terminal service state, not just an idle worker.
        QTRY_VERIFY(service.readyToLaunch() || service.canRetryInstall());
        QVERIFY2(service.readyToLaunch(), qPrintable(service.message()));
        QVERIFY(!service.busy());
        QVERIFY(!service.downloading());
        QVERIFY(completionObserved);
        QCOMPARE(network.requests.size(), 3);
        QVERIFY(QFile::exists(directory.filePath(".openpaint-updates/current")));
        QVERIFY(!service.skipVersion()); // Installed candidates cannot be represented as skipped.
        now += 61;
        network.next = metadata;
        service.check();
        QTRY_VERIFY(!service.busy());
        QVERIFY(service.readyToLaunch());
        QCOMPARE(network.requests.size(), 4); // Already-staged release is never downloaded twice.
    }
    void portableDownloadFailures_data() {
        QTest::addColumn<QString>("kind");
        for (const auto kind : {"truncated", "oversized", "checksum", "redirect",
                                "insecure-redirect", "tls", "cancel"})
            QTest::newRow(kind) << QString::fromLatin1(kind);
    }
    void portableDownloadFailures() {
#if !defined(Q_OS_LINUX) && !defined(Q_OS_WIN)
        QSKIP("Automatic installers currently target Linux portable and Windows packages.");
#endif
        ScopedUpdateTestOwner owner;
        QVERIFY(owner.valid());
        QFETCH(QString, kind);
        QTemporaryDir directory;
        QFile marker(directory.filePath("openpaint-portable.json"));
        QVERIFY(marker.open(QIODevice::WriteOnly));
#ifdef Q_OS_WIN
        marker.write(R"({"schema":1,"version":"3.0.0","architecture":"x64","platform":"windows"})");
#else
        marker.write(R"({"schema":1,"version":"3.0.0","architecture":"x86_64"})");
#endif
        marker.close();
        const QByteArray expected("a small synthetic download");
#ifdef Q_OS_WIN
        const QString name("OpenPaint-999.0.0-windows-x64-portable.zip");
#else
        const QString name("OpenPaint-999.0.0-linux-x86_64.tar.gz");
#endif
        const QJsonObject asset{
            {"name", name},
            {"state", "uploaded"},
            {"size", expected.size()},
            {"digest",
             "sha256:" +
                 QString::fromLatin1(
                     QCryptographicHash::hash(expected, QCryptographicHash::Sha256).toHex())},
            {"browser_download_url",
             "https://github.com/AfshinKI/openpaint/releases/download/v999.0.0/" + name}};
        Response metadata;
        metadata.body = QJsonDocument(QJsonObject{{"tag_name", "v999.0.0"},
                                                  {"draft", false},
                                                  {"prerelease", false},
                                                  {"assets", QJsonArray{asset}}})
                            .toJson();
        Response download;
        download.body = expected;
        if (kind == "truncated")
            download.body.chop(1);
        if (kind == "oversized")
            download.body.append('x');
        if (kind == "checksum")
            download.body[0] = 'b';
        if (kind == "redirect" || kind == "insecure-redirect") {
            download.status = 302;
            download.redirect = QUrl(kind == "redirect" ? "https://example.invalid/update"
                                                        : "http://github.com/update");
        }
        if (kind == "tls")
            download.error = QNetworkReply::SslHandshakeFailedError;
        if (kind == "cancel")
            download.finish = false;
        FakeNetwork network;
        network.queued = {metadata, download};
        qint64 now = 1700000000;
        UpdateService service(
            &network, directory.filePath("settings.ini"), [&] { return now; }, nullptr,
            directory.path());
        QVERIFY(service.installSupported());
        service.check();
        QTRY_COMPARE(network.requests.size(), 2);
        if (kind == "cancel") {
            QVERIFY(service.downloading());
            service.cancel();
        }
        QTRY_VERIFY(!service.busy());
        QVERIFY(!service.readyToLaunch());
        QVERIFY(service.canRetryInstall());
        QVERIFY(!QFile::exists(directory.filePath(".openpaint-updates/current")));
        now += 61;
        network.next = metadata;
        service.check();
        QTRY_VERIFY(!service.busy());
        QCOMPARE(network.requests.size(),
                 3); // No repeated automatic download of the failed version.
        QVERIFY(service.canRetryInstall());
    }
    void skipVersionPersistsAndNewerReleaseNotifies() {
        QTemporaryDir directory;
        const auto file = directory.filePath("settings.ini");
        FakeNetwork network;
        qint64 now = 1700000000;
        {
            UpdateService service(&network, file, [&] { return now; });
            QVERIFY(!service.skipVersion());
            service.check();
            QVERIFY(!service.skipVersion()); // A pending check cannot be skipped.
            QTRY_VERIFY(!service.busy());
            QVERIFY(service.available());
            QVERIFY(service.skipVersion());
            QVERIFY(service.skipped());
            QVERIFY(service.available()); // Manual download stays available.
            QCOMPARE(service.summary(), QString("This version is skipped"));
        }
        now += 61;
        UpdateService restarted(&network, file, [&] { return now; });
        QSignalSpy found(&restarted, &UpdateService::updateFound);
        QTRY_COMPARE_WITH_TIMEOUT(network.requests.size(), 2, 2500);
        QTRY_VERIFY(!restarted.busy());
        QVERIFY(restarted.skipped());
        QVERIFY(restarted.available());
        QCOMPARE(found.size(), 0);
        now += 61;
        restarted.refresh();
        QTRY_VERIFY(!restarted.busy());
        QVERIFY(restarted.skipped());
        QCOMPARE(found.size(), 0);
        now += 61;
        network.next.body = R"({"tag_name":"v999.0.1","draft":false,"prerelease":false})";
        restarted.check();
        QTRY_VERIFY(!restarted.busy());
        QVERIFY(!restarted.skipped());
        QCOMPARE(found.size(), 1);
        QCOMPARE(restarted.latestVersion(), QString("999.0.1"));
        QSettings settings(file, QSettings::IniFormat);
        QCOMPARE(settings.value("updates/skippedVersion").toString(), QString("999.0.0"));
    }
    void skipWriteFailureDoesNotHideRelease() {
        QTemporaryDir directory;
        const auto blocker = directory.filePath("not-a-directory");
        QFile file(blocker);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        FakeNetwork network;
        UpdateService service(&network, blocker + "/settings.ini", [] { return 1700000000; });
        service.check();
        QTRY_VERIFY(!service.busy());
        QVERIFY(service.available());
        QVERIFY(!service.skipVersion());
        QVERIFY(!service.skipped());
        QVERIFY(service.message().contains("Could not save"));
    }
    void versionComparison() {
        bool valid = false;
        QVERIFY(UpdateService::newerStable("v1.10.0", "1.9.0", &valid));
        QVERIFY(valid);
        QVERIFY(!UpdateService::newerStable("v1.9.0", "1.10.0", &valid));
        QVERIFY(valid);
        QVERIFY(!UpdateService::newerStable("v1.0.0", "1.0.0", &valid));
        QVERIFY(UpdateService::newerStable("v1.0.0", "1.0.0-dev.12", &valid));
        for (const auto& bad :
             {"v1.0.0-alpha.1", "v01.0.0", "v1.2", "v999999999999.0.0", "v1.0.0/other", "1.0.0"}) {
            QVERIFY(!UpdateService::newerStable(bad, "1.0.0", &valid));
            QVERIFY(!valid);
        }
    }
    void legacyPreferenceDoesNotDisableStartup() {
        QTemporaryDir directory;
        const auto file = directory.filePath("settings.ini");
        QSettings settings(file, QSettings::IniFormat);
        settings.setValue("updates/automatic", "invalid");
        settings.sync();
        FakeNetwork network;
        UpdateService service(&network, file, [] { return 1700000000; });
        QVERIFY(service.automatic());
        service.refresh();
        QCOMPARE(network.requests.size(), 1);
        service.refresh();
        QCOMPARE(network.requests.size(), 1);
        QTRY_VERIFY(!service.busy());
        const auto result = service.message();
        service.refresh();
        QCOMPARE(network.requests.size(), 1);
        QCOMPARE(service.message(), result);
    }
    void defaultStartupAndPersistentCooldown() {
        QTemporaryDir directory;
        FakeNetwork network;
        qint64 now = 1700000000;
        const auto file = directory.filePath("settings.ini");
        {
            UpdateService first(&network, file, [&] { return now; });
            QVERIFY(first.automatic());
            QVERIFY(network.requests.isEmpty()); // Constructor does not block startup.
            QTRY_COMPARE_WITH_TIMEOUT(network.requests.size(), 1, 2500);
            QTRY_VERIFY(!first.busy());
        }
        {
            UpdateService rapidRestart(&network, file, [&] { return now; });
            QTest::qWait(1700);
            QCOMPARE(network.requests.size(), 1); // Persisted cooldown.
        }
        now += 61;
        {
            UpdateService restarted(&network, file, [&] { return now; });
            QTRY_COMPARE_WITH_TIMEOUT(network.requests.size(), 2, 2500);
            QTRY_VERIFY(!restarted.busy()); // Startup need not wait a full day.
            restarted.setAutomatic(false);
        }
        now += 86400;
        UpdateService optedOut(&network, file, [&] { return now; });
        QVERIFY(optedOut.automatic());
        QTRY_COMPARE_WITH_TIMEOUT(network.requests.size(), 3, 2500);
    }
    void explicitCheckAndRequestPolicy() {
        QTemporaryDir directory;
        FakeNetwork network;
        qint64 now = 1700000000;
        UpdateService service(&network, directory.filePath("settings.ini"), [&] { return now; });
        QVERIFY(service.automatic());
        service.setAutomatic(false);
        service.checkAutomatic();
        QVERIFY(network.requests.isEmpty());
        QSignalSpy found(&service, &UpdateService::updateFound);
        service.check();
        QVERIFY(service.busy());
        QCOMPARE(service.summary(), QString("Checking for updates…"));
        service.check(); // Never queue a second request.
        QTRY_VERIFY(!service.busy());
        QCOMPARE(network.requests.size(), 1);
        QVERIFY(service.available());
        QCOMPARE(service.summary(), QString("An update is ready"));
        QCOMPARE(service.latestVersion(), "999.0.0");
        QCOMPARE(found.size(), 1);
        const auto request = network.requests.first();
        QCOMPARE(request.url(),
                 QUrl("https://api.github.com/repos/AfshinKI/openpaint/releases/latest"));
        QVERIFY(!request.hasRawHeader("Authorization"));
        QVERIFY(!request.hasRawHeader("Cookie"));
        QCOMPARE(request.rawHeader("User-Agent"), "OpenPaint-release-check");
        QCOMPARE(request.attribute(QNetworkRequest::RedirectPolicyAttribute).toInt(),
                 int(QNetworkRequest::ManualRedirectPolicy));
        service.check();
        QCOMPARE(network.requests.size(), 1);
        now += 60;
        service.check();
        QTRY_VERIFY(!service.busy());
        QCOMPARE(network.requests.size(), 2);
        QCOMPARE(found.size(), 1); // Same release does not repeatedly interrupt.
    }
    void verifiedCurrentThenOffline() {
        QTemporaryDir directory;
        FakeNetwork network;
        network.next.body = R"({"tag_name":"v0.0.0","draft":false,"prerelease":false})";
        qint64 now = 1700000000;
        UpdateService service(&network, directory.filePath("settings.ini"), [&] { return now; });
        QCOMPARE(service.summary(), QString("Waiting to check"));
        service.refresh();
        QTRY_VERIFY(!service.busy());
        QCOMPARE(service.summary(), QString("You’re up to date"));
        service.refresh();
        QCOMPARE(network.requests.size(), 1);
        now += 61;
        network.next.error = QNetworkReply::HostNotFoundError;
        service.refresh();
        QTRY_VERIFY(!service.busy());
        QCOMPARE(network.requests.size(), 2);
        QCOMPARE(service.summary(), QString("Couldn’t check for updates"));
    }
    void rejectedResponses_data() {
        QTest::addColumn<QByteArray>("body");
        QTest::addColumn<int>("status");
        QTest::addColumn<int>("error");
        QTest::newRow("malformed") << QByteArray("{") << 200 << 0;
        QTest::newRow("oversized") << QByteArray(256 * 1024 + 1, 'x') << 200 << 0;
        QTest::newRow("draft") << QByteArray(
                                      R"({"tag_name":"v999.0.0","draft":true,"prerelease":false})")
                               << 200 << 0;
        QTest::newRow("preview")
            << QByteArray(R"({"tag_name":"v999.0.0","draft":false,"prerelease":true})") << 200 << 0;
        QTest::newRow("missing-fields") << QByteArray(R"({"tag_name":"v999.0.0"})") << 200 << 0;
        QTest::newRow("wrong-type")
            << QByteArray(R"({"tag_name":"v999.0.0","draft":"false","prerelease":false})") << 200
            << 0;
        QTest::newRow("redirect") << QByteArray("{}") << 302 << 0;
        QTest::newRow("not-found") << QByteArray("{}") << 404 << 0;
        QTest::newRow("offline") << QByteArray() << 0 << int(QNetworkReply::HostNotFoundError);
        QTest::newRow("tls") << QByteArray() << 0 << int(QNetworkReply::SslHandshakeFailedError);
    }
    void rejectedResponses() {
        QFETCH(QByteArray, body);
        QFETCH(int, status);
        QFETCH(int, error);
        QTemporaryDir directory;
        FakeNetwork network;
        network.next = {body, status, QNetworkReply::NetworkError(error), {}, true};
        UpdateService service(&network, directory.filePath("settings.ini"),
                              [] { return 1700000000; });
        service.check();
        QTRY_VERIFY(!service.busy());
        QVERIFY(!service.available());
        QVERIFY(service.latestVersion().isEmpty());
        QVERIFY(!service.message().contains("No newer stable"));
        QCOMPARE(service.summary(), QString("Couldn’t check for updates"));
        QCOMPARE(network.requests.size(), 1);
    }
    void rateLimitAndPersistentDailySchedule() {
        QTemporaryDir directory;
        FakeNetwork network;
        network.next.status = 429;
        network.next.body = QByteArray(256 * 1024 + 1, 'x');
        network.next.headers = {{"Retry-After", "7200"}};
        qint64 now = 1700000000;
        const auto file = directory.filePath("settings.ini");
        {
            UpdateService service(&network, file, [&] { return now; });
            service.setAutomatic(true);
            QTRY_COMPARE(network.requests.size(), 1);
            QTRY_VERIFY(!service.busy());
            QVERIFY(service.message().contains("limited"));
        }
        UpdateService restarted(&network, file, [&] { return now; });
        QVERIFY(restarted.automatic());
        QTest::qWait(1700); // Startup must respect the persisted server backoff.
        QCOMPARE(network.requests.size(), 1);
        now += 3600;
        restarted.check();
        restarted.checkAutomatic();
        QCOMPARE(network.requests.size(), 1);
        now += 3600;
        restarted.checkAutomatic(); // Still less than a day since the attempt.
        QCOMPARE(network.requests.size(), 1);
        now += 86400;
        network.next = {};
        restarted.checkAutomatic();
        QTRY_VERIFY(!restarted.busy());
        QCOMPARE(network.requests.size(), 2);
        QVERIFY(restarted.available());
        restarted.setAutomatic(false);
        now += 86400;
        restarted.checkAutomatic();
        QCOMPARE(network.requests.size(), 2);
    }
    void cancellationAndTimeout() {
        QTemporaryDir directory;
        FakeNetwork network;
        network.next.finish = false;
        qint64 now = 1700000000;
        UpdateService service(&network, directory.filePath("settings.ini"), [&] { return now; });
        service.check();
        QVERIFY(service.busy());
        auto* cancelledReply = network.findChild<QNetworkReply*>();
        QVERIFY(cancelledReply);
        service.cancel();
        QVERIFY(QMetaObject::invokeMethod(cancelledReply, "finished"));
        QVERIFY(!service.busy());
        QVERIFY(!service.available());
        QVERIFY(service.message().contains("cancelled"));
        QCoreApplication::processEvents();
        QVERIFY(!service.available());
        now += 60;
        service.check();
        QVERIFY(service.busy());
        QTRY_VERIFY_WITH_TIMEOUT(!service.busy(), 17000);
        QVERIFY(service.message().contains("timed out"));
        QVERIFY(!service.available());
    }
};
QTEST_GUILESS_MAIN(UpdatesTest)
#include "tst_updates.moc"
