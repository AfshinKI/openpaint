// SPDX-License-Identifier: GPL-3.0-or-later
#include "Brush.h"
#include "document/Document.h"
#include <QLineF>
#include <algorithm>
#include <cmath>
namespace openpaint {
namespace {
QRgb brushPixel(QRgb base, QColor color, int coverage, int opacity) {
    const int alpha = qRound(coverage * color.alphaF() * opacity / 100.0);
    const int inverse = 255 - alpha;
    auto blend = [alpha, inverse](int foreground, int background) {
        return (foreground * alpha + background * inverse + 127) / 255;
    };
    return qRgba(blend(color.red(), qRed(base)), blend(color.green(), qGreen(base)),
                 blend(color.blue(), qBlue(base)), alpha + (qAlpha(base) * inverse + 127) / 255);
}
} // namespace
bool Brush::begin(QSize size, QPointF point, QColor color, qreal width, int style, int opacity,
                  const QRegion& selection, const BrushSettings& settings) {
    if (!std::isfinite(point.x()) || !std::isfinite(point.y()) || std::abs(point.x()) > 1000000 ||
        std::abs(point.y()) > 1000000 || !Document::validSize(size) || !color.isValid() ||
        style < 0 || style > 8 || opacity < 0 || opacity > 100 || !std::isfinite(width) ||
        width <= 0 || width > 128 || settings.hardness < 0 || settings.hardness > 100 ||
        settings.spacing < 1 || settings.spacing > 200 || settings.flow < 0 ||
        settings.flow > 100 || settings.stabilization < 0 || settings.stabilization > 100)
        return false;
    clear();
    canvasSize_ = size;
    tileColumns_ = (size.width() + tileSide - 1) / tileSide;
    try {
        coverage_.resize(tileColumns_ * ((size.height() + tileSide - 1) / tileSide));
    } catch (const std::bad_alloc&) {
        return false;
    }
    selection_ = selection;
    previous_ = inputPrevious_ = filtered_ = point;
    color_ = color;
    width_ = width;
    style_ = style;
    opacity_ = opacity;
    settings_ = settings;
    carry_ = 0;
    first_ = true;
    return true;
}
uchar* Brush::coverageRow(int x, int y) {
    auto& tile = coverage_[(y / tileSide) * tileColumns_ + x / tileSide];
    if (tile.isNull()) {
        tile = QImage(tileSide, tileSide, QImage::Format_Alpha8);
        if (tile.isNull()) {
            failed_ = true;
            return nullptr;
        }
        tile.fill(0);
    }
    return tile.scanLine(y % tileSide);
}
QRect Brush::dab(QImage& image, const QImage& original, QPointF point) {
    point = {std::round(point.x() * 1000000) / 1000000, std::round(point.y() * 1000000) / 1000000};
    const qreal radius = width_ / 2;
    const QRect bounds =
        QRectF(point.x() - radius - 1, point.y() - radius - 1, width_ + 2, width_ + 2)
            .toAlignedRect()
            .intersected(image.rect());
    for (int y = bounds.top(); y <= bounds.bottom(); ++y) {
        uchar* row = nullptr;
        auto* output = reinterpret_cast<QRgb*>(image.scanLine(y));
        const auto* base = reinterpret_cast<const QRgb*>(original.constScanLine(y));
        for (int x = bounds.left(); x <= bounds.right(); ++x) {
            if (!row || x % tileSide == 0) {
                row = coverageRow(x, y);
                if (!row)
                    return {};
            }
            auto& mask = row[x % tileSide];
            if (!selection_.isEmpty() && !selection_.contains(QPoint(x, y)))
                continue;
            const qreal dx = (x + 0.5 - point.x()) / radius, dy = (y + 0.5 - point.y()) / radius;
            qreal distance = std::hypot(dx, dy);
            const qreal along = (dx + dy) * 0.7071067811865476;
            const qreal across = (dx - dy) * 0.7071067811865476;
            if (style_ == 1 || style_ == 2)
                distance = std::hypot(along, across * (style_ == 1 ? 3 : 6));
            if (style_ == 6)
                distance = std::max(std::abs(dx), std::abs(dy));
            qreal strength = std::clamp((1 - distance) * radius + 0.5, 0.0, 1.0);
            if (settings_.hardness < 100) {
                const qreal hardness = settings_.hardness / 100.0;
                strength *= std::clamp((1 - distance) / (1 - hardness), 0.0, 1.0);
            }
            quint32 hash = quint32(x) * 374761393u + quint32(y) * 668265263u;
            hash = (hash ^ (hash >> 13)) * 1274126177u;
            const qreal grain = qreal((hash ^ (hash >> 16)) & 255) / 255;
            switch (style_) {
            case 3:
                strength *= std::max(0.0, 1 - distance * distance);
                break;
            case 4:
                strength *= 0.35 + 0.65 * (0.5 + 0.5 * std::sin(y * 2.3));
                break;
            case 5:
                strength *= grain > 0.25 ? 0.4 + grain * 0.6 : 0;
                break;
            case 7:
                strength *= std::max(0.0, 1 - distance) * (0.3 + grain * 0.7);
                break;
            case 8:
                strength *= 0.35 * std::max(0.0, 1 - distance * distance * distance);
                break;
            default:
                break;
            }
            // Full flow preserves historical max-coverage strokes; lower flow
            // accumulates repeated stamps, capped by the stroke opacity below.
            const int coverage =
                settings_.flow == 100
                    ? qRound(strength * 255)
                    : mask + qRound((255 - mask) * strength * settings_.flow / 100.0);
            if (coverage <= mask)
                continue;
            mask = uchar(coverage);
            output[x] = brushPixel(base[x], color_, coverage, opacity_);
        }
    }
    return bounds;
}
QRect Brush::sweepTip(QImage& image, const QImage& original, QPointF point) {
    const QPointF segment = point - previous_;
    // The tilted calligraphy ellipse becomes a circle in nib coordinates.
    const auto tipCoordinates = [this](QPointF delta) {
        if (style_ == 0)
            return delta;
        constexpr qreal diagonal = 0.7071067811865476;
        return QPointF((delta.x() + delta.y()) * diagonal,
                       (delta.x() - delta.y()) * diagonal * (style_ == 1 ? 3 : 6));
    };
    const auto tipSegment = tipCoordinates(segment);
    const qreal lengthSquared = QPointF::dotProduct(tipSegment, tipSegment);
    const qreal radius = width_ / 2, fringe = radius + 0.5;
    const auto bounds = QRectF(previous_, point)
                            .normalized()
                            .adjusted(-fringe, -fringe, fringe, fringe)
                            .toAlignedRect()
                            .intersected(image.rect());
    for (int y = bounds.top(); y <= bounds.bottom(); ++y) {
        // Restrict each row to the portion of the swept tip it intersects. A
        // long diagonal must not scan its entire bounding rectangle.
        qreal enter = 0, leave = 1;
        if (segment.y() != 0) {
            const qreal a = (y + 0.5 - fringe - previous_.y()) / segment.y();
            const qreal b = (y + 0.5 + fringe - previous_.y()) / segment.y();
            enter = std::clamp(std::min(a, b), 0.0, 1.0);
            leave = std::clamp(std::max(a, b), 0.0, 1.0);
        }
        const qreal a = previous_.x() + enter * segment.x();
        const qreal b = previous_.x() + leave * segment.x();
        const int first = std::max(bounds.left(), int(std::floor(std::min(a, b) - fringe)));
        const int last = std::min(bounds.right(), int(std::ceil(std::max(a, b) + fringe)));
        uchar* row = nullptr;
        auto* output = reinterpret_cast<QRgb*>(image.scanLine(y));
        const auto* base = reinterpret_cast<const QRgb*>(original.constScanLine(y));
        for (int x = first; x <= last; ++x) {
            if (!row || x % tileSide == 0) {
                row = coverageRow(x, y);
                if (!row)
                    return {};
            }
            auto& mask = row[x % tileSide];
            if (!selection_.isEmpty() && !selection_.contains(QPoint(x, y)))
                continue;
            const QPointF offset = tipCoordinates(QPointF(x + 0.5, y + 0.5) - previous_);
            const qreal t =
                lengthSquared == 0
                    ? 0
                    : std::clamp(QPointF::dotProduct(offset, tipSegment) / lengthSquared, 0.0, 1.0);
            const QPointF normal = offset - tipSegment * t;
            const qreal distance = std::hypot(normal.x(), normal.y());
            qreal strength = std::clamp(fringe - distance, 0.0, 1.0);
            if (settings_.hardness < 100)
                strength *= std::clamp(
                    (radius - distance) / (radius * (1 - settings_.hardness / 100.0)), 0.0, 1.0);
            const int coverage = qRound(strength * 255);
            if (coverage > mask) {
                mask = uchar(coverage);
                output[x] = brushPixel(base[x], color_, coverage, opacity_);
            }
        }
    }
    previous_ = point;
    return bounds;
}
QRect Brush::extend(QImage& image, const QImage& original, QPointF point) {
    if (coverage_.empty() || failed_ || image.size() != canvasSize_ ||
        original.size() != canvasSize_ || !std::isfinite(point.x()) || !std::isfinite(point.y()))
        return {};
    if (settings_.stabilization > 0) {
        // Distance-weighted smoothing keeps the response independent of event timing.
        // Keep the trailing endpoint on release; never add an unpreviewed snap stroke.
        const QPointF segment = point - inputPrevious_;
        const qreal distance = QLineF(inputPrevious_, point).length();
        if (distance > 1e-9) {
            const qreal trail = settings_.stabilization * 0.25;
            const qreal weight = -std::expm1(-distance / trail);
            // Integrate the linearly moving input exactly, so subdividing a
            // straight input segment does not alter the filtered endpoint.
            filtered_ = inputPrevious_ + segment * (1 - trail * weight / distance) +
                        (filtered_ - inputPrevious_) * (1 - weight);
        }
        inputPrevious_ = point;
        point = filtered_;
    }
    // At standard spacing, smooth tips cover the full path and both endpoints.
    // Deliberately spaced tips, textured styles and flow accumulation use stamps.
    if (style_ <= 2 && settings_.flow == 100 && settings_.spacing == BrushSettings{}.spacing)
        return sweepTip(image, original, point);
    QRect dirty;
    if (first_) {
        dirty = dab(image, original, previous_);
        first_ = false;
    }
    const QPointF delta = point - previous_;
    const qreal length = std::hypot(delta.x(), delta.y());
    const qreal spacing = std::max(0.5, width_ * settings_.spacing / 100.0);
    if (length > 0) {
        // Liang-Barsky clipping bounds stamp work even for a distant pointer.
        qreal enter = 0, leave = 1;
        const qreal margin = width_ / 2 + 1;
        auto clip = [&](qreal p, qreal q) {
            if (p == 0)
                return q >= 0;
            const qreal r = q / p;
            if (p < 0)
                enter = std::max(enter, r);
            else
                leave = std::min(leave, r);
            return enter <= leave;
        };
        if (clip(-delta.x(), previous_.x() + margin) &&
            clip(delta.x(), image.width() + margin - previous_.x()) &&
            clip(-delta.y(), previous_.y() + margin) &&
            clip(delta.y(), image.height() + margin - previous_.y())) {
            const qreal first = spacing - carry_;
            const auto start = std::max(0.0, std::ceil((enter * length - first) / spacing));
            for (qreal distance = first + start * spacing;
                 !failed_ && distance <= leave * length + 1e-8; distance += spacing)
                dirty = dirty.united(dab(image, original, previous_ + delta * (distance / length)));
        }
        carry_ = std::fmod(carry_ + length, spacing);
        // A stamp accepted at the segment endpoint must not be stamped again
        // after floating-point modulo leaves a remainder infinitesimally below
        // spacing. Max-coverage brushes hid this; flow accumulation exposes it.
        if (carry_ < 1e-8 || spacing - carry_ < 1e-8)
            carry_ = 0;
    }
    previous_ = point;
    return dirty;
}
QImage Brush::preview(int style, QColor color, QSize size, int width, int opacity,
                      const BrushSettings& settings) {
    if (size.isEmpty() || size.width() > 1024 || size.height() > 512)
        return {};
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    const QImage original = image;
    Brush brush;
    const qreal margin = std::min(width / 2.0 + 1, size.width() / 4.0);
    const qreal span = size.width() - 2 * margin;
    const qreal amplitude = size.height() * 0.18;
    auto path = [&](qreal t) {
        return QPointF(margin + span * t, size.height() * 0.5 + amplitude * std::sin(t * 6.28));
    };
    if (!brush.begin(image.size(), path(0), color, width, style, opacity, {}, settings))
        return image;
    for (int i = 0; i <= 48; ++i)
        brush.extend(image, original, path(i / 48.0));
    return image;
}
} // namespace openpaint
