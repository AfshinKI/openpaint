// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "platform/ScreenCapture.h"
#include <QDBusUnixFileDescriptor>
#include <atomic>

struct spa_buffer;

namespace openpaint {
struct PortalMonitor {
    quint32 node;
    quint64 serial;
    CaptureFrame frame;
};
struct PortalFrameResult {
    QList<CaptureFrame> frames;
    QString error;
};
QImage copyPipeWireFrame(const spa_buffer& buffer, quint32 format, QSize size);
PortalFrameResult readPortalFrames(const QDBusUnixFileDescriptor& remote,
                                   QList<PortalMonitor> monitors, const std::atomic_bool& cancelled,
                                   QSize thumbnailSize = {});
} // namespace openpaint
