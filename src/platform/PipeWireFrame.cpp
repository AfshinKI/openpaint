// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform/PipeWireFrame.h"
#include "document/Document.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QScopeGuard>
#include <QTransform>
#include <algorithm>
#include <array>
#include <fcntl.h>
#include <memory>
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <unistd.h>
#include <vector>

namespace openpaint {
namespace {
struct MonitorReader {
    MonitorReader(qint64& remaining, QSize bounds)
        : remainingPixels(remaining), thumbnailSize(bounds) {}
    qint64& remainingPixels;
    QSize thumbnailSize;
    pw_stream* stream = nullptr;
    spa_hook listener{};
    spa_video_info_raw format{};
    QImage image;
    bool failed = false;

    ~MonitorReader() {
        if (stream) {
            spa_hook_remove(&listener);
            pw_stream_destroy(stream);
        }
    }
    static void stateChanged(void* data, pw_stream_state, pw_stream_state state, const char*) {
        if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED)
            static_cast<MonitorReader*>(data)->failed = true;
    }
    static void formatChanged(void* data, uint32_t id, const spa_pod* param) {
        if (id != SPA_PARAM_Format || !param)
            return;
        auto& self = *static_cast<MonitorReader*>(data);
        if (spa_format_video_raw_parse(param, &self.format) < 0) {
            self.failed = true;
            return;
        }
        alignas(8) std::array<char, 512> storage{};
        spa_pod_builder builder = SPA_POD_BUILDER_INIT(storage.data(), storage.size());
        const spa_pod* buffers = static_cast<const spa_pod*>(spa_pod_builder_add_object(
            &builder, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers, SPA_PARAM_BUFFERS_dataType,
            SPA_POD_CHOICE_FLAGS_Int((1 << SPA_DATA_MemPtr) | (1 << SPA_DATA_MemFd))));
        self.failed = pw_stream_update_params(self.stream, &buffers, 1) < 0;
    }
    static void process(void* data) {
        auto& self = *static_cast<MonitorReader*>(data);
        if (auto* buffer = pw_stream_dequeue_buffer(self.stream)) {
            if (self.image.isNull() && buffer->buffer && !self.failed) {
                const QSize size(self.format.size.width, self.format.size.height);
                if (!Document::validSize(size) ||
                    qint64(size.width()) * size.height() > self.remainingPixels)
                    self.failed = true;
                else {
                    self.image = copyPipeWireFrame(*buffer->buffer, self.format.format, size);
                    if (self.thumbnailSize.isValid() && !self.image.isNull())
                        self.image = screenThumbnail(self.image, self.thumbnailSize);
                    self.remainingPixels -= qint64(self.image.width()) * self.image.height();
                }
            }
            pw_stream_queue_buffer(self.stream, buffer);
        }
    }
    bool connect(pw_core* core, const PortalMonitor& monitor) {
        auto* props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY,
                                        "Capture", PW_KEY_MEDIA_ROLE, "Screen", nullptr);
        if (!props)
            return false;
        if (monitor.serial)
            pw_properties_set(props, PW_KEY_TARGET_OBJECT,
                              QByteArray::number(monitor.serial).constData());
        stream = pw_stream_new(core, "OpenPaint Screenshot", props);
        if (!stream)
            return false;
        static const pw_stream_events events = [] {
            pw_stream_events callbacks{};
            callbacks.version = PW_VERSION_STREAM_EVENTS;
            callbacks.state_changed = stateChanged;
            callbacks.param_changed = formatChanged;
            callbacks.process = process;
            return callbacks;
        }();
        pw_stream_add_listener(stream, &listener, &events, this);
        alignas(8) std::array<char, 512> storage{};
        spa_pod_builder builder = SPA_POD_BUILDER_INIT(storage.data(), storage.size());
        const spa_pod* formats = static_cast<const spa_pod*>(spa_pod_builder_add_object(
            &builder, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat, SPA_FORMAT_mediaType,
            SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype,
            SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), SPA_FORMAT_VIDEO_format,
            SPA_POD_CHOICE_ENUM_Id(7, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx,
                                   SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_RGBx,
                                   SPA_VIDEO_FORMAT_RGBA, SPA_VIDEO_FORMAT_RGB,
                                   SPA_VIDEO_FORMAT_BGR)));
        const auto flags =
            static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS);
        return pw_stream_connect(stream, PW_DIRECTION_INPUT,
                                 monitor.serial ? PW_ID_ANY : monitor.node, flags, &formats,
                                 1) >= 0;
    }
};
} // namespace

QImage copyPipeWireFrame(const spa_buffer& buffer, quint32 format, QSize size) {
    if (!Document::validSize(size) || buffer.n_datas != 1 || !buffer.datas)
        return {};
    const auto& plane = buffer.datas[0];
    if (!plane.data || !plane.chunk || !plane.maxsize || !plane.chunk->size ||
        (plane.chunk->flags & (SPA_CHUNK_FLAG_CORRUPTED | SPA_CHUNK_FLAG_EMPTY)))
        return {};
    const bool bgr = format == SPA_VIDEO_FORMAT_BGRx || format == SPA_VIDEO_FORMAT_BGRA ||
                     format == SPA_VIDEO_FORMAT_BGR;
    if (!bgr && format != SPA_VIDEO_FORMAT_RGBx && format != SPA_VIDEO_FORMAT_RGBA &&
        format != SPA_VIDEO_FORMAT_RGB)
        return {};
    const int channels = (format == SPA_VIDEO_FORMAT_RGB || format == SPA_VIDEO_FORMAT_BGR) ? 3 : 4;
    const qint64 row = qint64(size.width()) * channels;
    const qint64 stride = plane.chunk->stride;
    const qint64 offset = plane.chunk->offset % plane.maxsize;
    const qint64 required = (size.height() - 1) * qAbs(stride) + row;
    if (qAbs(stride) < row || required > plane.chunk->size || required > plane.maxsize - offset)
        return {};
    QImage image(size, QImage::Format_RGB32);
    if (image.isNull())
        return {};
    const auto* base = static_cast<const uchar*>(plane.data) + offset;
    for (int y = 0; y < size.height(); ++y) {
        const auto* pixel = base + (stride < 0 ? (size.height() - y - 1) * -stride : y * stride);
        auto* output = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < size.width(); ++x, pixel += channels)
            output[x] = qRgb(pixel[bgr ? 2 : 0], pixel[1], pixel[bgr ? 0 : 2]);
    }
    if (auto* orientation = static_cast<const spa_meta_videotransform*>(spa_buffer_find_meta_data(
            &buffer, SPA_META_VideoTransform, sizeof(spa_meta_videotransform)))) {
        const auto transform = orientation->transform;
        if (transform > SPA_META_TRANSFORMATION_Flipped270)
            return {};
        QTransform matrix;
        matrix.rotate(-90 * int(transform % 4));
        if (transform >= SPA_META_TRANSFORMATION_Flipped)
            matrix.scale(-1, 1);
        image = image.transformed(matrix);
    }
    return image;
}

PortalFrameResult readPortalFrames(const QDBusUnixFileDescriptor& remote,
                                   QList<PortalMonitor> monitors, const std::atomic_bool& cancelled,
                                   QSize thumbnailSize) {
    PortalFrameResult result;
    result.error = QCoreApplication::translate(
        "LinuxScreenCapture", "The desktop could not supply a readable screenshot.");
    pw_init(nullptr, nullptr);
    auto releaseLibrary = qScopeGuard([] { pw_deinit(); });
    auto* loop = pw_loop_new(nullptr);
    if (!loop)
        return result;
    auto destroyLoop = qScopeGuard([&] { pw_loop_destroy(loop); });
    pw_loop_enter(loop);
    auto leave = qScopeGuard([&] { pw_loop_leave(loop); });
    auto* context = pw_context_new(loop, nullptr, 0);
    if (!context)
        return result;
    auto destroyContext = qScopeGuard([&] { pw_context_destroy(context); });
    const int fd = fcntl(remote.fileDescriptor(), F_DUPFD_CLOEXEC, 3);
    if (fd < 0)
        return result;
    auto* core = pw_context_connect_fd(context, fd, nullptr, 0);
    if (!core)
        return result;
    auto disconnect = qScopeGuard([&] { pw_core_disconnect(core); });
    // Connect all monitors before polling so adjacent monitors sample the same capture gesture.
    qint64 remainingPixels = 100'000'000;
    std::vector<std::unique_ptr<MonitorReader>> readers;
    for (const auto& monitor : monitors) {
        readers.push_back(std::make_unique<MonitorReader>(remainingPixels, thumbnailSize));
        if (cancelled || !readers.back()->connect(core, monitor))
            return result;
    }
    QElapsedTimer timeout;
    timeout.start();
    while (std::ranges::any_of(readers, [](const auto& r) { return r->image.isNull(); })) {
        if (cancelled || timeout.elapsed() > 5000 ||
            std::ranges::any_of(readers, [](const auto& r) { return r->failed; }))
            return result;
        const int ret = pw_loop_iterate(loop, 50);
        if (ret < 0 && ret != -EINTR)
            return result;
    }
    for (qsizetype i = 0; i < monitors.size(); ++i) {
        auto& monitor = monitors[i];
        monitor.frame.pixels = std::move(readers[i]->image);
        if (!monitor.frame.geometry.isValid())
            monitor.frame.geometry.setSize(monitor.frame.pixels.size());
        result.frames.append(std::move(monitor.frame));
    }
    result.error.clear();
    return result;
}
} // namespace openpaint
