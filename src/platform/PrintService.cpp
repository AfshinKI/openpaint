// SPDX-License-Identifier: GPL-3.0-or-later
#include "PrintService.h"
#include <QApplication>
#include <QPainter>
#include <QPrintDialog>
#include <QPrintPreviewDialog>
#include <QPrinter>

QRectF PrintService::fittedRect(const QSize& imageSize, const QRectF& page) {
    if (imageSize.isEmpty() || page.isEmpty())
        return {};
    const auto fitted = QSizeF(imageSize).scaled(page.size(), Qt::KeepAspectRatio);
    return {page.center().x() - fitted.width() / 2, page.center().y() - fitted.height() / 2,
            fitted.width(), fitted.height()};
}
bool PrintService::paintSnapshot(QPrinter* printer, const QImage& snapshot) {
    if (!printer || snapshot.isNull())
        return false;
    QPainter painter;
    if (!painter.begin(printer))
        return false;
    const QRectF page = printer->pageRect(QPrinter::DevicePixel);
    // The origin of a non-full-page printer is the printable area's top left.
    const QRectF printable(QPointF(), page.size());
    painter.fillRect(printable, Qt::white);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    painter.drawImage(fittedRect(snapshot.size(), printable), snapshot);
    const bool finished = painter.end();
    return finished && printer->printerState() != QPrinter::Error &&
           printer->printerState() != QPrinter::Aborted;
}
void PrintService::printImage(Editor* editor, bool preview) {
    if (active_ || !editor || !editor->canEditLayers())
        return;
    if (!qobject_cast<QApplication*>(QCoreApplication::instance())) {
        emit error(tr("Printing requires the desktop application."));
        return;
    }
    const auto snapshot = editor->displayImage();
    if (snapshot.isNull()) {
        emit error(tr("There is not enough memory to prepare this image for printing."));
        return;
    }
    active_ = true;
    emit activeChanged();
    QPrinter printer(QPrinter::HighResolution);
    printer.setDocName(tr("OpenPaint drawing"));
    printer.setFullPage(false);
    bool failed = false;
    if (preview) {
        QPrintPreviewDialog dialog(&printer);
        dialog.setWindowTitle(tr("OpenPaint — Print preview"));
        dialog.setWindowModality(Qt::ApplicationModal);
        connect(&dialog, &QPrintPreviewDialog::paintRequested, &dialog,
                [&snapshot, &failed](QPrinter* target) {
                    failed = !paintSnapshot(target, snapshot) || failed;
                });
        dialog.exec();
    } else {
        QPrintDialog dialog(&printer);
        dialog.setWindowTitle(tr("Print OpenPaint drawing"));
        dialog.setWindowModality(Qt::ApplicationModal);
        dialog.setOption(QAbstractPrintDialog::PrintPageRange, false);
        dialog.setOption(QAbstractPrintDialog::PrintSelection, false);
        if (dialog.exec() == QDialog::Accepted)
            failed = !paintSnapshot(&printer, snapshot);
    }
    active_ = false;
    emit activeChanged();
    if (failed)
        emit error(
            tr("Printing failed. The drawing is unchanged; check the printer and try again."));
}
