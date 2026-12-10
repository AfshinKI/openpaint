// SPDX-License-Identifier: GPL-3.0-or-later
#include "BrushPreview.h"
#include "tools/Brush.h"
#include <QPainter>
BrushPreview::BrushPreview(QQuickItem* parent) : QQuickPaintedItem(parent) {
    connect(this, &BrushPreview::changed, this, [this] { update(); });
}
void BrushPreview::paint(QPainter* painter) {
    const QSize size = boundingRect().size().toSize().boundedTo({1024, 512});
    painter->drawImage(boundingRect(),
                       openpaint::Brush::preview(style, color, size, tipSize, strokeOpacity,
                                                 {hardness, spacing, flow, stabilization}));
}
