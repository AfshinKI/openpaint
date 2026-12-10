// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QColor>
#include <QImage>
#include <QPointF>
#include <QRect>
#include <QRegion>
#include <atomic>
#include <memory>
namespace openpaint {
struct GradientPatch {
    QImage image;
    QRect rect;
    bool failed = false;
};
GradientPatch renderGradient(const QImage& base, QPointF start, QPointF end, QColor first,
                             QColor last, bool radial = false, int opacity = 100,
                             const QRegion& selection = {},
                             const std::shared_ptr<std::atomic_bool>& cancelled = {},
                             bool connectedOnly = true);
} // namespace openpaint
