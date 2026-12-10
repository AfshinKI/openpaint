// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Editor.h"
#include <QBuffer>
#include <QGuiApplication>
#include <QScopeGuard>
#include <QWindow>
#include <QtTest>
#include <cstring>
#include <windows.h>

class NativeClipboardTest : public QObject {
    Q_OBJECT
  private slots:
    void pasteGeneratedSnip_data() {
        QTest::addColumn<bool>("dib");
        QTest::newRow("native-DIB") << true;
        QTest::newRow("registered-PNG") << false;
    }

    void pasteGeneratedSnip() {
        QFETCH(bool, dib);
        QCOMPARE(QGuiApplication::platformName(), QStringLiteral("windows"));
        QImage snip(9, 7, dib ? QImage::Format_RGB32 : QImage::Format_ARGB32);
        snip.fill(Qt::blue);
        snip.setPixelColor(8, 0, Qt::red);
        snip.setPixelColor(0, 6, QColor(0, 255, 0, dib ? 255 : 128));
        QByteArray encoded;
        QBuffer buffer(&encoded);
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(snip.save(&buffer, dib ? "BMP" : "PNG"));
        if (dib) {
            QVERIFY(encoded.startsWith("BM"));
            // CF_DIB starts at the bitmap information header, following the 14-byte file header.
            encoded.remove(0, 14);
        }
        const UINT format = dib ? CF_DIB : RegisterClipboardFormatW(L"PNG");
        QVERIFY(format != 0);
        QWindow owner;
        const auto hwnd = reinterpret_cast<HWND>(owner.winId());
        bool published = false;
        const auto clearFixture = qScopeGuard([&] {
            if (published && QTest::qWaitFor([&] { return OpenClipboard(hwnd) != FALSE; }, 2000)) {
                if (GetClipboardOwner() == hwnd)
                    EmptyClipboard();
                CloseClipboard();
            }
        });
        {
            QVERIFY(QTest::qWaitFor([&] { return OpenClipboard(hwnd) != FALSE; }, 2000));
            const auto close = qScopeGuard([] { CloseClipboard(); });
            SetLastError(ERROR_SUCCESS);
            const int existingFormats = CountClipboardFormats();
            QVERIFY(existingFormats > 0 || GetLastError() == ERROR_SUCCESS);
            if (existingFormats > 0)
                QSKIP(
                    "Run this test with an empty desktop clipboard to preserve existing contents.");
            QVERIFY(EmptyClipboard());
            HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size_t(encoded.size()));
            QVERIFY(memory);
            auto release = qScopeGuard([&] { GlobalFree(memory); });
            void* pixels = GlobalLock(memory);
            QVERIFY(pixels);
            std::memcpy(pixels, encoded.constData(), size_t(encoded.size()));
            GlobalUnlock(memory);
            QVERIFY(SetClipboardData(format, memory));
            published = true;
            release.dismiss(); // The OS owns the transferred buffer.
        }
        Editor editor;
        editor.pasteClipboard({20, 30}, true);
        QTRY_VERIFY(!editor.busy());
        QVERIFY2(editor.floatingActive(), qPrintable(editor.error()));
        QCOMPARE(editor.selectionRect(), QRect(20, 30, 9, 7));
        QCOMPARE(editor.image().pixelColor(28, 30), QColor(Qt::red));
        QCOMPARE(editor.image().pixelColor(20, 36), snip.pixelColor(0, 6));
        editor.commitPreview();
        editor.undo();
        QCOMPARE(editor.layers().size(), 1);
        QVERIFY(!editor.dirty());
    }
};
QTEST_MAIN(NativeClipboardTest)
#include "tst_nativeclipboard.moc"
