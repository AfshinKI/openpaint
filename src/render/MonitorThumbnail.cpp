// SPDX-License-Identifier: GPL-3.0-or-later
#include "MonitorThumbnail.h"
#include <QPainter>
#include <QQmlProperty>

void MonitorThumbnail::setSource(QObject* source) {
    if (source_ == source)
        return;
    if (source_)
        disconnect(source_, nullptr, this, nullptr);
    source_ = source;
    if (source_)
        QQmlProperty(source_, "monitorPreviews").connectNotifySignal(this, SLOT(refresh()));
    refresh();
    emit sourceChanged();
}

void MonitorThumbnail::setMonitorIndex(int index) {
    if (monitorIndex_ == index)
        return;
    monitorIndex_ = index;
    refresh();
    emit monitorIndexChanged();
}

void MonitorThumbnail::refresh() {
    // Both the native controller and the XWayland picker expose bounded QImages. Read them
    // directly from the provider to keep their native type while crossing the QML boundary.
    const auto image =
        source_ ? source_->property("monitorPreviews").toList().value(monitorIndex_).value<QImage>()
                : QImage();
    if (image.cacheKey() == image_.cacheKey())
        return;
    image_ = image;
    update();
    emit readyChanged();
}

void MonitorThumbnail::paint(QPainter* painter) {
    if (!ready())
        return;
    const auto size = QSizeF(image_.size()).scaled(boundingRect().size(), Qt::KeepAspectRatio);
    QRectF frame(QPointF(), size);
    frame.moveCenter(boundingRect().center());
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawImage(frame, image_);
}
