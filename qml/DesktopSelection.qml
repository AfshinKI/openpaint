// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQml.Models
import OpenPaint

QtObject {
    id: selection
    required property int mode
    required property var monitors
    property bool active: false
    property bool windowsPrepared: false
    property Window captureToolbar: null
    property rect area
    property int monitorIndex: 0
    signal captureRequested
    signal copyCaptureRequested
    signal cancelRequested
    signal presentOutputs(bool onToolbarScreen)
    signal toolbarScreenReady

    readonly property rect desktop: {
        if (!monitors.length)
            return Qt.rect(0, 0, 0, 0);
        let left = monitors[0].geometry.x;
        let top = monitors[0].geometry.y;
        let right = left;
        let bottom = top;
        for (const m of monitors) {
            left = Math.min(left, m.geometry.x);
            top = Math.min(top, m.geometry.y);
            right = Math.max(right, m.geometry.x + m.geometry.width);
            bottom = Math.max(bottom, m.geometry.y + m.geometry.height);
        }
        return Qt.rect(left, top, right - left, bottom - top);
    }
    function screenIndex(display: var): int {
        for (let i = 0; i < Application.screens.length; ++i) {
            if (Application.screens[i] === display)
                return i;
        }
        return Math.max(0, monitors.findIndex(m => display && m.name === display.name));
    }
    function windowFor(display: var): Window {
        return windows.objectAt(screenIndex(display)) as Window;
    }
    function open(display: var, showOverlays = true) {
        if (!monitors.length) {
            toolbarScreenReady();
            return;
        }
        monitorIndex = Math.min(screenIndex(display), monitors.length - 1);
        const r = monitors[monitorIndex].geometry;
        area = Qt.rect(r.x + Math.floor(r.width / 4), r.y + Math.floor(r.height / 4), Math.max(1, Math.floor(r.width / 2)), Math.max(1, Math.floor(r.height / 2)));
        active = showOverlays;
        if (active) {
            releaseWindows.stop();
            windowsPrepared = true;
            presentOutputs(true);
        }
        toolbarScreenReady();
        // Map every remaining input surface before the opening click returns.
        if (active)
            presentOutputs(false);
    }
    function close() {
        active = false;
        for (let i = 0; i < windows.count; ++i)
            (windows.objectAt(i) as Window).hide();
        if (windowsPrepared)
            releaseWindows.restart();
    }
    // Keep graphics for a quick second capture, then release the full-screen
    // buffers when the editor has been in use for a while.
    readonly property Timer releaseWindows: Timer {
        interval: 10000
        onTriggered: selection.windowsPrepared = false
    }
    function clamp(value: real, low: real, high: real): real {
        return Math.max(low, Math.min(high, value));
    }
    function moveArea(r: rect, dx: int, dy: int): rect {
        const d = desktop;
        return Qt.rect(clamp(r.x + dx, d.x, d.x + d.width - r.width), clamp(r.y + dy, d.y, d.y + d.height - r.height), r.width, r.height);
    }
    function arrow(dx: int, dy: int, resize: bool) {
        if (mode === ScreenshotController.Monitor) {
            monitorIndex = (monitorIndex + dx + dy + monitors.length) % monitors.length;
        } else if (mode === ScreenshotController.Area) {
            if (resize) {
                area = Qt.rect(area.x, area.y, clamp(area.width + dx, 1, desktop.x + desktop.width - area.x), clamp(area.height + dy, 1, desktop.y + desktop.height - area.y));
            } else {
                area = moveArea(area, dx, dy);
            }
        }
    }

    // Remove the parts of a monitor edge shared with another display. This also
    // outlines the steps of an L-shaped layout without drawing interior seams.
    function exposedEdge(index: int, edge: int): list<var> {
        const r = monitors[index].geometry;
        const vertical = edge < 2;
        const lo = vertical ? r.y : r.x;
        const hi = lo + (vertical ? r.height : r.width);
        const adjacent = [r.x - 1, r.x + r.width, r.y - 1, r.y + r.height][edge];
        let spans = [[lo, hi]];
        for (let i = 0; i < monitors.length; ++i) {
            if (i === index)
                continue;
            const n = monitors[i].geometry;
            const across = vertical ? n.x : n.y;
            if (adjacent < across || adjacent >= across + (vertical ? n.width : n.height))
                continue;
            const from = vertical ? n.y : n.x;
            const to = from + (vertical ? n.height : n.width);
            const remaining = [];
            for (const span of spans) {
                if (span[0] < from)
                    remaining.push([span[0], Math.min(span[1], from)]);
                if (span[1] > to)
                    remaining.push([Math.max(span[0], to), span[1]]);
            }
            spans = remaining;
        }
        return spans;
    }

    readonly property Connections outputs: Connections {
        target: Application
        function onScreensChanged() {
            if (selection.active)
                selection.cancelRequested();
            selection.windowsPrepared = false;
        }
    }
    readonly property Instantiator windows: Instantiator {
        active: selection.windowsPrepared
        model: Math.min(Application.screens.length, selection.monitors.length)
        delegate: Window {
            id: overlay
            required property int index
            objectName: "screenshotOverlay" + index
            title: qsTr("Screenshot selection")
            transientParent: null
            screen: Application.screens[index]
            // X11 compositors distinguish utility overlays from application windows
            // eligible for glass. Publish that role before the window is mapped.
            flags: (Qt.platform.pluginName === "xcb" ? Qt.Tool : Qt.Window) | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
            // Win32 layered-window hit testing sends zero-alpha pixels through to
            // the application underneath, including the inside of the selection.
            color: Qt.platform.os === "windows" ? "#01000000" : "transparent"
            visible: false
            readonly property rect layoutRect: selection.monitors[index]?.geometry ?? Qt.rect(0, 0, 1, 1)
            readonly property real factorX: width / layoutRect.width
            readonly property real factorY: height / layoutRect.height
            readonly property bool regionMode: selection.mode === ScreenshotController.Area
            readonly property bool monitorMode: selection.mode === ScreenshotController.Monitor
            readonly property bool selectedMonitor: monitorMode && selection.monitorIndex === index
            readonly property rect box: {
                const r = selection.area;
                return regionMode ? Qt.rect((r.x - layoutRect.x) * factorX, (r.y - layoutRect.y) * factorY, r.width * factorX, r.height * factorY) : Qt.rect(0, 0, width, height);
            }
            readonly property var perimeter: {
                const result = [];
                if (selection.mode !== ScreenshotController.All)
                    return result;
                for (let edge = 0; edge < 4; ++edge) {
                    const vertical = edge < 2;
                    for (const span of selection.exposedEdge(index, edge)) {
                        const start = (span[0] - (vertical ? layoutRect.y : layoutRect.x)) * (vertical ? factorY : factorX);
                        const length = (span[1] - span[0]) * (vertical ? factorY : factorX);
                        result.push(vertical ? Qt.rect(edge % 2 ? width - 4 : 0, start, 4, length) : Qt.rect(start, edge % 2 ? height - 4 : 0, length, 4));
                    }
                }
                return result;
            }
            LiveOverlaySurface {
                id: nativeSurface
                strokes: {
                    if (!overlay.regionMode && !overlay.selectedMonitor)
                        return overlay.perimeter;
                    const r = overlay.box;
                    const w = Math.min(3, r.width), h = Math.min(3, r.height);
                    const strokes = [Qt.rect(r.x, r.y, r.width, h), Qt.rect(r.x, r.y + r.height - h, r.width, h), Qt.rect(r.x, r.y, w, r.height), Qt.rect(r.x + r.width - w, r.y, w, r.height)];
                    if (overlay.regionMode) {
                        for (let i = 0; i < 4; ++i)
                            strokes.push(Qt.rect(r.x + (i % 2 ? r.width : 0) - 4.5, r.y + (i >= 2 ? r.height : 0) - 4.5, 9, 9));
                    }
                    return strokes;
                }
            }
            Connections {
                target: selection
                function onPresentOutputs(onToolbarScreen: bool) {
                    if (onToolbarScreen === (selection.monitorIndex === overlay.index))
                        overlay.present(!onToolbarScreen);
                }
            }
            property bool hasPresented: false
            function present(secondary: bool) {
                if (secondary && !hasPresented && selection.captureToolbar)
                    nativeSurface.presentAfterToolbar(overlay, selection.captureToolbar);
                hasPresented = true;
                width = screen.width;
                height = screen.height;
                if (Qt.platform.pluginName.startsWith("wayland")) {
                    showFullScreen();
                } else {
                    // Keep Cocoa on the user's desktop Space. A borderless, screen-sized
                    // window also lets desktop window managers keep the toolbar above it.
                    x = screen.virtualX;
                    y = screen.virtualY;
                    // Cover the X11 panel as well, so a region can start at a
                    // screen edge even when the system panel normally owns it.
                    if (Qt.platform.pluginName === "xcb")
                        showFullScreen();
                    else
                        show();
                }
                nativeSurface.attach(overlay);
            }
            Connections {
                target: overlay.screen
                enabled: selection.active
                function onWidthChanged() {
                    selection.cancelRequested();
                }
                function onHeightChanged() {
                    selection.cancelRequested();
                }
                function onVirtualXChanged() {
                    selection.cancelRequested();
                }
                function onVirtualYChanged() {
                    selection.cancelRequested();
                }
                function onDevicePixelRatioChanged() {
                    selection.cancelRequested();
                }
            }
            onClosing: function (event) {
                if (selection.active) {
                    event.accepted = false;
                    selection.cancelRequested();
                }
            }
            // The selection border and handles leave the live desktop visible on every display.
            Item {
                id: surface
                anchors.fill: parent
                clip: true
                Rectangle {
                    objectName: "screenshotOverlayOutline"
                    visible: overlay.regionMode || overlay.selectedMonitor
                    x: overlay.box.x
                    y: overlay.box.y
                    width: overlay.box.width
                    height: overlay.box.height
                    color: "transparent"
                    border.width: 3
                    border.color: "#253040"
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 1
                        color: "transparent"
                        border.width: 1
                        border.color: "white"
                    }
                }
                Repeater {
                    model: overlay.regionMode ? 4 : 0
                    Rectangle {
                        required property int index
                        x: overlay.box.x + (index % 2 ? overlay.box.width : 0) - width / 2
                        y: overlay.box.y + (index >= 2 ? overlay.box.height : 0) - height / 2
                        width: 9
                        height: 9
                        radius: 2
                        color: "white"
                        border.color: "#253040"
                    }
                }
                Repeater {
                    model: overlay.perimeter
                    Rectangle {
                        required property rect modelData
                        x: modelData.x
                        y: modelData.y
                        width: modelData.width
                        height: modelData.height
                        color: "white"
                        border.width: 1
                        border.color: "#253040"
                    }
                }
                MouseArea {
                    id: pointer
                    anchors.fill: parent
                    objectName: "screenshotOverlayInput"
                    focus: true
                    hoverEnabled: true
                    preventStealing: true
                    property point start
                    property rect original
                    property int corner: -1
                    property bool moving: false
                    function position(px: real, py: real): point {
                        // Native pointer grabs can deliver motion outside this output.
                        // Find the destination screen in Qt coordinates before converting
                        // to the capture layout, which can use a different density there.
                        const local = Qt.point(px, py);
                        const global = mapToGlobal(local);
                        let geom = overlay.layoutRect, from = local;
                        let width = surface.width, height = surface.height;
                        if (px < 0 || py < 0 || px >= width || py >= height) {
                            for (let i = 0; i < Application.screens.length && i < selection.monitors.length; ++i) {
                                const s = Application.screens[i];
                                if (i !== overlay.index && global.x >= s.virtualX && global.x < s.virtualX + s.width && global.y >= s.virtualY && global.y < s.virtualY + s.height) {
                                    geom = selection.monitors[i].geometry;
                                    from = Qt.point(global.x - s.virtualX, global.y - s.virtualY);
                                    width = s.width;
                                    height = s.height;
                                    break;
                                }
                            }
                        }
                        const d = selection.desktop;
                        return Qt.point(selection.clamp(Math.floor(geom.x + from.x * geom.width / width), d.x, d.x + d.width - 1), selection.clamp(Math.floor(geom.y + from.y * geom.height / height), d.y, d.y + d.height - 1));
                    }
                    function cornerAt(px: real, py: real): int {
                        const r = overlay.box;
                        for (let i = 0; i < 4; ++i) {
                            if (Math.abs(px - r.x - (i % 2 ? r.width : 0)) <= 7 && Math.abs(py - r.y - (i >= 2 ? r.height : 0)) <= 7)
                                return i;
                        }
                        return -1;
                    }
                    function inside(px: real, py: real): bool {
                        const r = overlay.box;
                        return overlay.regionMode && px >= r.x && px < r.x + r.width && py >= r.y && py < r.y + r.height;
                    }
                    cursorShape: {
                        if (!overlay.regionMode)
                            return overlay.monitorMode ? Qt.PointingHandCursor : Qt.ArrowCursor;
                        const c = pressed ? corner : cornerAt(mouseX, mouseY);
                        if (c >= 0)
                            return c === 0 || c === 3 ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor;
                        return (pressed ? moving : inside(mouseX, mouseY)) ? Qt.SizeAllCursor : Qt.CrossCursor;
                    }
                    function updateArea(px: real, py: real) {
                        const p = position(px, py), dx = p.x - start.x, dy = p.y - start.y;
                        const d = selection.desktop, r = original;
                        if (corner >= 0) {
                            const l = corner % 2 === 0 ? selection.clamp(r.x + dx, d.x, r.x + r.width - 1) : r.x;
                            const t = corner < 2 ? selection.clamp(r.y + dy, d.y, r.y + r.height - 1) : r.y;
                            const right = corner % 2 ? selection.clamp(r.x + r.width + dx, l + 1, d.x + d.width) : r.x + r.width;
                            const bottom = corner >= 2 ? selection.clamp(r.y + r.height + dy, t + 1, d.y + d.height) : r.y + r.height;
                            selection.area = Qt.rect(l, t, right - l, bottom - t);
                        } else if (moving) {
                            selection.area = selection.moveArea(r, dx, dy);
                        } else {
                            selection.area = Qt.rect(Math.min(start.x, p.x), Math.min(start.y, p.y), Math.abs(dx) + 1, Math.abs(dy) + 1);
                        }
                    }
                    onPressed: function (mouse) {
                        overlay.requestActivate();
                        forceActiveFocus();
                        if (overlay.monitorMode) {
                            selection.monitorIndex = overlay.index;
                        } else if (overlay.regionMode) {
                            start = position(mouse.x, mouse.y);
                            original = selection.area;
                            corner = cornerAt(mouse.x, mouse.y);
                            moving = corner < 0 && inside(mouse.x, mouse.y);
                            updateArea(mouse.x, mouse.y);
                        }
                    }
                    onPositionChanged: function (mouse) {
                        if (pressed && overlay.regionMode)
                            updateArea(mouse.x, mouse.y);
                    }
                    onReleased: function (mouse) {
                        if (overlay.regionMode)
                            updateArea(mouse.x, mouse.y);
                    }
                    onClicked: {
                        if (overlay.monitorMode)
                            selection.captureRequested();
                    }
                    Keys.onPressed: function (event) {
                        switch (event.key) {
                        case Qt.Key_C:
                            // Qt maps the physical Control key to Meta on macOS.
                            if (!overlay.regionMode || !(event.modifiers === Qt.ControlModifier || Qt.platform.os === "osx" && event.modifiers === Qt.MetaModifier))
                                return;
                            selection.copyCaptureRequested();
                            break;
                        case Qt.Key_Escape:
                            selection.cancelRequested();
                            break;
                        case Qt.Key_Enter:
                        case Qt.Key_Return:
                        case Qt.Key_Space:
                            selection.captureRequested();
                            break;
                        case Qt.Key_Left:
                        case Qt.Key_Right:
                        case Qt.Key_Up:
                        case Qt.Key_Down:
                            selection.arrow(event.key === Qt.Key_Left ? -1 : event.key === Qt.Key_Right ? 1 : 0, event.key === Qt.Key_Up ? -1 : event.key === Qt.Key_Down ? 1 : 0, Boolean(event.modifiers & Qt.ShiftModifier));
                            break;
                        default:
                            return;
                        }
                        event.accepted = true;
                    }
                }
            }
        }
    }
}
