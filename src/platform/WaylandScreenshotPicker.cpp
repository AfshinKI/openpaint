// SPDX-License-Identifier: GPL-3.0-or-later
#include "WaylandScreenshotPicker.h"
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSocketNotifier>
#include <QTimer>
#include <algorithm>
#include <array>
#include <cstdio>
#include <limits>
#ifdef Q_OS_LINUX
#include <cerrno>
#include <csignal>
#include <sys/prctl.h>
#include <unistd.h>
#endif

namespace {
using Frame = openpaint::CaptureFrame;
constexpr qsizetype maxMessage = 65536;
QJsonArray rectJson(QRect r) {
    return {r.x(), r.y(), r.width(), r.height()};
}
QRect readRect(const QJsonValue& v) {
    const auto a = v.toArray();
    if (a.size() != 4)
        return {};
    const int x = a[0].toInt(), y = a[1].toInt();
    const int w = a[2].toInt(), h = a[3].toInt();
    if (w <= 0 || h <= 0 || qint64(x) + w - 1 > std::numeric_limits<int>::max() ||
        qint64(y) + h - 1 > std::numeric_limits<int>::max())
        return {};
    return {x, y, w, h};
}
QJsonArray layoutJson(const QList<Frame>& layout) {
    QJsonArray a;
    for (const auto& output : layout)
        a.append(QJsonObject{{"name", output.name}, {"rect", rectJson(output.geometry)}});
    return a;
}
QList<Frame> readLayout(const QJsonValue& value) {
    QList<Frame> frames;
    for (const auto& data : value.toArray()) {
        const auto obj = data.toObject();
        auto r = readRect(obj.value("rect"));
        if (!r.isValid())
            return {};
        frames.append({obj.value("name").toString(), r, {}});
    }
    return frames;
}
// XWayland may rename outputs and report a different density. Relative placement distinguishes
// common rows, columns and grids without assuming equal pixel dimensions or enumeration order.
std::array<int, 4> neighbors(const QList<Frame>& layout, QRect r) {
    std::array<int, 4> counts{};
    for (const auto& frame : layout) {
        const auto n = frame.geometry;
        counts[0] += n.right() < r.left();
        counts[1] += n.left() > r.right();
        counts[2] += n.bottom() < r.top();
        counts[3] += n.top() > r.bottom();
    }
    return counts;
}
bool validSettings(const QJsonObject& o) {
    const auto valid = [&](const char* key, int max) {
        const int n = o.value(key).toInt(-1);
        return n >= 0 && n <= max;
    };
    return valid("mode", 2) && valid("destination", 2) && valid("delayIndex", 3) &&
           o.value("copy").isBool();
}
void writeToEditor(const QJsonObject& o) {
    QFile output;
    if (output.open(stdout, QIODevice::WriteOnly)) {
        output.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n');
        output.flush();
    }
}
void helperReply(const QJsonObject& o) {
    writeToEditor(o);
    QTimer::singleShot(0, qApp, &QCoreApplication::quit);
}
} // namespace

WaylandScreenshotPicker::WaylandScreenshotPicker(QObject* parent)
    : WaylandScreenshotPicker(
          QGuiApplication::platformName().startsWith(QStringLiteral("wayland")) &&
                  !qEnvironmentVariableIsEmpty("DISPLAY")
              ? QCoreApplication::applicationFilePath()
              : QString{},
          parent) {}
WaylandScreenshotPicker::WaylandScreenshotPicker(QString helperProgram, QObject* parent)
    : QObject(parent), helperProgram_(std::move(helperProgram)) {}
WaylandScreenshotPicker::~WaylandScreenshotPicker() {
    if (process_) {
        disconnect(process_, nullptr, this, nullptr);
        process_->kill();
        process_->waitForFinished(1000);
    }
}

bool WaylandScreenshotPicker::available() const {
    return !helperProgram_.isEmpty();
}
QList<int> WaylandScreenshotPicker::matchOutputs(const QList<Frame>& native,
                                                 const QList<Frame>& picker) {
    if (native.size() != picker.size() || native.isEmpty())
        return {};
    if (native.size() == 1)
        return {0};
    QList<int> indices;
    for (const auto& output : picker) {
        QList<int> matches;
        const auto direction = neighbors(picker, output.geometry);
        for (qsizetype i = 0; i < native.size(); ++i) {
            if (neighbors(native, native[i].geometry) == direction)
                matches.append(int(i));
        }
        if (matches.size() > 1 && !output.name.isEmpty())
            matches.removeIf([&](int i) { return native[i].name != output.name; });
        if (matches.size() != 1 || indices.contains(matches.first()))
            return {};
        indices.append(matches.first());
    }
    return indices;
}
QProcess* WaylandScreenshotPicker::launchHelper() {
    auto* child = new QProcess(this);
    process_ = child;
    finalReply_ = {};
    previewId_ = 0;
    connect(child, &QProcess::readyReadStandardOutput, this, [this, child] {
        if (child == process_)
            readPickerMessages(child);
    });
#ifdef Q_OS_LINUX
    const auto parentPid = getpid();
    child->setChildProcessModifier([parentPid] {
        if (prctl(PR_SET_PDEATHSIG, SIGTERM) != 0 || getppid() != parentPid)
            _exit(1);
    });
#endif
    connect(child, &QProcess::finished, this, [this, child](int code, QProcess::ExitStatus status) {
        processReply(child, code, status);
    });
    connect(child, &QProcess::errorOccurred, this, [this, child](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            child->deleteLater();
            if (child == process_) {
                process_ = nullptr;
                if (!std::exchange(preparing_, false))
                    emit unavailable();
            }
        }
    });
    child->start(helperProgram_, {QStringLiteral("--openpaint-screenshot-picker"),
                                  QStringLiteral("-platform"), QStringLiteral("xcb")});
    return child;
}
void WaylandScreenshotPicker::prepare() {
    if (!available() || process_)
        return;
    // The helper stays hidden waiting for the existing configuration line. Only a click
    // supplies the monitor layout and enables the picker.
    preparing_ = true;
    auto* child = launchHelper();
    QTimer::singleShot(2000, child, [this, child] {
        if (child == process_ && preparing_)
            cancel();
    });
}
bool WaylandScreenshotPicker::start(int activeMonitor, int mode, int destination, bool copy,
                                    int delayIndex, bool desktopBlurAvailable) {
    if (!available() || (process_ && !preparing_))
        return false;
    nativeLayout_ = openpaint::desktopCaptureLayout();
    if (activeMonitor < 0 || activeMonitor >= nativeLayout_.size())
        return false;
    preparing_ = false;
    auto* child = process_ ? process_ : launchHelper();
    const QJsonObject request{{"layout", layoutJson(nativeLayout_)},
                              {"activeMonitor", activeMonitor},
                              {"mode", mode},
                              {"destination", destination},
                              {"copy", copy},
                              {"delayIndex", delayIndex},
                              {"desktopBlurAvailable", desktopBlurAvailable}};
    child->write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    return true;
}
void WaylandScreenshotPicker::cancel() {
    if (!process_)
        return;
    auto* child = process_;
    process_ = nullptr;
    connect(child, &QProcess::finished, child, &QObject::deleteLater);
    child->kill();
    if (!std::exchange(preparing_, false))
        emit cancelled();
}
void WaylandScreenshotPicker::processReply(QProcess* child, int code, QProcess::ExitStatus status) {
    if (child != process_)
        return;
    if (std::exchange(preparing_, false)) {
        process_ = nullptr;
        child->deleteLater();
        return;
    }
    readPickerMessages(child);
    process_ = nullptr;
    child->deleteLater();
    const auto o = std::exchange(finalReply_, QJsonObject{});
    const auto state = o.value("status").toString();
    if (status != QProcess::NormalExit || code != 0 || state == QStringLiteral("unavailable")) {
        emit unavailable();
        return;
    }
    if (state == QStringLiteral("cancel")) {
        emit cancelled();
        return;
    }
    if (layoutJson(openpaint::desktopCaptureLayout()) != layoutJson(nativeLayout_)) {
        emit failed(tr("The monitor layout changed. Select the screenshot area again."));
        return;
    }
    const int i = o.value("monitorIndex").toInt(-1);
    const auto region = readRect(o.value("region"));
    if (state != QStringLiteral("selected") || !validSettings(o) || i < 0 ||
        i >= nativeLayout_.size() || !region.isValid() ||
        !openpaint::captureBounds(nativeLayout_).contains(region)) {
        emit failed(tr("The screenshot picker returned an invalid selection."));
        return;
    }
    emit selected(o.value("mode").toInt(), o.value("destination").toInt(), o.value("copy").toBool(),
                  region, i, o.value("delayIndex").toInt(), o.value("copyCanvasOverride").toBool());
}
QVariantMap WaylandScreenshotPicker::initializeHelper() {
    QByteArray line(maxMessage, '\0');
    if (!std::fgets(line.data(), int(line.size()), stdin)) {
        helperReply({{"status", "unavailable"}});
        return {};
    }
    line.truncate(qstrlen(line.constData()));
    const auto o = QJsonDocument::fromJson(line).object();
#ifdef Q_OS_LINUX
    auto* notifier = new QSocketNotifier(STDIN_FILENO, QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [this] { readPreviewMessage(); });
#endif
    nativeLayout_ = readLayout(o.value("layout"));
    childToNative_ = matchOutputs(nativeLayout_, openpaint::desktopCaptureLayout());
    const int current = childToNative_.indexOf(o.value("activeMonitor").toInt(-1));
    if (current < 0 || !validSettings(o)) {
        helperReply({{"status", "unavailable"}});
        return {};
    }
    QVariantList monitors;
    for (const int i : childToNative_)
        monitors.append(QVariantMap{{QStringLiteral("name"), nativeLayout_[i].name},
                                    {QStringLiteral("geometry"), nativeLayout_[i].geometry}});
    auto options = o.toVariantMap();
    options.insert(QStringLiteral("activeMonitor"), current);
    options.insert(QStringLiteral("monitors"), monitors);
    return options;
}
void WaylandScreenshotPicker::readPickerMessages(QProcess* child) {
    while (child->canReadLine()) {
        const auto o = QJsonDocument::fromJson(child->readLine(maxMessage)).object();
        const auto action = o.value("request").toString();
        if (action == QStringLiteral("previews")) {
            previewId_ = o.value("id").toInt();
            emit previewsRequested();
        } else if (action == QStringLiteral("clear")) {
            previewId_ = 0;
            emit previewsCleared();
        } else {
            finalReply_ = o;
        }
    }
}
void WaylandScreenshotPicker::requestMonitorPreviews() {
    ++previewId_;
    writeToEditor({{"request", "previews"}, {"id", previewId_}});
}
void WaylandScreenshotPicker::clearMonitorPreviews() {
    ++previewId_;
    writeToEditor({{"request", "clear"}});
    if (!previews_.isEmpty()) {
        previews_.clear();
        emit monitorPreviewsChanged();
    }
}
void WaylandScreenshotPicker::sendMonitorPreviews(ScreenshotController* controller) {
    if (!process_ || !previewId_ || !controller)
        return;
    const auto previews = controller->monitorPreviews();
    if (previews.isEmpty())
        return;
    QJsonArray images;
    for (const auto& value : previews) {
        const auto image = value.value<QImage>().convertToFormat(QImage::Format_RGB32);
        if (image.isNull() || image.width() > 240 || image.height() > 160) {
            images.append(QJsonValue::Null);
            continue;
        }
        // RGB32 rows have no alignment padding beyond their four-byte pixels. Copy the
        // bounded raster only, without profiles, file metadata or an image decoder.
        const auto bytes =
            QByteArrayView(reinterpret_cast<const char*>(image.constBits()), image.sizeInBytes());
        images.append(QJsonObject{{"w", image.width()},
                                  {"h", image.height()},
                                  {"pixels", QString::fromLatin1(bytes.toByteArray().toBase64())}});
    }
    const QJsonObject message{{"id", previewId_}, {"previews", images}};
    process_->write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
}
void WaylandScreenshotPicker::readPreviewMessage() {
#ifdef Q_OS_LINUX
    char chunk[32768];
    const auto count = ::read(STDIN_FILENO, chunk, sizeof(chunk));
    if (count <= 0) {
        if (count == 0 || errno != EINTR)
            QCoreApplication::quit();
        return;
    }
    previewInput_.append(chunk, count);
    const qsizetype maxPreviews = 4096 + childToNative_.size() * (240 * 160 * 6);
    for (auto end = previewInput_.indexOf('\n'); end >= 0; end = previewInput_.indexOf('\n')) {
        if (end > maxPreviews) {
            QCoreApplication::quit();
            return;
        }
        const auto msg = QJsonDocument::fromJson(previewInput_.first(end)).object();
        previewInput_.remove(0, end + 1);
        if (msg.value("id").toInt(-1) != previewId_)
            continue;
        const auto images = msg.value("previews").toArray();
        previews_.clear();
        for (int index : childToNative_) {
            QImage image;
            const auto data = images.at(index).toObject();
            const auto w = data.value("w").toInt(), h = data.value("h").toInt();
            if (w > 0 && w <= 240 && h > 0 && h <= 160) {
                const auto pixels =
                    QByteArray::fromBase64(data.value("pixels").toString().toLatin1());
                if (pixels.size() == w * h * 4)
                    image = QImage(reinterpret_cast<const uchar*>(pixels.constData()), w, h, w * 4,
                                   QImage::Format_RGB32)
                                .copy();
            }
            previews_.append(image);
        }
        emit monitorPreviewsChanged();
    }
    if (previewInput_.size() > maxPreviews)
        QCoreApplication::quit();
#endif
}
void WaylandScreenshotPicker::finishHelper(int mode, int destination, bool copy, QRect region,
                                           int monitorIndex, int delayIndex,
                                           bool copyCanvasOverride) {
    helperReply({{"status", "selected"},
                 {"mode", mode},
                 {"destination", destination},
                 {"copy", copy},
                 {"region", rectJson(region)},
                 {"monitorIndex", childToNative_.value(monitorIndex, -1)},
                 {"copyCanvasOverride", copyCanvasOverride},
                 {"delayIndex", delayIndex}});
}
void WaylandScreenshotPicker::cancelHelper() {
    helperReply({{"status", "cancel"}});
}
