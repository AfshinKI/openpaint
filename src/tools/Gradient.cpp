// SPDX-License-Identifier: GPL-3.0-or-later
#include "Gradient.h"
#include "Fill.h"
#include "document/Document.h"
#include <algorithm>
#include <cmath>
namespace openpaint {
GradientPatch renderGradient(const QImage& base, QPointF start, QPointF end, QColor first,
                             QColor last, bool radial, int opacity, const QRegion& selection,
                             const std::shared_ptr<std::atomic_bool>& cancelled,
                             bool connectedOnly) {
    const auto valid = [](QPointF point) {
        return std::isfinite(point.x()) && std::isfinite(point.y()) &&
               std::abs(point.x()) <= 1000000 && std::abs(point.y()) <= 1000000;
    };
    if (!Document::validSize(base.size()) || base.format() != QImage::Format_ARGB32_Premultiplied ||
        !valid(start) || !valid(end) || !first.isValid() || !last.isValid() || opacity < 0 ||
        opacity > 100)
        return {{}, {}, true};
    const QPointF delta = end - start;
    const qreal lengthSquared = delta.x() * delta.x() + delta.y() * delta.y();
    if (lengthSquared < 1e-12 || opacity == 0 || (cancelled && cancelled->load()))
        return {};
    ConnectedPixels region;
    if (connectedOnly) {
        try {
            region = connectedPixels(base, {int(std::floor(start.x())), int(std::floor(start.y()))},
                                     selection, 0, cancelled.get());
        } catch (const std::bad_alloc&) {
            return {{}, {}, true};
        }
    }
    const QRect rect = connectedOnly         ? region.bounds
                       : selection.isEmpty() ? base.rect()
                                             : selection.boundingRect().intersected(base.rect());
    if (rect.isEmpty())
        return {};
    QImage image = base.copy(rect);
    if (image.isNull())
        return {{}, {}, true};
    const QRgb a = qPremultiply(first.rgba()), b = qPremultiply(last.rgba());
    const qreal radius = std::sqrt(lengthSquared);
    for (int y = rect.top(); y <= rect.bottom(); ++y) {
        if (cancelled && cancelled->load())
            return {};
        auto* row = reinterpret_cast<QRgb*>(image.scanLine(y - rect.top()));
        for (int x = rect.left(); x <= rect.right(); ++x) {
            if (connectedOnly ? !region.contains(x, y)
                              : !selection.isEmpty() && !selection.contains(QPoint(x, y)))
                continue;
            const QPointF offset = QPointF(x + 0.5, y + 0.5) - start;
            const qreal t = std::clamp(radial ? std::hypot(offset.x(), offset.y()) / radius
                                              : (offset.x() * delta.x() + offset.y() * delta.y()) /
                                                    lengthSquared,
                                       0.0, 1.0);
            const auto mix = [t, opacity](int left, int right) {
                return qRound((left + (right - left) * t) * opacity / 100.0);
            };
            const int alpha = mix(qAlpha(a), qAlpha(b));
            QRgb& pixel = row[x - rect.left()];
            const auto over = [alpha](int source, int destination) {
                return source + (destination * (255 - alpha) + 127) / 255;
            };
            pixel = qRgba(over(mix(qRed(a), qRed(b)), qRed(pixel)),
                          over(mix(qGreen(a), qGreen(b)), qGreen(pixel)),
                          over(mix(qBlue(a), qBlue(b)), qBlue(pixel)), over(alpha, qAlpha(pixel)));
        }
    }
    if (cancelled && cancelled->load())
        return {};
    return {image, rect, false};
}
} // namespace openpaint
