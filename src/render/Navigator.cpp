// SPDX-License-Identifier: GPL-3.0-or-later
#include "Navigator.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <algorithm>
Navigator::Navigator(QQuickItem* parent) : QQuickPaintedItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setActiveFocusOnTab(true);
}
void Navigator::setCanvas(CanvasItem* canvas) {
    if (canvas_ == canvas)
        return;
    if (canvas_)
        disconnect(canvas_, nullptr, this, nullptr);
    canvas_ = canvas;
    if (canvas_) {
        connect(canvas_, &CanvasItem::viewportChanged, this, [this] { update(); });
        connect(canvas_, &CanvasItem::editorChanged, this, &Navigator::observeEditor);
        connect(canvas_, &QObject::destroyed, this, [this] { observeEditor(); });
    }
    observeEditor();
    emit canvasChanged();
}
void Navigator::observeEditor() {
    if (observedEditor_)
        disconnect(observedEditor_, nullptr, this, nullptr);
    observedEditor_ = canvas_ ? canvas_->editor() : nullptr;
    if (observedEditor_) {
        connect(observedEditor_, &Editor::pixelsChanged, this, [this] { update(); });
        connect(observedEditor_, &Editor::changed, this, [this] { update(); });
        connect(observedEditor_, &QObject::destroyed, this, [this] { update(); });
    }
    update();
}
QRectF Navigator::imageRect() const {
    if (!canvas_ || !canvas_->editor())
        return {};
    auto size =
        QSizeF(canvas_->editor()->imageSize()).scaled(boundingRect().size(), Qt::KeepAspectRatio);
    return {(width() - size.width()) / 2, (height() - size.height()) / 2, size.width(),
            size.height()};
}
void Navigator::paint(QPainter* painter) {
    const auto box = imageRect();
    if (box.isEmpty())
        return;
    painter->fillRect(box, Qt::white);
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawImage(box, canvas_->editor()->displayImage());
    const qreal scale = box.width() / canvas_->editor()->imageSize().width();
    const QRectF viewport(canvas_->toDocument({0, 0}),
                          canvas_->toDocument({canvas_->width(), canvas_->height()}));
    QRectF visible(box.topLeft() + viewport.topLeft() * scale, viewport.size() * scale);
    visible = visible.intersected(box);
    if (visible.width() < 2 || visible.height() < 2)
        return;
    painter->setClipRect(box);
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(Qt::black, 3));
    painter->drawRect(visible.adjusted(1, 1, -1, -1));
    painter->setPen(QPen(Qt::white, 1));
    painter->drawRect(visible.adjusted(1, 1, -1, -1));
}
void Navigator::navigate(QPointF position) {
    const auto box = imageRect();
    if (box.isEmpty())
        return;
    position.setX(std::clamp(position.x(), box.left(), box.right()));
    position.setY(std::clamp(position.y(), box.top(), box.bottom()));
    canvas_->centerOn((position - box.topLeft()) *
                      (canvas_->editor()->imageSize().width() / box.width()));
}
void Navigator::mousePressEvent(QMouseEvent* event) {
    if (!imageRect().contains(event->position())) {
        event->ignore();
        return;
    }
    forceActiveFocus();
    navigate(event->position());
    event->accept();
}
void Navigator::mouseMoveEvent(QMouseEvent* event) {
    if (event->buttons() & Qt::LeftButton)
        navigate(event->position());
    event->accept();
}
void Navigator::keyPressEvent(QKeyEvent* event) {
    if (!canvas_)
        return;
    QPointF delta;
    const int step = event->modifiers() & Qt::ShiftModifier ? 100 : 10;
    switch (event->key()) {
    case Qt::Key_Left:
        delta.setX(-step);
        break;
    case Qt::Key_Right:
        delta.setX(step);
        break;
    case Qt::Key_Up:
        delta.setY(-step);
        break;
    case Qt::Key_Down:
        delta.setY(step);
        break;
    default:
        QQuickPaintedItem::keyPressEvent(event);
        return;
    }
    canvas_->centerOn(canvas_->toDocument({canvas_->width() / 2, canvas_->height() / 2}) + delta);
    event->accept();
}
