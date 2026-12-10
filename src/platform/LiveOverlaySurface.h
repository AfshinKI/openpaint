// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QAbstractNativeEventFilter>
#include <QObject>
#include <QPointer>
#include <QQuickWindow>
#include <QVariantList>
#include <QWindow>
#include <QtQml/qqmlregistration.h>

struct xcb_connection_t;

// A plain X11 server has no compositor to blend a transparent window. Shape the
// visible window to its strokes and receive pointer input on a pixel-free sibling.
class LiveOverlaySurface : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList strokes READ strokes WRITE setStrokes)
  public:
    using QObject::QObject;
    ~LiveOverlaySurface() override;
    const QVariantList& strokes() const {
        return strokes_;
    }
    void setStrokes(const QVariantList& strokes);
    Q_INVOKABLE void attach(QWindow* window);
    Q_INVOKABLE void presentAfterToolbar(QQuickWindow* window, QQuickWindow* toolbar);
    bool nativeEventFilter(const QByteArray& type, void* message, qintptr* result) override;

  private:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resumePresentation();
    QPointer<QQuickWindow> deferredWindow_;
    QMetaObject::Connection toolbarFrame_;
    bool waitingForExpose_ = false;
    void updateMask();
    QPointer<QWindow> window_;
    QVariantList strokes_;
#ifdef Q_OS_LINUX
    void placeInputWindow();
    xcb_connection_t* connection_ = nullptr;
    quint32 input_ = 0;
    quint32 visual_ = 0;
    quint32 root_ = 0;
#endif
};
