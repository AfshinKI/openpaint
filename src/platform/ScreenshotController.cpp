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
#ifdef Q_OS_LINUX
bool needsPortal() {
    return waylandDesktop() || QFileInfo::exists(QStringLiteral("/.flatpak-info"));
}
#endif
using Frame = openpaint::CaptureFrame;
auto matchingFrame(const QList<Frame>& layout, QList<Frame>& frames, const Frame& expected) {
    auto match = std::ranges::find_if(frames, [&](const auto& frame) {
        return frame.name == expected.name && frame.geometry == expected.geometry;
    });
    if (match == frames.end() && !expected.name.isEmpty() &&
        std::ranges::count(layout, expected.name, &Frame::name) == 1 &&
        std::ranges::count(frames, expected.name, &Frame::name) == 1)
        match = std::ranges::find(frames, expected.name, &Frame::name);
    return match;
}
constexpr QSize previewSize(240, 160);
} // namespace

ScreenshotController::ScreenshotController(QObject* parent) : QObject(parent) {
    previewTimer_.setSingleShot(true);
    connect(&previewTimer_, &QTimer::timeout, this, &ScreenshotController::loadMonitorPreviews);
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
    clearMonitorPreviews();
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
void ScreenshotController::requestMonitorPreviews() {
    if (active_)
        return;
    clearMonitorPreviews();
    previewTimer_.start(200);
}
void ScreenshotController::clearMonitorPreviews() {
    previewTimer_.stop();
    previewSources_.clear();
#ifdef Q_OS_LINUX
    if (!active_)
        closePortal();
#endif
    if (!previews_.isEmpty()) {
        previews_.clear();
        emit monitorPreviewsChanged();
    }
}
void ScreenshotController::loadMonitorPreviews() {
#ifdef Q_OS_LINUX
    if (!grabber_ && needsPortal()) {
        openPortal();
        portal_->startMonitorPreviews();
        return;
    }
#endif
    QString error;
    if (grabber_) {
        publishPreviews(grabber_(&error));
        return;
    }
    const auto images = openpaint::grabDesktopThumbnails(previewSize, &error);
    auto frames = layout_;
    for (qsizetype i = 0; i < images.size() && i < frames.size(); ++i)
        frames[i].pixels = images[i];
    publishPreviews(std::move(frames));
}
void ScreenshotController::publishPreviews(QList<Frame> frames) {
    previews_.clear();
    previewSources_.clear();
    for (const auto& output : layout_) {
        auto match = matchingFrame(layout_, frames, output);
        if (match == frames.end() || match->pixels.isNull()) {
            previews_.append(QImage{});
            previewSources_.append(Frame{});
        } else {
            previews_.append(openpaint::screenThumbnail(match->pixels, previewSize));
            previewSources_.append({match->name, match->geometry, {}});
            frames.erase(match);
        }
    }
    emit monitorPreviewsChanged();
}
#ifdef Q_OS_LINUX
void ScreenshotController::closePortal() {
    if (auto* portal = std::exchange(portal_, nullptr)) {
        disconnect(portal, nullptr, this, nullptr);
        portal->cancel();
        portal->deleteLater();
    }
}
void ScreenshotController::openPortal() {
    closePortal();
    auto* portal = new openpaint::LinuxScreenCapture(this);
    portal_ = portal;
    connect(portal, &openpaint::LinuxScreenCapture::captured, this, &ScreenshotController::receive);
    connect(portal, &openpaint::LinuxScreenCapture::previewsReady, this,
            &ScreenshotController::publishPreviews);
    connect(portal, &openpaint::LinuxScreenCapture::failed, this, [this](const QString& message) {
        if (active_) {
            fail(message);
        } else {
            closePortal();
            publishPreviews({});
        }
    });
    connect(portal, &openpaint::LinuxScreenCapture::cancelled, this, [this] {
        if (active_) {
            cancel();
        } else {
            closePortal();
            publishPreviews({});
        }
    });
}
#endif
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
    previewTimer_.stop();
#ifdef Q_OS_LINUX
    approvedMonitor_ = mode == Monitor ? previewSources_.value(monitorIndex) : Frame{};
    if (approvedMonitor_.geometry.isEmpty())
        closePortal();
#endif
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
    if (!grabber_ && needsPortal()) {
        if (portal_ && requestedScreens_.size() == 1) {
            portal_->captureMonitor(approvedMonitor_);
        } else {
            openPortal();
            portal_->start(requestedScreens_.size() > 1);
        }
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
        auto match = matchingFrame(layout_, frames, expected);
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
    clearMonitorPreviews();
    editor_.clear();
    pendingClipboard_ = {};
    requestedScreens_.clear();
}
void ScreenshotController::fail(const QString& message) {
    reset();
    emit failed(message);
}
void ScreenshotController::cancel() {
    if (!active_) {
        clearMonitorPreviews();
        return;
    }
    reset();
    emit cancelled();
}
