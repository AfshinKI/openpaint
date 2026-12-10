// SPDX-License-Identifier: GPL-3.0-or-later
#include "ScreenshotController.h"
#include <QClipboard>
#include <QFileInfo>
#include <QGuiApplication>
#include <QScreen>
#include <QWindow>
#include <algorithm>
#include <utility>
#ifdef Q_OS_LINUX
#include "LinuxScreenCapture.h"
#endif

namespace {
bool waylandDesktop() {
#ifdef Q_OS_LINUX
    const auto platform = QGuiApplication::platformName();
    return platform.startsWith(QStringLiteral("wayland")) ||
           (platform == QStringLiteral("xcb") &&
            qgetenv("XDG_SESSION_TYPE").toLower() == "wayland");
#else
    return false;
#endif
}
} // namespace

ScreenshotController::ScreenshotController(QObject* parent) : QObject(parent) {
    delay_.setSingleShot(true);
    connect(&delay_, &QTimer::timeout, this, &ScreenshotController::grab);
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this,
            &ScreenshotController::resumeClipboard, Qt::QueuedConnection);
}
QVariantList ScreenshotController::monitors() const {
    QVariantList list;
    for (const auto& frame : frames_)
        list.append(QVariantMap{{QStringLiteral("name"), frame.name},
                                {QStringLiteral("geometry"), frame.geometry}});
    return list;
}
void ScreenshotController::capture(Editor* editor, QPoint origin, int mode, int destination,
                                   int delaySeconds) {
    if (active_)
        return;
    if (!editor || mode < Area || mode > All || destination < Canvas ||
        destination > ClipboardOnly || delaySeconds < 0 || delaySeconds > 60) {
        emit failed(tr("The screenshot request is invalid."));
        return;
    }
    if (destination != ClipboardOnly && (editor->busy() || !editor->canSelect())) {
        emit failed(tr("Finish the current edit before pasting a screenshot."));
        return;
    }
    editor_ = editor;
    origin_ = origin;
    revision_ = editor->documentRevision();
    layer_ = editor->activeLayer();
    mode_ = static_cast<Mode>(mode);
    destination_ = static_cast<Destination>(destination);
    active_ = true;
    // Let the window manager remove the toolbar from the desktop before reading a frame.
    delay_.start(delaySeconds * 1000 + 200);
}
void ScreenshotController::grab() {
#ifdef Q_OS_LINUX
    if (!grabber_ && (waylandDesktop() || QFileInfo::exists(QStringLiteral("/.flatpak-info")))) {
        portal_ = new openpaint::LinuxScreenCapture(this);
        connect(portal_, &openpaint::LinuxScreenCapture::captured, this,
                &ScreenshotController::receive);
        connect(portal_, &openpaint::LinuxScreenCapture::failed, this, &ScreenshotController::fail);
        connect(portal_, &openpaint::LinuxScreenCapture::cancelled, this,
                &ScreenshotController::cancel);
        portal_->start(mode_ != Monitor);
        return;
    }
#endif
    QString error;
    auto frames = grabber_ ? grabber_(&error) : openpaint::grabDesktopFrames(&error);
    if (frames.isEmpty()) {
        fail(error.isEmpty() ? tr("The desktop returned no screenshot.") : error);
        return;
    }
    receive(std::move(frames));
}
void ScreenshotController::receive(QList<openpaint::CaptureFrame> frames) {
    if (!active_)
        return;
    if (frames.isEmpty()) {
        fail(tr("The desktop returned no screenshot."));
        return;
    }
#ifdef Q_OS_LINUX
    if (portal_ && mode_ == All) {
        const auto screens = QGuiApplication::screens();
        // XWayland and the native portal can report different coordinate scales.
        // Each portal stream identifies a single monitor. Mirrors can share a rectangle.
        if (frames.size() < screens.size()) {
            for (const auto* screen : screens) {
                if (std::any_of(frames.cbegin(), frames.cend(), [screen](const auto& frame) {
                        return frame.geometry == screen->geometry();
                    }))
                    continue;
                fail(tr("To capture all monitors, select every monitor in the desktop sharing "
                        "dialog."));
                return;
            }
        }
    }
#endif
    frames_ = std::move(frames);
    emit framesChanged();
    if (mode_ == All || (mode_ == Monitor && frames_.size() == 1)) {
        acceptRegion(desktopBounds());
        return;
    }
    emit selectionReady();
}
void ScreenshotController::acceptMonitor(int index) {
    if (!active_ || mode_ != Monitor || index < 0 || index >= frames_.size())
        return;
    QString error;
    const auto& frame = frames_.at(index);
    auto pixels = openpaint::composeScreenCapture({frame}, frame.geometry, &error);
    if (pixels.isNull())
        fail(error);
    else
        deliver(pixels);
}
void ScreenshotController::acceptRegion(QRect region) {
    if (!active_ || frames_.isEmpty())
        return;
    QString error;
    auto pixels = openpaint::composeScreenCapture(frames_, region, &error);
    if (pixels.isNull())
        fail(error);
    else
        deliver(pixels);
}
void ScreenshotController::deliver(const QImage& pixels) {
    if (waylandDesktop()) {
        auto* focus = QGuiApplication::focusWindow();
        if (!focus || !focus->isVisible()) {
            // Wayland compositors can reject selection offers from an unfocused client.
            pendingClipboard_ = pixels;
            emit clipboardFocusNeeded();
            QTimer::singleShot(0, this, &ScreenshotController::resumeClipboard);
            return;
        }
    }
    QGuiApplication::clipboard()->setImage(pixels);
    const bool addLayer = destination_ == NewLayer;
    if (destination_ != ClipboardOnly) {
        if (!editor_ || editor_->busy() || !editor_->canSelect() ||
            editor_->documentRevision() != revision_ || editor_->activeLayer() != layer_) {
            fail(tr("Screenshot copied. The drawing changed before it could be pasted."));
            return;
        }
        if (!editor_->pasteScreenshot(pixels, origin_, addLayer)) {
            const QString error = editor_->error();
            fail(error.isEmpty()
                     ? tr("Screenshot copied. It could not be pasted into this drawing.")
                     : tr("Screenshot copied. %1").arg(error));
            return;
        }
    }
    reset();
    emit finished(addLayer);
}
void ScreenshotController::resumeClipboard() {
    auto* focus = QGuiApplication::focusWindow();
    if (active_ && !pendingClipboard_.isNull() && focus && focus->isVisible())
        deliver(std::exchange(pendingClipboard_, QImage()));
}
void ScreenshotController::reset() {
    active_ = false;
    delay_.stop();
#ifdef Q_OS_LINUX
    if (portal_) {
        disconnect(portal_, nullptr, this, nullptr);
        portal_->cancel();
        portal_->deleteLater();
        portal_ = nullptr;
    }
#endif
    editor_.clear();
    pendingClipboard_ = {};
    if (!frames_.isEmpty()) {
        frames_.clear();
        emit framesChanged();
    }
}
void ScreenshotController::fail(const QString& message) {
    reset();
    emit failed(message);
}
void ScreenshotController::cancel() {
    if (!active_)
        return;
    reset();
    emit cancelled();
}
