// SPDX-License-Identifier: GPL-3.0-or-later
#include "WaylandRegionChooser.h"
#include <QGuiApplication>
#include <QStandardPaths>
#include <cstring>
#include <limits>
#include <utility>
#ifdef OPENPAINT_WAYLAND_CLIENT
#include <wayland-client.h>
#endif

QRect WaylandRegionChooser::parseRegion(const QByteArray& output,
                                        const QList<openpaint::CaptureFrame>& layout) {
    const auto fields = output.trimmed().split(' ');
    if (fields.size() != 4)
        return {};
    int n[4];
    for (int i = 0; i < 4; ++i) {
        bool ok;
        n[i] = fields[i].toInt(&ok);
        if (!ok)
            return {};
    }
    const qint64 right = qint64(n[0]) + n[2] - 1;
    const qint64 bottom = qint64(n[1]) + n[3] - 1;
    if (n[2] <= 0 || n[3] <= 0 || right > std::numeric_limits<int>::max() ||
        bottom > std::numeric_limits<int>::max())
        return {};
    const QRect region(QPoint(n[0], n[1]), QPoint(int(right), int(bottom)));
    QRect desktop;
    bool touchesOutput = false;
    for (const auto& frame : layout) {
        desktop |= frame.geometry;
        touchesOutput |= frame.geometry.intersects(region);
    }
    return desktop.contains(region) && touchesOutput ? region : QRect{};
}

WaylandRegionChooser::WaylandRegionChooser(QObject* parent) : QObject(parent) {
#if defined(OPENPAINT_WAYLAND_CLIENT) && QT_CONFIG(wayland)
    if (!QGuiApplication::platformName().startsWith(QStringLiteral("wayland")))
        return;
    executable_ = QStandardPaths::findExecutable(QStringLiteral("slurp"));
    auto* native = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    // A manual Qt scale override can change its coordinate units independently of the compositor.
    if (!native || executable_.isEmpty() || !qEnvironmentVariableIsEmpty("QT_SCALE_FACTOR") ||
        !qEnvironmentVariableIsEmpty("QT_SCREEN_SCALE_FACTORS"))
        return;
    registry_ = wl_display_get_registry(native->display());
    if (!registry_)
        return;
    static const wl_registry_listener listener{
        [](void* data, wl_registry*, uint32_t name, const char* interface, uint32_t) {
            if (std::strcmp(interface, "zwlr_layer_shell_v1") == 0) {
                auto* self = static_cast<WaylandRegionChooser*>(data);
                self->layerShell_ = name;
                emit self->availableChanged();
            }
        },
        [](void* data, wl_registry*, uint32_t name) {
            auto* self = static_cast<WaylandRegionChooser*>(data);
            if (name == self->layerShell_) {
                self->layerShell_ = 0;
                self->cancel();
                emit self->availableChanged();
            }
        }};
    wl_registry_add_listener(registry_, &listener, this);
#endif
    process_.setStandardInputFile(QProcess::nullDevice());
    connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && std::exchange(pending_, false))
            emit failed();
    });
    connect(&process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (!std::exchange(pending_, false))
            return;
        const auto output = process_.readAllStandardOutput();
        const auto diagnostic = process_.readAllStandardError().trimmed();
        if (status == QProcess::NormalExit && code == 1 && diagnostic == "selection cancelled")
            return;
        const auto region = parseRegion(output, openpaint::desktopCaptureLayout());
        if (status == QProcess::NormalExit && code == 0 && !region.isEmpty())
            emit selected(region);
        else
            emit failed();
    });
}

WaylandRegionChooser::~WaylandRegionChooser() {
    cancel();
#ifdef OPENPAINT_WAYLAND_CLIENT
    if (registry_)
        wl_registry_destroy(registry_);
#endif
}

void WaylandRegionChooser::select() {
    if (!available() || process_.state() != QProcess::NotRunning)
        return;
    pending_ = true;
    process_.start(executable_, {"-b", "#00000000", "-s", "#00000000", "-c", "#4797FFFF", "-w", "2",
                                 "-f", "%x %y %w %h"});
}

void WaylandRegionChooser::cancel() {
    pending_ = false;
    if (process_.state() != QProcess::NotRunning)
        process_.kill();
}
