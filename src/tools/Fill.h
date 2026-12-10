// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "document/Document.h"
#include <QBitArray>
#include <QColor>
#include <QImage>
#include <QRect>
#include <QRegion>
#include <atomic>
#include <memory>
namespace openpaint {
struct ConnectedPixels {
    QRect bounds;
    QBitArray mask;
    int width = 0;
    bool contains(int x, int y) const {
        return bounds.contains(x, y) && mask.testBit(y * width + x);
    }
};
ConnectedPixels connectedPixels(const QImage& source, QPoint seed, const QRegion& selection,
                                int tolerance, const std::atomic_bool* cancelled);
struct FillResult {
    QImage image;
    QRect rect;
    bool failed = false;
    std::shared_ptr<PixelDelta> delta = {};
    bool historyExceeded = false;
};
FillResult prepareFillHistory(const QImage& source, FillResult result, qsizetype budget,
                              bool alphaLocked, const std::atomic_bool* cancelled);
FillResult fillRegion(const QImage& source, QPoint seed, QColor color, int tolerance,
                      const std::shared_ptr<std::atomic_bool>& cancelled,
                      const QRegion& selection = {}, bool smoothEdges = false, int opacity = 100,
                      bool allMatching = false);
} // namespace openpaint
