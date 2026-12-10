// SPDX-License-Identifier: GPL-3.0-or-later
#include "Fill.h"
#include "Opacity.h"
#include "document/Document.h"
#include <algorithm>
#include <cmath>
#include <vector>
namespace openpaint {
namespace {
// Recognize a coverage blend of the seed background and the replacement ink.
// Only a one-pixel fringe is painted: these pixels never expand the flood.
bool coverageBlend(QRgb pixel, QRgb background, QRgb ink) {
    const int p[] = {qRed(pixel), qGreen(pixel), qBlue(pixel), qAlpha(pixel)};
    const int b[] = {qRed(background), qGreen(background), qBlue(background), qAlpha(background)};
    const int f[] = {qRed(ink), qGreen(ink), qBlue(ink), qAlpha(ink)};
    int axis = 0;
    for (int i = 1; i < 4; ++i)
        if (std::abs(f[i] - b[i]) > std::abs(f[axis] - b[axis]))
            axis = i;
    const int delta = f[axis] - b[axis], step = p[axis] - b[axis];
    if (!delta || step * delta <= 0 || std::abs(step) >= std::abs(delta))
        return false;
    for (int i = 0; i < 4; ++i)
        if (std::abs((p[i] - b[i]) * delta - (f[i] - b[i]) * step) > std::abs(delta))
            return false;
    return true;
}
// Recover a local ink/background mixture without expanding the flood region.
// Raster pixels do not retain coverage metadata; only accept an edge whose RGBA
// values lie on the line between the seed background and a nearby stronger ink.
QRgb recolorEdge(const QImage& source, QPoint point, QRgb background, QRgb replacement) {
    const QRgb pixel = source.pixel(point);
    if (pixel == background || pixel == replacement)
        return pixel;
    if (coverageBlend(pixel, background, replacement))
        return replacement; // Retain same-color fringe cleanup.
    QRgb ink = pixel;
    int strongest = 0;
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            const QPoint neighbor = point + QPoint(dx, dy);
            if (!source.rect().contains(neighbor))
                continue;
            const QRgb candidate = source.pixel(neighbor);
            const int contrast = std::max({std::abs(qRed(candidate) - qRed(background)),
                                           std::abs(qGreen(candidate) - qGreen(background)),
                                           std::abs(qBlue(candidate) - qBlue(background)),
                                           std::abs(qAlpha(candidate) - qAlpha(background))});
            if (contrast > strongest && coverageBlend(pixel, background, candidate)) {
                ink = candidate;
                strongest = contrast;
            }
        }
    }
    if (!strongest)
        return pixel;
    const int p[] = {qRed(pixel), qGreen(pixel), qBlue(pixel), qAlpha(pixel)};
    const int b[] = {qRed(background), qGreen(background), qBlue(background), qAlpha(background)};
    const int f[] = {qRed(ink), qGreen(ink), qBlue(ink), qAlpha(ink)};
    const int r[] = {qRed(replacement), qGreen(replacement), qBlue(replacement),
                     qAlpha(replacement)};
    int axis = 0;
    for (int i = 1; i < 4; ++i)
        if (std::abs(f[i] - b[i]) > std::abs(f[axis] - b[axis]))
            axis = i;
    const double coverage = double(p[axis] - b[axis]) / (f[axis] - b[axis]);
    int result[4];
    for (int i = 0; i < 4; ++i)
        result[i] = std::clamp(qRound(f[i] * coverage + r[i] * (1 - coverage)), 0, 255);
    return qRgba(std::min(result[0], result[3]), std::min(result[1], result[3]),
                 std::min(result[2], result[3]), result[3]);
}
bool matches(QRgb pixel, QRgb target, int tolerance) {
    return pixel == target ||
           (tolerance && std::max({std::abs(qRed(pixel) - qRed(target)),
                                   std::abs(qGreen(pixel) - qGreen(target)),
                                   std::abs(qBlue(pixel) - qBlue(target)),
                                   std::abs(qAlpha(pixel) - qAlpha(target))}) <= tolerance);
}
} // namespace

ConnectedPixels connectedPixels(const QImage& source, QPoint seed, const QRegion& selection,
                                int tolerance, const std::atomic_bool* cancelled) {
    ConnectedPixels result;
    if (!source.rect().contains(seed) || (!selection.isEmpty() && !selection.contains(seed)))
        return result;
    const int width = source.width();
    const QRgb target = source.pixel(seed);
    result.width = width;
    result.mask.resize(width * source.height());
    // Mark horizontal spans as soon as they enter the frontier. Connected
    // areas require one bit per pixel, with no full-image queue reservation.
    struct Span {
        int left, right, y;
    };
    std::vector<Span> frontier;
    auto available = [&](int x, int y, const QRgb* row) {
        return !result.mask.testBit(y * width + x) && matches(row[x], target, tolerance) &&
               (selection.isEmpty() || selection.contains({x, y}));
    };
    auto addSpan = [&](int x, int y, const QRgb* row) {
        int left = x, right = x;
        while (left > 0 && available(left - 1, y, row))
            --left;
        while (right + 1 < width && available(right + 1, y, row))
            ++right;
        result.mask.fill(true, y * width + left, y * width + right + 1);
        result.bounds |= QRect(left, y, right - left + 1, 1);
        frontier.push_back({left, right, y});
        return right;
    };
    addSpan(seed.x(), seed.y(), reinterpret_cast<const QRgb*>(source.constScanLine(seed.y())));
    while (!frontier.empty()) {
        if (cancelled && cancelled->load())
            return {};
        const auto span = frontier.back();
        frontier.pop_back();
        for (const int y : {span.y - 1, span.y + 1}) {
            if (y < 0 || y >= source.height())
                continue;
            const auto* row = reinterpret_cast<const QRgb*>(source.constScanLine(y));
            for (int x = span.left; x <= span.right; ++x)
                if (available(x, y, row))
                    x = addSpan(x, y, row);
        }
    }
    return result;
}

FillResult prepareFillHistory(const QImage& source, FillResult result, qsizetype budget,
                              bool alphaLocked, const std::atomic_bool* cancelled) {
    // Small patches retain the fast, uncompressed rectangle history. Widely
    // separated matches and dense large fills prepare their reversible tiles
    // on the worker. The GUI only swaps the completed image and command.
    if (result.failed || result.rect.isEmpty() ||
        qint64(result.rect.width()) * result.rect.height() * 8 <
            std::min<qsizetype>(budget, 8 * 1024 * 1024))
        return result;
    try {
        if (alphaLocked)
            Document::preserveAlpha(result.image, source, result.rect);
        auto delta = std::make_shared<PixelDelta>();
        if (!Document::buildDelta(*delta, source, result.image, result.rect, budget, cancelled))
            return {{}, {}, true, {}, delta->bytes > budget};
        if (delta->tiles.empty())
            return {};
        result.delta = std::move(delta);
        return result;
    } catch (const std::bad_alloc&) {
        return {{}, {}, true};
    }
}

FillResult fillRegion(const QImage& source, QPoint seed, QColor color, int tolerance,
                      const std::shared_ptr<std::atomic_bool>& cancelled, const QRegion& selection,
                      bool smoothEdges, int opacity, bool allMatching) {
    if (!Document::validSize(source.size()) || !source.rect().contains(seed) ||
        source.format() != QImage::Format_ARGB32_Premultiplied || !color.isValid() ||
        tolerance < 0 || tolerance > 255 || opacity < 0 || opacity > 100 || !cancelled)
        return {{}, {}, true};
    if (opacity == 0 || cancelled->load() || (!selection.isEmpty() && !selection.contains(seed)))
        return {};
    try {
        const QRgb target = source.pixel(seed), replacement = qPremultiply(color.rgba());
        if (tolerance == 0 && target == replacement)
            return {};
        const auto region =
            allMatching ? ConnectedPixels{}
                        : connectedPixels(source, seed, selection, tolerance, cancelled.get());
        if (cancelled->load())
            return {};
        QRect bounds =
            selection.isEmpty() ? source.rect() : selection.boundingRect() & source.rect();
        if (!allMatching)
            bounds &= region.bounds.adjusted(-1, -1, 1, 1);
        QImage output = source.copy();
        if (output.isNull())
            return {{}, {}, true};
        // Keep three scanlines of match flags. Each pixel is compared once
        // even when antialiased edges need all eight neighboring flags.
        std::vector<uchar> previous(bounds.width() + 2), current(previous.size()),
            next(previous.size());
        auto readMatches = [&](int y, std::vector<uchar>& line) {
            if (y < bounds.top() || y > bounds.bottom()) {
                std::fill(line.begin(), line.end(), 0);
                return;
            }
            const auto* row = reinterpret_cast<const QRgb*>(source.constScanLine(y));
            for (int x = bounds.left(); x <= bounds.right(); ++x) {
                line[x - bounds.left() + 1] =
                    allMatching ? matches(row[x], target, tolerance) &&
                                      (selection.isEmpty() || selection.contains({x, y}))
                                : region.contains(x, y);
            }
        };
        readMatches(bounds.top(), current);
        QRect changed;
        for (int y = bounds.top(); y <= bounds.bottom(); ++y) {
            if (cancelled->load())
                return {};
            const auto* row = reinterpret_cast<const QRgb*>(source.constScanLine(y));
            readMatches(y + 1, next);
            auto* out = reinterpret_cast<QRgb*>(output.scanLine(y));
            int first = bounds.right() + 1, last = -1;
            for (int x = bounds.left(); x <= bounds.right(); ++x) {
                if (!selection.isEmpty() && !selection.contains({x, y}))
                    continue;
                QRgb pixel = row[x];
                const int i = x - bounds.left() + 1;
                if (current[i]) {
                    pixel = replacement;
                } else if (smoothEdges && pixel != replacement &&
                           (previous[i - 1] || previous[i] || previous[i + 1] || current[i - 1] ||
                            current[i + 1] || next[i - 1] || next[i] || next[i + 1])) {
                    pixel = recolorEdge(source, {x, y}, target, replacement);
                }
                if (opacity != 100 && pixel != row[x])
                    pixel = operationOpacity(row[x], pixel, opacity);
                if (pixel != row[x]) {
                    out[x] = pixel;
                    first = std::min(first, x);
                    last = x;
                }
            }
            previous.swap(current);
            current.swap(next);
            if (last >= first)
                changed |= QRect(first, y, last - first + 1, 1);
        }
        if (changed.isEmpty() || cancelled->load())
            return {};
        return {std::move(output), changed, false};
    } catch (const std::bad_alloc&) {
        return {{}, {}, true};
    }
}
} // namespace openpaint
