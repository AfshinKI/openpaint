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
    for (auto* screen : QGuiApplication::screens())
        watchScreen(screen);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](QScreen* screen) {
        watchScreen(screen);
        refreshScreens();
    });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &ScreenshotController::refreshScreens);
    refreshScreens();
}
void ScreenshotController::watchScreen(QScreen* screen) {
    connect(screen, &QScreen::geometryChanged, this, &ScreenshotController::refreshScreens);
    connect(screen, &QScreen::logicalDotsPerInchChanged, this,
            &ScreenshotController::refreshScreens);
}
void ScreenshotController::refreshScreens() {
    if (grabber_)
        return;
    const auto layout = openpaint::desktopCaptureLayout();
    if (std::ranges::equal(layout_, layout, [](const auto& a, const auto& b) {
            return a.name == b.name && a.geometry == b.geometry;
        }))
        return;
    layout_ = layout;
    if (active_)
        fail(tr("The monitor layout changed. Select the screenshot area again."));
    emit layoutChanged();
}
void ScreenshotController::setDesktopGrabber(DesktopGrabber grabber,
                                             QList<openpaint::CaptureFrame> layout) {
    grabber_ = std::move(grabber);
    layout_ = layout.isEmpty() ? openpaint::desktopCaptureLayout() : std::move(layout);
    emit layoutChanged();
}
QVariantList ScreenshotController::monitors() const {
    QVariantList list;
    for (const auto& frame : layout_)
        list.append(QVariantMap{{QStringLiteral("name"), frame.name},
                                {QStringLiteral("geometry"), frame.geometry}});
    return list;
}
void ScreenshotController::capture(Editor* editor, QPoint origin, int mode, int destination,
                                   bool copyToClipboard, QRect region, int monitorIndex) {
    if (active_)
        return;
    if (!editor || mode < Area || mode > All || destination < Canvas ||
        destination > ClipboardOnly ||
        (mode == Monitor && (monitorIndex < 0 || monitorIndex >= layout_.size()))) {
        emit failed(tr("The screenshot request is invalid."));
        return;
    }
    if (destination != ClipboardOnly && (editor->busy() || !editor->canSelect())) {
        emit failed(tr("Finish the current edit before pasting a screenshot."));
        return;
    }
    region_ = mode == Monitor ? layout_[monitorIndex].geometry
              : mode == All   ? desktopBounds()
                              : region.intersected(desktopBounds());
    requestedScreens_.clear();
    for (qsizetype i = 0; i < layout_.size(); ++i)
        if ((mode != Monitor || i == monitorIndex) && layout_[i].geometry.intersects(region_))
            requestedScreens_.append(int(i));
    if (requestedScreens_.isEmpty()) {
        emit failed(tr("Select an area on a connected monitor."));
        return;
    }
    editor_ = editor;
    origin_ = origin;
    revision_ = editor->documentRevision();
    layer_ = editor->activeLayer();
    destination_ = static_cast<Destination>(destination);
    copy_ = copyToClipboard || destination_ == ClipboardOnly;
    active_ = true;
    // Let the compositor unmap the selection outlines and toolbar before reading pixels.
    delay_.start(200);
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
        portal_->start(requestedScreens_.size() > 1);
        return;
    }
#endif
    QString error;
    auto* only = requestedScreens_.size() == 1
                     ? QGuiApplication::screens().value(requestedScreens_.first())
                     : nullptr;
    auto frames = grabber_ ? grabber_(&error) : openpaint::grabDesktopFrames(&error, only);
    if (frames.isEmpty()) {
        fail(error.isEmpty() ? tr("The desktop returned no screenshot.") : error);
        return;
    }
    receive(std::move(frames));
}
void ScreenshotController::receive(QList<openpaint::CaptureFrame> frames) {
    if (!active_)
        return;
    // Match the selected outputs before cropping. Portal consent may grant only a subset.
    QList<openpaint::CaptureFrame> selected;
    for (int index : requestedScreens_) {
        const auto& expected = layout_[index];
        auto match = std::ranges::find_if(frames, [&](const auto& frame) {
            return frame.name == expected.name && frame.geometry == expected.geometry;
        });
        if (match == frames.end() && !expected.name.isEmpty() &&
            std::ranges::count(layout_, expected.name, &openpaint::CaptureFrame::name) == 1 &&
            std::ranges::count(frames, expected.name, &openpaint::CaptureFrame::name) == 1)
            match = std::ranges::find(frames, expected.name, &openpaint::CaptureFrame::name);
        if (match == frames.end()) {
            fail(tr("The selected monitor was unavailable. Share the monitors inside the "
                    "screenshot outline."));
            return;
        }
        selected.append({expected.name, expected.geometry, match->pixels});
        frames.erase(match);
    }
    QString error;
    auto pixels = openpaint::composeScreenCapture(selected, region_, &error);
    if (pixels.isNull())
        fail(error);
    else
        deliver(pixels);
}
void ScreenshotController::deliver(const QImage& pixels) {
    if (copy_ && waylandDesktop()) {
        auto* focus = QGuiApplication::focusWindow();
        if (!focus || !focus->isVisible()) {
            // Wayland compositors can reject selection offers from an unfocused client.
            pendingClipboard_ = pixels;
            emit clipboardFocusNeeded();
            QTimer::singleShot(0, this, &ScreenshotController::resumeClipboard);
            return;
        }
    }
    if (copy_)
        QGuiApplication::clipboard()->setImage(pixels);
    const bool addLayer = destination_ == NewLayer;
    if (destination_ != ClipboardOnly) {
        if (!editor_ || editor_->busy() || !editor_->canSelect() ||
            editor_->documentRevision() != revision_ || editor_->activeLayer() != layer_) {
            fail(copy_ ? tr("Screenshot copied. The drawing changed before it could be pasted.")
                       : tr("The drawing changed before the screenshot could be pasted."));
            return;
        }
        if (!editor_->pasteScreenshot(pixels, origin_, addLayer)) {
            const QString error = editor_->error();
            QString detail = error.isEmpty()
                                 ? tr("The screenshot could not be pasted into this drawing.")
                                 : error;
            fail(copy_ ? tr("Screenshot copied. %1").arg(detail) : detail);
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
    requestedScreens_.clear();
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
