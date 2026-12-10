// SPDX-License-Identifier: GPL-3.0-or-later
#include "Text.h"
#include <QPainter>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextOption>
#include <memory>
namespace openpaint {
ShapePatch renderText(const QImage& base, QRect rect, const QString& text, const TextStyle& style,
                      const QTextDocument* formatted) {
    if (base.isNull() || rect.isEmpty() || !base.rect().contains(rect) || text.size() > 10000 ||
        style.font.pixelSize() < 1 || style.font.pixelSize() > 512 || !style.foreground.isValid() ||
        !style.background.isValid() || style.alignment < 0 || style.alignment > 2 ||
        style.borderStyle < -1 || style.borderStyle > 4 || style.borderWidth < 1 ||
        style.borderWidth > 128 || !style.borderColor.isValid())
        return {};
    QImage image = base.copy(rect);
    if (image.isNull())
        return {};
    QPainter painter(&image);
    if (style.opaque && !text.isEmpty())
        painter.fillRect(image.rect(), style.background);
    int inset = 0;
    if (style.borderStyle >= 0 && !text.isEmpty()) {
        inset = std::min({style.borderWidth, image.width(), image.height()});
        const qreal half = inset / 2.0;
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(style.borderColor, inset, OutlineStyles[style.borderStyle],
                            Qt::RoundCap, Qt::RoundJoin));
        painter.drawRect(QRectF(image.rect()).adjusted(half, half, -half, -half));
    }
    std::unique_ptr<QTextDocument> owned(formatted ? formatted->clone() : new QTextDocument);
    auto& document = *owned;
    document.setDocumentMargin(0);
    if (!formatted) {
        document.setDefaultFont(style.font);
        document.setPlainText(text);
    }
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    option.setAlignment(style.alignment == 1   ? Qt::AlignHCenter
                        : style.alignment == 2 ? Qt::AlignRight
                                               : Qt::AlignLeft);
    document.setDefaultTextOption(option);
    const auto content = image.rect().adjusted(inset, inset, -inset, -inset);
    document.setTextWidth(qMax(1, content.width()));
    QTextCursor cursor(&document);
    cursor.select(QTextCursor::Document);
    QTextCharFormat format;
    format.setForeground(style.foreground);
    cursor.mergeCharFormat(format);
    if (!content.isEmpty()) {
        painter.translate(content.topLeft());
        const QRect clip(QPoint(0, 0), content.size());
        painter.setClipRect(clip);
        document.drawContents(&painter, clip);
    }
    painter.end();
    return {image, rect};
}
} // namespace openpaint
