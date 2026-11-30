// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform/PrintService.h"
#include <QApplication>
#include <QDialog>
#include <QFile>
#include <QPrinter>
#include <QPrinterInfo>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <atomic>
#include <chrono>
#include <cwchar>
#include <thread>
#include <windows.h>
#endif
class PrintTest : public QObject {
    Q_OBJECT
  private:
    void cancelDialog(bool preview) {
        Editor editor;
        editor.begin({10, 10}, false);
        editor.finish();
        QVERIFY(editor.dirty());
        const auto pixels = editor.displayImage();
        const auto url = editor.fileUrl();
        PrintService service;
        bool dismissed = false;
#ifdef Q_OS_WIN
        std::atomic_bool nativeDismissed = false;
        const DWORD uiThread = GetCurrentThreadId();
        // PrintDlgEx runs a native modal loop and ignores QDialog::reject().
        // Cancel only standard dialogs created by this test's own UI thread.
        std::jthread nativeCancel;
        if (!preview) {
            nativeCancel = std::jthread([uiThread, &nativeDismissed](std::stop_token stop) {
                while (!stop.stop_requested()) {
                    EnumThreadWindows(
                        uiThread,
                        [](HWND window, LPARAM context) -> BOOL {
                            wchar_t className[32]{};
                            GetClassNameW(window, className, 32);
                            if (IsWindowVisible(window) && std::wcscmp(className, L"#32770") == 0 &&
                                PostMessageW(window, WM_CLOSE, 0, 0))
                                reinterpret_cast<std::atomic_bool*>(context)->store(true);
                            return TRUE;
                        },
                        reinterpret_cast<LPARAM>(&nativeDismissed));
                    std::this_thread::sleep_for(std::chrono::milliseconds(25));
                }
            });
        } else
#endif
        {
            QTimer::singleShot(50, &service, [&dismissed] {
                for (auto* widget : QApplication::topLevelWidgets()) {
                    if (auto* dialog = qobject_cast<QDialog*>(widget);
                        dialog && dialog->isVisible()) {
                        dialog->reject();
                        dismissed = true;
                    }
                }
            });
        }
        service.printImage(&editor, preview);
#ifdef Q_OS_WIN
        nativeCancel.request_stop();
        if (nativeCancel.joinable())
            nativeCancel.join();
        dismissed = dismissed || nativeDismissed.load();
#endif
        QVERIFY(dismissed);
        QVERIFY(!service.active());
        QCOMPARE(editor.displayImage(), pixels);
        QCOMPARE(editor.fileUrl(), url);
        QVERIFY(editor.dirty());
    }
  private slots:
    void fitWithoutDistortion() {
        QCOMPARE(PrintService::fittedRect({400, 200}, {0, 0, 100, 100}), QRectF(0, 25, 100, 50));
        QCOMPARE(PrintService::fittedRect({200, 400}, {10, 20, 100, 100}), QRectF(35, 20, 50, 100));
        QVERIFY(PrintService::fittedRect({}, {0, 0, 100, 100}).isEmpty());
    }
    void cancelPrintPreservesDrawing() {
#ifdef Q_OS_WIN
        if (QPrinterInfo::availablePrinters().isEmpty())
            QSKIP("No Windows printer driver is installed; native PrintDlgEx cancellation requires "
                  "a printer.");
#endif
        cancelDialog(false);
    }
    void cancelPreviewPreservesDrawing() {
        cancelDialog(true);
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
