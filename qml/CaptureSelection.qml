// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPaint

ApplicationWindow {
    id: chooser
    required property ScreenshotController controller
    property bool monitorMode: false
    property int monitorIndex: 0
    property rect area
    property bool adjustable: false
    readonly property rect desktop: controller.desktopBounds
    readonly property var monitors: controller.monitors
    readonly property rect chosenRect: monitorMode && monitors[monitorIndex] ? monitors[monitorIndex].geometry : area
    readonly property bool canAccept: monitors.some(monitor => {
        const m = monitor.geometry;
        const r = chosenRect;
        return r.width > 0 && r.height > 0 && r.x < m.x + m.width && r.x + r.width > m.x && r.y < m.y + m.height && r.y + r.height > m.y;
    })
    title: monitorMode ? qsTr("Choose a monitor") : qsTr("Select a screenshot area")
    transientParent: null
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    visible: false
    color: "#141619"
    palette.window: Theme.window
    palette.windowText: Theme.text
    palette.button: Theme.panel
    palette.buttonText: Theme.text
    palette.dark: Theme.accent
    palette.brightText: Theme.accentText
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.accentText

    function openSelection(byMonitor: bool) {
        monitorMode = byMonitor;
        adjustable = false;
        monitorIndex = 0;
        const m = monitors[0].geometry;
        area = Qt.rect(m.x + Math.floor(m.width / 4), m.y + Math.floor(m.height / 4), Math.max(1, Math.floor(m.width / 2)), Math.max(1, Math.floor(m.height / 2)));
        // Also size the client on displays without a window manager handling fullscreen.
        width = screen.width;
        height = screen.height;
        if (!Qt.platform.pluginName.startsWith("wayland")) {
            x = screen.virtualX;
            y = screen.virtualY;
        }
        showFullScreen();
        requestActivate();
        preview.forceActiveFocus();
    }
    function accept() {
        if (!canAccept)
            return;
        if (monitorMode)
            controller.acceptMonitor(monitorIndex);
        else
            controller.acceptRegion(area);
    }
    function adjust(dx: int, dy: int, resize: bool) {
        adjustable = !monitorMode;
        if (monitorMode) {
            const count = monitors.length;
            monitorIndex = (monitorIndex + dx + dy + count) % count;
        } else if (resize) {
            area = Qt.rect(area.x, area.y, Math.max(1, Math.min(desktop.x + desktop.width - area.x, area.width + dx)), Math.max(1, Math.min(desktop.y + desktop.height - area.y, area.height + dy)));
        } else {
            area = Qt.rect(Math.max(desktop.x, Math.min(desktop.x + desktop.width - area.width, area.x + dx)), Math.max(desktop.y, Math.min(desktop.y + desktop.height - area.height, area.y + dy)), area.width, area.height);
        }
    }
    onClosing: function (event) {
        if (visible) {
            event.accepted = false;
            controller.cancel();
        }
    }
    Shortcut {
        sequence: "Escape"
        enabled: chooser.visible && chooser.active
        onActivated: chooser.controller.cancel()
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: actions.implicitHeight + 16
            color: Theme.window
            RowLayout {
                id: actions
                anchors.fill: parent
                anchors.margins: 8
                spacing: 12
                Label {
                    Layout.fillWidth: true
                    text: chooser.monitorMode ? qsTr("Click a monitor or use the arrow keys.") : chooser.adjustable ? qsTr("Drag inside to move or drag a corner to resize. Enter captures.") : qsTr("Drag to select. Use arrows to move and Shift+arrows to resize.")
                    color: Theme.text
                    wrapMode: Text.WordWrap
                }
                Label {
                    text: chooser.monitorMode && chooser.monitors[chooser.monitorIndex] ? chooser.monitors[chooser.monitorIndex].name : qsTr("%1 × %2").arg(chooser.area.width).arg(chooser.area.height)
                    color: Theme.text
                }
                Button {
                    objectName: "screenshotAccept"
                    text: qsTr("Capture")
                    highlighted: true
                    enabled: chooser.canAccept
                    onClicked: chooser.accept()
                }
                Button {
                    text: qsTr("Cancel")
                    onClicked: chooser.controller.cancel()
                }
            }
        }
        Item {
            id: stage
            Layout.fillWidth: true
            Layout.fillHeight: true
            readonly property real fit: chooser.desktop.width > 0 && chooser.desktop.height > 0 ? Math.min(width / chooser.desktop.width, height / chooser.desktop.height) : 0
            CapturePreview {
                id: preview
                objectName: "screenshotPreview"
                width: stage.fit * chooser.desktop.width
                height: stage.fit * chooser.desktop.height
                anchors.centerIn: parent
                controller: chooser.controller
                activeFocusOnTab: true
                Accessible.role: Accessible.Pane
                Accessible.name: chooser.title
                Accessible.description: chooser.monitorMode && chooser.monitors[chooser.monitorIndex] ? chooser.monitors[chooser.monitorIndex].name : qsTr("X %1, Y %2, width %3, height %4").arg(chooser.area.x).arg(chooser.area.y).arg(chooser.area.width).arg(chooser.area.height)
                readonly property rect highlightRect: Qt.rect((chooser.chosenRect.x - chooser.desktop.x) * stage.fit, (chooser.chosenRect.y - chooser.desktop.y) * stage.fit, chooser.chosenRect.width * stage.fit, chooser.chosenRect.height * stage.fit)
                Keys.onPressed: function (event) {
                    switch (event.key) {
                    case Qt.Key_Left:
                    case Qt.Key_Right:
                    case Qt.Key_Up:
                    case Qt.Key_Down:
                        chooser.adjust(event.key === Qt.Key_Left ? -1 : event.key === Qt.Key_Right ? 1 : 0, event.key === Qt.Key_Up ? -1 : event.key === Qt.Key_Down ? 1 : 0, Boolean(event.modifiers & Qt.ShiftModifier));
                        break;
                    case Qt.Key_Return:
                    case Qt.Key_Enter:
                        chooser.accept();
                        break;
                    default:
                        return;
                    }
                    event.accepted = true;
                }
                Repeater {
                    model: {
                        const h = preview.highlightRect;
                        const w = preview.width;
                        const ht = preview.height;
                        return [Qt.rect(0, 0, w, h.y), Qt.rect(0, h.y + h.height, w, ht - h.y - h.height), Qt.rect(0, h.y, h.x, h.height), Qt.rect(h.x + h.width, h.y, w - h.x - h.width, h.height)];
                    }
                    Rectangle {
                        required property rect modelData
                        x: modelData.x
                        y: modelData.y
                        width: modelData.width
                        height: modelData.height
                        color: "#77000000"
                    }
                }
                Rectangle {
                    x: preview.highlightRect.x
                    y: preview.highlightRect.y
                    width: preview.highlightRect.width
                    height: preview.highlightRect.height
                    color: "transparent"
                    border.color: "white"
                    border.width: 2
                }
                Repeater {
                    model: chooser.adjustable ? 4 : 0
                    Rectangle {
                        required property int index
                        x: preview.highlightRect.x + (index % 2 ? preview.highlightRect.width : 0) - width / 2
                        y: preview.highlightRect.y + (index >= 2 ? preview.highlightRect.height : 0) - height / 2
                        width: 9
                        height: 9
                        radius: 2
                        color: "white"
                        border.color: "#34383c"
                    }
                }
                MouseArea {
                    id: pointer
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: {
                        if (chooser.monitorMode)
                            return Qt.PointingHandCursor;
                        const grip = pressed ? corner : cornerAt(mouseX, mouseY);
                        if (grip >= 0)
                            return grip === 0 || grip === 3 ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor;
                        return (pressed ? moving : inside(mouseX, mouseY)) ? Qt.SizeAllCursor : Qt.CrossCursor;
                    }
                    property point start
                    property rect original
                    property bool moving: false
                    property int corner: -1
                    function inside(x: real, y: real): bool {
                        const r = preview.highlightRect;
                        return chooser.adjustable && x >= r.x && y >= r.y && x < r.x + r.width && y < r.y + r.height;
                    }
                    function cornerAt(x: real, y: real): int {
                        if (!chooser.adjustable)
                            return -1;
                        const r = preview.highlightRect;
                        const hx = Math.min(8, r.width / 3);
                        const hy = Math.min(8, r.height / 3);
                        const left = Math.abs(x - r.x) <= hx;
                        const top = Math.abs(y - r.y) <= hy;
                        if ((!left && Math.abs(x - r.x - r.width) > hx) || (!top && Math.abs(y - r.y - r.height) > hy))
                            return -1;
                        return (top ? 0 : 2) + (left ? 0 : 1);
                    }
                    function mapped(x: real, y: real): point {
                        const d = chooser.desktop;
                        return Qt.point(d.x + Math.max(0, Math.min(d.width - 1, Math.floor(x / stage.fit))), d.y + Math.max(0, Math.min(d.height - 1, Math.floor(y / stage.fit))));
                    }
                    function updateArea(x: real, y: real) {
                        const end = mapped(x, y);
                        const dx = end.x - start.x;
                        const dy = end.y - start.y;
                        const d = chooser.desktop;
                        const r = original;
                        if (corner >= 0) {
                            const right = r.x + r.width;
                            const bottom = r.y + r.height;
                            const leftGrip = corner % 2 === 0;
                            const topGrip = corner < 2;
                            const l = leftGrip ? Math.max(d.x, Math.min(right - 1, r.x + dx)) : r.x;
                            const t = topGrip ? Math.max(d.y, Math.min(bottom - 1, r.y + dy)) : r.y;
                            const rightEdge = leftGrip ? right : Math.max(l + 1, Math.min(d.x + d.width, right + dx));
                            const bottomEdge = topGrip ? bottom : Math.max(t + 1, Math.min(d.y + d.height, bottom + dy));
                            chooser.area = Qt.rect(l, t, rightEdge - l, bottomEdge - t);
                        } else if (moving) {
                            chooser.area = Qt.rect(Math.max(d.x, Math.min(d.x + d.width - r.width, r.x + dx)), Math.max(d.y, Math.min(d.y + d.height - r.height, r.y + dy)), r.width, r.height);
                        } else {
                            chooser.area = Qt.rect(Math.min(start.x, end.x), Math.min(start.y, end.y), Math.abs(dx) + 1, Math.abs(dy) + 1);
                        }
                    }
                    onPressed: function (mouse) {
                        preview.forceActiveFocus();
                        start = mapped(mouse.x, mouse.y);
                        if (chooser.monitorMode) {
                            const selected = chooser.monitors.findIndex(monitor => {
                                const r = monitor.geometry;
                                return start.x >= r.x && start.x < r.x + r.width && start.y >= r.y && start.y < r.y + r.height;
                            });
                            if (selected >= 0)
                                chooser.monitorIndex = selected;
                        } else {
                            original = chooser.area;
                            corner = cornerAt(mouse.x, mouse.y);
                            moving = corner < 0 && inside(mouse.x, mouse.y);
                            updateArea(mouse.x, mouse.y);
                        }
                    }
                    onPositionChanged: function (mouse) {
                        if (pressed && !chooser.monitorMode)
                            updateArea(mouse.x, mouse.y);
                    }
                    onReleased: function (mouse) {
                        if (!chooser.monitorMode) {
                            updateArea(mouse.x, mouse.y);
                            chooser.adjustable = true;
                        }
                    }
                }
            }
        }
    }
}
