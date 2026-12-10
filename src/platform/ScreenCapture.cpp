// SPDX-License-Identifier: GPL-3.0-or-later
#include "ScreenCapture.h"
#include "document/Document.h"
#include "io/PngIo.h"
#include <QColorSpace>
#include <QGuiApplication>
#include <QPainter>
#include <QScreen>
#include <QSet>
#ifdef Q_OS_MACOS
#include <CoreGraphics/CoreGraphics.h>
#endif

namespace openpaint {
namespace {
void setError(QString* error, const char* message) {
    if (error)
        *error = QCoreApplication::translate("ScreenCapture", message);
}

// Round shared edges once, including a crop starting between physical pixels at fractional scale.
QRect mapPixels(QRect part, QRect logical, QSize pixels) {
    part.moveTopLeft(part.topLeft() - logical.topLeft());
    const auto pixelX = [&](int x) { return qRound(qreal(x) * pixels.width() / logical.width()); };
    const auto pixelY = [&](int y) {
        return qRound(qreal(y) * pixels.height() / logical.height());
    };
    const int x = pixelX(part.x()), y = pixelY(part.y());
    return {x, y, pixelX(part.x() + part.width()) - x, pixelY(part.y() + part.height()) - y};
}

QRect sourcePixels(QRect part, const CaptureFrame& frame) {
    auto rect = mapPixels(part, frame.geometry, frame.pixels.size());
    // Portal streams can be smaller than the logical display. Even a one-point crop
    // in such a stream should sample the closest available pixel.
    if (rect.width() == 0) {
        rect.setX(qMin(rect.x(), frame.pixels.width() - 1));
        rect.setWidth(1);
    }
    if (rect.height() == 0) {
        rect.setY(qMin(rect.y(), frame.pixels.height() - 1));
        rect.setHeight(1);
    }
    return rect;
}
} // namespace

QList<CaptureFrame> desktopCaptureLayout() {
    const auto platform = QGuiApplication::platformName();
    const auto screens = QGuiApplication::screens();
    QList<CaptureFrame> frames;
    for (auto* screen : screens) {
        auto geometry = screen->geometry();
        // X11 and Windows position monitors in physical pixels. Qt scales the size
        // of each screen to DIPs but leaves its native origin intact, creating
        // artificial desktop gaps if this geometry is used directly in a montage.
        if (platform == QStringLiteral("xcb") || platform == QStringLiteral("windows"))
            geometry.setSize(geometry.size() * screen->devicePixelRatio());
        frames.append({screen->name(), geometry, {}});
    }
    // Separate X11 roots have independent coordinate systems. Place each additional
    // desktop beside the first while keeping the monitor layout within each root.
    if (platform == QStringLiteral("xcb") && !screens.isEmpty() &&
        screens.first()->virtualSiblings().size() < screens.size()) {
        QSet<QScreen*> arranged;
        QRect occupied;
        for (auto* screen : screens) {
            if (arranged.contains(screen))
                continue;
            const auto siblings = screen->virtualSiblings();
            QRect desktop;
            for (qsizetype i = 0; i < screens.size(); ++i)
                if (siblings.contains(screens[i]))
                    desktop |= frames[i].geometry;
            const int offset =
                occupied.intersects(desktop) ? occupied.right() + 1 - desktop.x() : 0;
            for (qsizetype i = 0; i < screens.size(); ++i) {
                if (siblings.contains(screens[i])) {
                    frames[i].geometry.translate(offset, 0);
                    arranged.insert(screens[i]);
                }
            }
            occupied |= desktop.translated(offset, 0);
        }
    }
    return frames;
}

QImage screenThumbnail(const QImage& pixels, QSize maxSize) {
    if (pixels.isNull() || maxSize.isEmpty())
        return {};
    // Preserve native pixels on tiny outputs and keep even a very thin display visible.
    const auto size = pixels.size()
                          .scaled(maxSize.boundedTo(pixels.size()), Qt::KeepAspectRatio)
                          .expandedTo({1, 1});
    return cleanImage(pixels.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
}

namespace {
QList<CaptureFrame> grabFrames(QString* error, QScreen* onlyScreen, QSize thumbnailSize) {
    if (error)
        error->clear();
    const auto platform = QGuiApplication::platformName();
    if (platform != QStringLiteral("xcb") && platform != QStringLiteral("windows") &&
        platform != QStringLiteral("cocoa")) {
        setError(error, "This desktop requires the system screen capture service.");
        return {};
    }
#ifdef Q_OS_MACOS
    // Without consent Qt may return just our own windows and wallpaper.
    if (!CGPreflightScreenCaptureAccess() && !CGRequestScreenCaptureAccess()) {
        setError(error, "Allow OpenPaint to record the screen in System Settings > Privacy & "
                        "Security, then try the screenshot again.");
        return {};
    }
#endif
    const auto screens = QGuiApplication::screens();
    if (screens.isEmpty() || (onlyScreen && !screens.contains(onlyScreen))) {
        setError(error, "The selected monitor is no longer available.");
        return {};
    }
    auto frames = desktopCaptureLayout();
    for (qsizetype i = 0; i < screens.size(); ++i) {
        if (onlyScreen && onlyScreen != screens[i])
            continue;
        const auto pixels = screens[i]->grabWindow(0).toImage();
        frames[i].pixels =
            thumbnailSize.isEmpty() ? pixels : screenThumbnail(pixels, thumbnailSize);
        if (frames[i].pixels.isNull() && thumbnailSize.isEmpty()) {
            setError(error, "The desktop could not capture the selected monitor.");
            return {};
        }
        if (onlyScreen)
            return {frames.at(i)};
    }
    return frames;
}
} // namespace

QList<CaptureFrame> grabDesktopFrames(QString* error, QScreen* onlyScreen) {
    return grabFrames(error, onlyScreen, {});
}

QList<QImage> grabDesktopThumbnails(QSize maxSize, QString* error) {
    if (maxSize.isEmpty()) {
        setError(error, "The monitor thumbnail size is invalid.");
        return {};
    }
    QList<QImage> images;
    const auto frames = grabFrames(error, nullptr, maxSize);
    images.reserve(frames.size());
    for (const auto& frame : frames)
        images.append(frame.pixels);
    return images;
}

QRect captureBounds(const QList<CaptureFrame>& frames) {
    QRect bounds;
    for (const auto& frame : frames) {
        if (frame.geometry.isValid())
            bounds |= frame.geometry;
    }
    return bounds;
}

QImage composeScreenCapture(const QList<CaptureFrame>& frames, QRect logicalArea, QString* error) {
    if (error)
        error->clear();
    logicalArea &= captureBounds(frames);
    qreal scaleX = 0, scaleY = 0;
    int count = 0;
    const CaptureFrame* last = nullptr;
    for (const auto& frame : frames) {
        if (!frame.geometry.isValid() || !frame.geometry.intersects(logicalArea))
            continue;
        if (frame.pixels.isNull()) {
            setError(error, "The desktop returned an empty monitor image.");
            return {};
        }
        last = &frame;
        ++count;
        scaleX = qMax(scaleX, qreal(frame.pixels.width()) / frame.geometry.width());
        scaleY = qMax(scaleY, qreal(frame.pixels.height()) / frame.geometry.height());
    }
    if (!last) {
        setError(error, "The selected area does not overlap a monitor.");
        return {};
    }
    const bool single = count == 1 && last->geometry.contains(logicalArea);
    const QRect crop = single ? sourcePixels(logicalArea, *last) : QRect();
    const QSizeF extent = single
                              ? QSizeF(crop.size())
                              : QSizeF(logicalArea.width() * scaleX, logicalArea.height() * scaleY);
    if (extent.width() > Document::maxDimension || extent.height() > Document::maxDimension ||
        !Document::validSize(extent.toSize())) {
        setError(error, "The screenshot size is outside the supported image dimensions.");
        return {};
    }
    QImage result;
    if (single) {
        result = cleanImage(crop == last->pixels.rect() ? last->pixels : last->pixels.copy(crop));
    } else {
        result = QImage(extent.toSize(), QImage::Format_ARGB32_Premultiplied);
        if (!result.isNull()) {
            result.fill(Qt::transparent);
            result.setColorSpace(QColorSpace::SRgb);
            QPainter painter(&result);
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            for (const auto& frame : frames) {
                const QRect part = frame.geometry.intersected(logicalArea);
                if (part.isEmpty())
                    continue;
                const QRect source = sourcePixels(part, frame);
                const auto pixels = cleanImage(
                    source == frame.pixels.rect() ? frame.pixels : frame.pixels.copy(source));
                if (pixels.isNull()) {
                    setError(error, "There is not enough memory to prepare the screenshot.");
                    return {};
                }
                painter.drawImage(mapPixels(part, logicalArea, result.size()), pixels,
                                  pixels.rect());
            }
        }
    }
    if (result.isNull())
        setError(error, "There is not enough memory to prepare the screenshot.");
    return result;
}
} // namespace openpaint
