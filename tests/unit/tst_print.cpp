// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform/PrintService.h"
#include <QApplication>
#include <QDialog>
#include <QFile>
#include <QPrinter>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
class PrintTest : public QObject {
    Q_OBJECT
  private slots:
    void fitWithoutDistortion() {
        QCOMPARE(PrintService::fittedRect({400, 200}, {0, 0, 100, 100}), QRectF(0, 25, 100, 50));
        QCOMPARE(PrintService::fittedRect({200, 400}, {10, 20, 100, 100}), QRectF(35, 20, 50, 100));
        QVERIFY(PrintService::fittedRect({}, {0, 0, 100, 100}).isEmpty());
    }
    void cancelDialogsPreservesDrawing() {
        Editor editor;
        editor.begin({10, 10}, false);
        editor.finish();
        QVERIFY(editor.dirty());
        const auto pixels = editor.displayImage();
        const auto url = editor.fileUrl();
        PrintService service;
        for (const bool preview : {false, true}) {
            bool dismissed = false;
            QTimer::singleShot(50, &service, [&dismissed] {
                for (auto* widget : QApplication::topLevelWidgets()) {
                    if (auto* dialog = qobject_cast<QDialog*>(widget);
                        dialog && dialog->isVisible()) {
                        dialog->reject();
                        dismissed = true;
                    }
                }
            });
            service.printImage(&editor, preview);
            QVERIFY(dismissed);
            QVERIFY(!service.active());
            QCOMPARE(editor.displayImage(), pixels);
            QCOMPARE(editor.fileUrl(), url);
            QVERIFY(editor.dirty());
        }
    }
    void snapshotPrintAndFailure() {
        QTemporaryDir dir;
        QPrinter printer(QPrinter::HighResolution);
        printer.setOutputFormat(QPrinter::PdfFormat);
        const auto path = dir.filePath("print.pdf");
        printer.setOutputFileName(path);
        QImage snapshot(48, 24, QImage::Format_ARGB32_Premultiplied);
        snapshot.fill(Qt::red);
        const auto original = snapshot;
        QVERIFY(PrintService::paintSnapshot(&printer, snapshot));
        QCOMPARE(snapshot, original);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(file.readAll().startsWith("%PDF-"));
        QVERIFY(!PrintService::paintSnapshot(nullptr, snapshot));
        QVERIFY(!PrintService::paintSnapshot(&printer, {}));
        printer.setOutputFileName(dir.filePath("missing/print.pdf"));
        QVERIFY(!PrintService::paintSnapshot(&printer, snapshot));
    }
};
QTEST_MAIN(PrintTest)
#include "tst_print.moc"
