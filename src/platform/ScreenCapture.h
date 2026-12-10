// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include <QList>
#include <QRect>
#include <QString>

class QScreen;

namespace openpaint {
#ifdef Q_OS_LINUX
void configurePortableCaptureRuntime();
#endif

struct CaptureFrame {
    QString name;
    QRect geometry; // Monitor bounds in the capture backend's desktop layout coordinates.
    QImage pixels;  // Pixels mapped to those bounds, including the native display density.
};

// Enumerate monitor positions without requesting screen pixels or capture permission.
QList<CaptureFrame> desktopCaptureLayout();
// GUI thread only. Call after the user requests a capture and OpenPaint's windows are hidden.
QList<CaptureFrame> grabDesktopFrames(QString* error, QScreen* onlyScreen = nullptr);
QRect captureBounds(const QList<CaptureFrame>& frames);
QImage composeScreenCapture(const QList<CaptureFrame>& frames, QRect logicalArea,
                            QString* error = nullptr);
} // namespace openpaint
