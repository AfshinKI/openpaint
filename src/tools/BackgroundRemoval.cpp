// SPDX-License-Identifier: GPL-3.0-or-later
#include "BackgroundRemoval.h"
#include "document/Document.h"
#include <QBitArray>
#include <algorithm>
#include <array>
#include <vector>
namespace openpaint {
FillResult removeBackground(const QImage& source, int tolerance,
                            const std::shared_ptr<std::atomic_bool>& cancelled,
                            const QRegion& selection) {
    if (!Document::validSize(source.size()) ||
        source.format() != QImage::Format_ARGB32_Premultiplied || tolerance < 0 ||
        tolerance > 255 || !cancelled)
        return {{}, {}, true};
    if (cancelled->load())
        return {};
    try {
        std::array<int, 4096> counts{};
        std::array<QRgb, 4096> colors{};
        auto count = [&](int x, int y) {
            const QRgb pixel = qUnpremultiply(source.pixel(x, y));
            if (!qAlpha(pixel))
                return;
            const int bin =
                ((qRed(pixel) >> 4) << 8) | ((qGreen(pixel) >> 4) << 4) | (qBlue(pixel) >> 4);
            ++counts[size_t(bin)];
            colors[size_t(bin)] = pixel;
        };
        for (int x = 0; x < source.width(); ++x) {
            count(x, 0);
            count(x, source.height() - 1);
        }
        for (int y = 1; y < source.height() - 1; ++y) {
            count(0, y);
            count(source.width() - 1, y);
        }
        const auto best = std::max_element(counts.begin(), counts.end());
        if (*best == 0)
            return {};
        const auto background = colors[size_t(best - counts.begin())];
        QImage output = source.copy();
        if (output.isNull())
            return {{}, {}, true};
        QBitArray seen(source.width() * source.height());
        std::vector<int> queue;
        QRect changed;
        const int width = source.width(), height = source.height();
        auto visit = [&](int x, int y) {
            const int index = y * width + x;
            if (seen.testBit(index))
                return;
            seen.setBit(index);
            if (!selection.isEmpty() && !selection.contains(QPoint(x, y)))
                return;
            const auto pixel = qUnpremultiply(source.pixel(x, y));
            if (qAlpha(pixel) && std::max({std::abs(qRed(pixel) - qRed(background)),
                                           std::abs(qGreen(pixel) - qGreen(background)),
                                           std::abs(qBlue(pixel) - qBlue(background))}) > tolerance)
                return;
            queue.push_back(index);
        };
        for (int x = 0; x < width; ++x) {
            visit(x, 0);
            visit(x, height - 1);
        }
        for (int y = 1; y < height - 1; ++y) {
            visit(0, y);
            visit(width - 1, y);
        }
        for (size_t i = 0; i < queue.size(); ++i) {
            if ((i & 4095) == 0 && cancelled->load())
                return {};
            const int x = queue[i] % width, y = queue[i] / width;
            if (source.pixel(x, y) != 0) {
                reinterpret_cast<QRgb*>(output.scanLine(y))[x] = 0;
                changed = changed.united(QRect(x, y, 1, 1));
            }
            if (x > 0)
                visit(x - 1, y);
            if (x + 1 < width)
                visit(x + 1, y);
            if (y > 0)
                visit(x, y - 1);
            if (y + 1 < height)
                visit(x, y + 1);
        }
        if (cancelled->load() || changed.isEmpty())
            return {};
        return {output, changed, false};
    } catch (const std::bad_alloc&) {
        return {{}, {}, true};
    }
}
} // namespace openpaint
