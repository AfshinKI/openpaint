// SPDX-License-Identifier: GPL-3.0-or-later
#include "LiveOverlaySurface.h"
#include <QExposeEvent>
#include <QGuiApplication>
#include <QRegion>
#include <QTimer>

#ifdef Q_OS_LINUX
#include <QMouseEvent>
#include <QtGui/qguiapplication_platform.h>
#include <cstdlib>
#include <memory>
#include <xcb/xcb.h>

namespace {
template <typename T> auto reply(T* p) {
    return std::unique_ptr<T, decltype(&std::free)>(p, std::free);
}
bool compositorActive(xcb_connection_t* connection, xcb_window_t root) {
    auto screen = xcb_setup_roots_iterator(xcb_get_setup(connection));
    for (int i = 0; screen.rem; ++i, xcb_screen_next(&screen)) {
        if (screen.data->root != root)
            continue;
        const auto name = QByteArrayLiteral("_NET_WM_CM_S") + QByteArray::number(i);
        const auto atom = reply(xcb_intern_atom_reply(
            connection, xcb_intern_atom(connection, true, name.size(), name.constData()), nullptr));
        if (!atom || !atom->atom)
            return false;
        const auto owner = reply(xcb_get_selection_owner_reply(
            connection, xcb_get_selection_owner(connection, atom->atom), nullptr));
        return owner && owner->owner != XCB_NONE;
    }
    return true;
}
} // namespace
#endif

LiveOverlaySurface::~LiveOverlaySurface() {
#ifdef Q_OS_LINUX
    if (input_) {
        qGuiApp->removeNativeEventFilter(this);
        xcb_destroy_window(connection_, input_);
        xcb_flush(connection_);
    }
#endif
}
void LiveOverlaySurface::presentAfterToolbar(QQuickWindow* window, QQuickWindow* toolbar) {
    if (!window || !toolbar || QGuiApplication::platformName() != QStringLiteral("xcb"))
        return;
    // X11 maps the real input surface immediately. Defer the first expensive
    // Qt Quick swapchain on secondary displays until the controls are on screen.
    deferredWindow_ = window;
    window->installEventFilter(this);
    toolbarFrame_ = connect(toolbar, &QQuickWindow::frameSwapped, this,
                            &LiveOverlaySurface::resumePresentation, Qt::QueuedConnection);
    QTimer::singleShot(80, this, &LiveOverlaySurface::resumePresentation);
}
void LiveOverlaySurface::resumePresentation() {
    if (!deferredWindow_)
        return;
    auto* window = deferredWindow_.data();
    window->removeEventFilter(this);
    deferredWindow_ = nullptr;
    disconnect(toolbarFrame_);
    if (waitingForExpose_ && window->isExposed() && window->isVisible()) {
        QExposeEvent expose(QRegion(QRect(QPoint(), window->size())));
        QCoreApplication::sendEvent(window, &expose);
    }
    waitingForExpose_ = false;
}
bool LiveOverlaySurface::eventFilter(QObject* watched, QEvent* event) {
    if (watched != deferredWindow_ || !deferredWindow_)
        return false;
    if (event->type() == QEvent::Expose && deferredWindow_->isExposed()) {
        waitingForExpose_ = true;
        return true;
    }
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::TouchBegin ||
        event->type() == QEvent::Hide)
        resumePresentation();
    return false;
}
void LiveOverlaySurface::setStrokes(const QVariantList& strokes) {
    strokes_ = strokes;
    updateMask();
}
void LiveOverlaySurface::updateMask() {
#ifdef Q_OS_LINUX
    if (!input_ || !window_)
        return;
    QRegion visible;
    for (const auto& stroke : strokes_)
        visible |= stroke.toRectF().toAlignedRect();
    visible &= QRect(QPoint(), window_->size());
    // An empty QWindow mask means a completely unshaped window. Use a region
    // outside the window when this monitor has no visible selection border.
    window_->setMask(visible.isEmpty() ? QRegion(-2, -2, 1, 1) : visible);
#endif
}
void LiveOverlaySurface::attach(QWindow* window) {
#ifdef Q_OS_LINUX
    if (!window || input_ || QGuiApplication::platformName() != QStringLiteral("xcb"))
        return;
    auto* x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!x11)
        return;
    connection_ = x11->connection();
    const auto visual = xcb_window_t(window->winId());
    const auto geometry =
        reply(xcb_get_geometry_reply(connection_, xcb_get_geometry(connection_, visual), nullptr));
    if (!geometry || compositorActive(connection_, geometry->root))
        return;
    window_ = window;
    visual_ = visual;
    root_ = geometry->root;
    input_ = xcb_generate_id(connection_);
    const quint32 attrs[] = {1, XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE |
                                    XCB_EVENT_MASK_POINTER_MOTION};
    const auto cookie = xcb_create_window_checked(
        connection_, XCB_COPY_FROM_PARENT, input_, root_, 0, 0, geometry->width, geometry->height,
        0, XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT,
        XCB_CW_OVERRIDE_REDIRECT | XCB_CW_EVENT_MASK, attrs);
    if (const auto error = reply(xcb_request_check(connection_, cookie))) {
        input_ = 0;
        return;
    }
    qGuiApp->installNativeEventFilter(this);
    updateMask();
    placeInputWindow();
    xcb_map_window(connection_, input_);
    xcb_flush(connection_);
    connect(window, &QWindow::visibleChanged, this, [this](bool visible) {
        if (visible) {
            placeInputWindow();
            xcb_map_window(connection_, input_);
        } else {
            xcb_unmap_window(connection_, input_);
        }
        xcb_flush(connection_);
    });
#else
    Q_UNUSED(window)
#endif
}
#ifdef Q_OS_LINUX
void LiveOverlaySurface::placeInputWindow() {
    if (!window_)
        return;
    const auto visual = visual_;
    const auto pos = reply(xcb_translate_coordinates_reply(
        connection_, xcb_translate_coordinates(connection_, visual, root_, 0, 0), nullptr));
    const auto geometry =
        reply(xcb_get_geometry_reply(connection_, xcb_get_geometry(connection_, visual), nullptr));
    if (!pos || !geometry)
        return;
    // With a reparenting WM the visible overlay lives inside a root-level frame.
    // Stack just below that frame so the toolbar, menus and outline remain clickable.
    auto sibling = visual;
    for (;;) {
        const auto tree =
            reply(xcb_query_tree_reply(connection_, xcb_query_tree(connection_, sibling), nullptr));
        if (!tree || !tree->parent)
            return;
        if (tree->parent == root_)
            break;
        sibling = tree->parent;
    }
    const quint32 values[] = {quint32(qint32(pos->dst_x)),
                              quint32(qint32(pos->dst_y)),
                              geometry->width,
                              geometry->height,
                              sibling,
                              XCB_STACK_MODE_BELOW};
    xcb_configure_window(connection_, input_,
                         XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH |
                             XCB_CONFIG_WINDOW_HEIGHT | XCB_CONFIG_WINDOW_SIBLING |
                             XCB_CONFIG_WINDOW_STACK_MODE,
                         values);
    xcb_flush(connection_);
}
#endif
bool LiveOverlaySurface::nativeEventFilter(const QByteArray& type, void* message, qintptr*) {
#ifdef Q_OS_LINUX
    if (!window_ || type != QByteArrayLiteral("xcb_generic_event_t"))
        return false;
    const auto* generic = static_cast<xcb_generic_event_t*>(message);
    const int kind = generic->response_type & 0x7f;
    const auto visual = visual_;
    if (kind == XCB_CONFIGURE_NOTIFY &&
        reinterpret_cast<const xcb_configure_notify_event_t*>(generic)->window == visual) {
        placeInputWindow();
        return false;
    }
    if (kind == XCB_REPARENT_NOTIFY &&
        reinterpret_cast<const xcb_reparent_notify_event_t*>(generic)->window == visual) {
        placeInputWindow();
        return false;
    }
    if (kind != XCB_BUTTON_PRESS && kind != XCB_BUTTON_RELEASE && kind != XCB_MOTION_NOTIFY)
        return false;
    // These core pointer events share the position, state, time and event window layout.
    const auto* e = reinterpret_cast<const xcb_button_press_event_t*>(generic);
    if (e->event != input_ || !window_->isVisible())
        return false;
    if (kind != XCB_MOTION_NOTIFY && e->detail != 1)
        return true;
    const QPointF local = QPointF(e->event_x, e->event_y) / window_->devicePixelRatio();
    const auto button = kind == XCB_MOTION_NOTIFY ? Qt::NoButton : Qt::LeftButton;
    const bool held =
        kind == XCB_BUTTON_PRESS || (kind == XCB_MOTION_NOTIFY && (e->state & XCB_BUTTON_MASK_1));
    const auto eventType = kind == XCB_BUTTON_PRESS     ? QEvent::MouseButtonPress
                           : kind == XCB_BUTTON_RELEASE ? QEvent::MouseButtonRelease
                                                        : QEvent::MouseMove;
    QMouseEvent event(eventType, local, window_->mapToGlobal(local), button,
                      held ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
    event.setTimestamp(e->time);
    if (kind == XCB_BUTTON_PRESS)
        window_->requestActivate();
    QCoreApplication::sendEvent(window_, &event);
    return true;
#else
    Q_UNUSED(type)
    Q_UNUSED(message)
    return false;
#endif
}
