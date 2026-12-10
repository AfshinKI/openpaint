// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl
import QtQuick.Layouts
import OpenPaint

ApplicationWindow {
    id: toolbar
    required property Window editorWindow
    required property Editor editor
    property bool helperMode: false
    property bool usingExternalPicker: false
    property var helperMonitors: []
    readonly property var targetMonitors: helperMode ? helperMonitors : captureService.monitors
    readonly property bool coordinatePicker: !helperMode && Qt.platform.pluginName.startsWith("wayland")
    signal layerAdded
    signal captureError(string message)
    property bool sessionActive: false
    property bool waitingForClipboard: false
    property int previousVisibility: Window.Windowed
    property point pasteOrigin
    property int remainingSeconds: 0
    property rect captureArea
    property int captureMonitor: 0
    property bool copyCanvasOverride: false
    property bool monitorListOpen: false
    property bool waitingForPreviews: false
    property bool previewSessionOpen: false
    property bool nativeSurfaceAttached: false
    readonly property Item canvasController: null
    readonly property real backgroundAlpha: Appearance.effectiveGlassEnabled ? Appearance.surfaceOpacity / 100 : 1
    readonly property bool compactLayout: screen.width < (targetMonitors.length > 1 ? 720 : 580)
    title: qsTr("OpenPaint Screenshot")
    transientParent: null
    // Qt sets WM_TRANSIENT_FOR on X11 dialogs. The window manager can then
    // keep the toolbar above its fullscreen selection even after a desktop drag.
    flags: (Qt.platform.pluginName === "xcb" ? Qt.Dialog : Qt.Window) | Qt.WindowTitleHint | Qt.WindowCloseButtonHint | Qt.CustomizeWindowHint | Qt.WindowStaysOnTopHint
    visible: false
    readonly property int toolbarWidth: Math.ceil(controls.implicitWidth) + 24
    readonly property int toolbarHeight: Math.ceil(controls.implicitHeight) + 16
    width: toolbarWidth
    height: toolbarHeight
    // Fixed-size tool windows can float over the workspace on tiling Wayland desktops.
    minimumWidth: coordinatePicker ? toolbarWidth : 0
    maximumWidth: coordinatePicker ? toolbarWidth : 16777215
    minimumHeight: coordinatePicker ? toolbarHeight : 0
    maximumHeight: coordinatePicker ? toolbarHeight : 16777215
    color: "transparent"
    background: Rectangle {
        radius: Theme.surfaceRadius
        color: Qt.rgba(Theme.workspace.r, Theme.workspace.g, Theme.workspace.b, toolbar.backgroundAlpha)
        GlassSurface {
            objectName: "screenshotToolbarSurface"
            anchors.fill: parent
            radius: Theme.surfaceRadius
            raisedSurface: false
            backdropSource: null
        }
    }
    palette.window: Theme.window
    palette.windowText: Theme.text
    palette.button: Theme.panel
    palette.buttonText: Theme.text
    palette.dark: Theme.accent
    palette.brightText: Theme.accentText
    palette.base: Theme.panel
    palette.text: Theme.text
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.accentText

    Component.onCompleted: {
        if (helperMode)
            Qt.callLater(startHelper);
    }
    function applyPreferences(mode: int, destination: int, copy: bool, delayIndex: int) {
        preferences.mode = mode;
        preferences.destination = destination;
        preferences.copyToClipboard = copy;
        preferences.delayIndex = delayIndex;
    }
    function startHelper() {
        const config = externalPicker.initializeHelper();
        if (!config.monitors)
            return;
        helperMonitors = config.monitors;
        applyPreferences(config.mode, config.destination, config.copy, config.delayIndex);
        Appearance.desktopBlurAvailable = config.desktopBlurAvailable;
        screen = Application.screens[config.activeMonitor];
        sessionActive = true;
        showLocalToolbar();
    }
    function prepareToolbar() {
        if (!sessionActive && !helperMode && editorWindow.active)
            externalPicker.prepare();
    }
    function openToolbar(origin: point) {
        if (sessionActive)
            return;
        pasteOrigin = origin;
        previousVisibility = editorWindow.visibility;
        sessionActive = true;
        screen = editorWindow.screen;
        captureService.refreshScreens();
        if (externalPicker.available) {
            editorWindow.hide();
            usingExternalPicker = true;
            if (externalPicker.start(selection.screenIndex(screen), preferences.mode, preferences.destination, preferences.copyToClipboard, preferences.delayIndex, Appearance.desktopBlurAvailable))
                return;
            usingExternalPicker = false;
        }
        showLocalToolbar();
        editorWindow.hide();
    }
    function showLocalToolbar() {
        monitorListOpen = false;
        if (!nativeSurfaceAttached) {
            BlurSupport.attachWindow(toolbar, Appearance);
            nativeSurfaceAttached = true;
        }
        selection.open(screen, !coordinatePicker);
        requestActivate();
        shutter.forceActiveFocus();
    }
    function presentToolbar() {
        transientParent = coordinatePicker ? null : selection.windowFor(screen);
        if (!Qt.platform.pluginName.startsWith("wayland")) {
            x = screen.virtualX + Math.round((screen.width - width) / 2);
            y = screen.virtualY + Math.max(0, screen.height - height - (screen.height < 500 ? 8 : 64));
        }
        show();
        if (!Qt.platform.pluginName.startsWith("wayland"))
            raise();
    }
    function openMonitorList() {
        if (monitorListOpen) {
            monitorList.forceActiveFocus();
            return;
        }
        captureArea = selection.area;
        captureMonitor = selection.monitorIndex;
        waitingForPreviews = true;
        previewSessionOpen = true;
        transientParent = null;
        selection.close();
        hide();
        if (helperMode)
            externalPicker.requestMonitorPreviews();
        else
            captureService.requestMonitorPreviews();
    }
    function showMonitorPreviews(receivedCount: int) {
        if (!sessionActive || !waitingForPreviews || receivedCount !== targetMonitors.length)
            return;
        waitingForPreviews = false;
        monitorListOpen = true;
        selection.open(screen, !coordinatePicker);
        selection.area = captureArea;
        selection.monitorIndex = captureMonitor;
        monitorList.currentIndex = captureMonitor;
        requestActivate();
        monitorList.forceActiveFocus();
    }
    function closeMonitorList() {
        waitingForPreviews = false;
        monitorListOpen = false;
        if (!previewSessionOpen)
            return;
        previewSessionOpen = false;
        if (helperMode)
            externalPicker.clearMonitorPreviews();
        else
            captureService.clearMonitorPreviews();
    }
    function restoreEditor() {
        if (!sessionActive)
            return;
        sessionActive = false;
        waitingForClipboard = false;
        countdown.stop();
        remainingSeconds = 0;
        closeMonitorList();
        transientParent = null;
        selection.close();
        hide();
        if (helperMode)
            externalPicker.cancelHelper();
        else
            showEditor();
    }
    function showEditor() {
        if (!editorWindow.visible) {
            if (previousVisibility === Window.Maximized)
                editorWindow.showMaximized();
            else if (previousVisibility === Window.FullScreen)
                editorWindow.showFullScreen();
            else
                editorWindow.showNormal();
        }
        editorWindow.requestActivate();
    }
    function cancelCapture() {
        if (usingExternalPicker)
            externalPicker.cancel();
        else if (visible || waitingForPreviews)
            restoreEditor();
        else
            captureService.cancel();
    }
    function selectMode(mode: int) {
        preferences.mode = mode;
        if (mode === ScreenshotController.Monitor) {
            openMonitorList();
        } else {
            closeMonitorList();
            if (mode === ScreenshotController.All)
                takeCapture(false);
        }
    }
    function chooseMonitor(index: int) {
        if (index >= 0 && index < targetMonitors.length) {
            selection.monitorIndex = index;
            takeCapture(false);
        }
    }
    function takeCapture(copyCanvas: bool) {
        if (!sessionActive || !visible || countdown.running)
            return;
        copyCanvasOverride = copyCanvas;
        monitorListOpen = false;
        captureArea = selection.area;
        captureMonitor = selection.monitorIndex;
        transientParent = null;
        selection.close();
        remainingSeconds = copyCanvas ? 0 : [0, 3, 5, 10][delay.currentIndex];
        if (remainingSeconds > 0)
            countdown.start();
        else
            grabDesktop();
    }
    function grabDesktop() {
        hide();
        if (helperMode) {
            sessionActive = false;
            externalPicker.finishHelper(preferences.mode, preferences.destination, preferences.copyToClipboard, captureArea, captureMonitor, preferences.delayIndex, copyCanvasOverride);
        } else {
            deliverCapture(captureArea, captureMonitor, copyCanvasOverride);
        }
    }
    function deliverCapture(region: rect, monitor: int, copyCanvas: bool) {
        const destination = copyCanvas && preferences.destination === ScreenshotController.ClipboardOnly ? ScreenshotController.Canvas : preferences.destination;
        captureService.capture(editor, pasteOrigin, preferences.mode, destination, preferences.copyToClipboard || copyCanvas, region, monitor);
    }
    onHeightChanged: {
        if (visible && !Qt.platform.pluginName.startsWith("wayland"))
            y = Math.max(screen.virtualY, Math.min(y, screen.virtualY + screen.height - height - 8));
    }
    onClosing: function (event) {
        if (visible && sessionActive) {
            event.accepted = false;
            restoreEditor();
        }
    }
    Shortcut {
        sequence: "Escape"
        enabled: toolbar.visible && toolbar.active
        onActivated: {
            if (toolbar.monitorListOpen) {
                toolbar.closeMonitorList();
                monitorButton.forceActiveFocus();
            } else {
                toolbar.restoreEditor();
            }
        }
    }
    Shortcut {
        sequences: Qt.platform.os === "osx" ? [StandardKey.Copy, "Meta+C"] : [StandardKey.Copy]
        enabled: toolbar.visible && toolbar.active && preferences.mode === ScreenshotController.Area && !countdown.running
        onActivated: toolbar.takeCapture(true)
    }
    Timer {
        id: countdown
        interval: 1000
        repeat: true
        onTriggered: {
            if (--toolbar.remainingSeconds === 0) {
                stop();
                toolbar.grabDesktop();
            }
        }
    }
    QtObject {
        id: preferences
        property int mode: ScreenshotController.Area
        property int destination: ScreenshotController.Canvas
        property int delayIndex: 0
        property bool copyToClipboard: false
    }
    WaylandScreenshotPicker {
        id: externalPicker
        objectName: "waylandScreenshotPicker"
        onPreviewsRequested: {
            toolbar.previewSessionOpen = true;
            captureService.requestMonitorPreviews();
        }
        onPreviewsCleared: {
            toolbar.previewSessionOpen = false;
            captureService.clearMonitorPreviews();
        }
        onMonitorPreviewsChanged: toolbar.showMonitorPreviews(externalPicker.monitorPreviews.length)
        onSelected: function (mode, destination, copy, region, monitorIndex, delayIndex, copyCanvas) {
            toolbar.usingExternalPicker = false;
            toolbar.applyPreferences(mode, destination, copy, delayIndex);
            toolbar.deliverCapture(region, monitorIndex, copyCanvas);
        }
        onCancelled: {
            toolbar.usingExternalPicker = false;
            toolbar.restoreEditor();
        }
        onUnavailable: {
            toolbar.usingExternalPicker = false;
            toolbar.closeMonitorList();
            toolbar.showLocalToolbar();
        }
        onFailed: function (message) {
            toolbar.usingExternalPicker = false;
            toolbar.restoreEditor();
            toolbar.captureError(message);
        }
    }
    ScreenshotController {
        id: captureService
        objectName: "screenshotController"
        onLayoutChanged: {
            if (toolbar.usingExternalPicker)
                externalPicker.cancel();
            else if (countdown.running || toolbar.waitingForPreviews || toolbar.monitorListOpen)
                toolbar.restoreEditor();
        }
        onMonitorPreviewsChanged: {
            if (toolbar.usingExternalPicker)
                externalPicker.sendMonitorPreviews(captureService);
            else
                toolbar.showMonitorPreviews(captureService.monitorPreviews.length);
        }
        onClipboardFocusNeeded: {
            toolbar.waitingForClipboard = true;
            toolbar.showEditor();
        }
        onCancelled: toolbar.restoreEditor()
        onFailed: function (message) {
            toolbar.restoreEditor();
            toolbar.captureError(message);
        }
        onFinished: function (layerAdded) {
            toolbar.restoreEditor();
            if (layerAdded)
                toolbar.layerAdded();
        }
    }
    DesktopSelection {
        id: selection
        captureToolbar: toolbar.helperMode ? null : toolbar
        onToolbarScreenReady: toolbar.presentToolbar()
        objectName: "screenshotSelection"
        mode: preferences.mode
        monitors: toolbar.targetMonitors
        onCaptureRequested: toolbar.takeCapture(false)
        onCopyCaptureRequested: toolbar.takeCapture(true)
        onCancelRequested: toolbar.restoreEditor()
    }
    component ModeButton: PaintButton {
        required property int captureMode
        enabled: !countdown.running
        checkable: true
        autoExclusive: true
        checked: preferences.mode === captureMode
        Accessible.role: Accessible.RadioButton
        onClicked: toolbar.selectMode(captureMode)
        icon.width: 20
        icon.height: 20
        icon.color: Theme.text
    }
    component Choice: ComboBox {
        id: choice
        implicitContentWidthPolicy: ComboBox.WidestText
        palette.dark: Theme.secondaryText
        background: GlassSurface {
            radius: Theme.controlRadius
            backdropSource: null
            border.width: choice.visualFocus ? 2 : 1
            border.color: choice.visualFocus ? Theme.accent : Theme.divider
        }
    }
    ColumnLayout {
        id: controls
        anchors.centerIn: parent
        spacing: 8
        GridLayout {
            Layout.fillWidth: true
            columns: toolbar.compactLayout ? 2 : 7
            columnSpacing: 4
            rowSpacing: 4
            ModeButton {
                objectName: "screenshotArea"
                text: qsTr("Area")
                icon.source: "icons/selection.svg"
                captureMode: ScreenshotController.Area
            }
            ModeButton {
                id: monitorButton
                objectName: "screenshotMonitor"
                text: qsTr("Monitor")
                icon.source: "icons/monitor.svg"
                captureMode: ScreenshotController.Monitor
            }
            ModeButton {
                objectName: "screenshotAll"
                text: qsTr("All monitors")
                icon.source: "icons/monitors.svg"
                captureMode: ScreenshotController.All
            }
            Item {
                visible: !toolbar.compactLayout
                Layout.fillWidth: true
            }
            PaintButton {
                id: shutter
                objectName: "screenshotShutter"
                text: countdown.running ? qsTr("Capture in %1 s").arg(toolbar.remainingSeconds) : qsTr("Capture")
                icon.source: "icons/screenshot.svg"
                icon.color: Theme.text
                highlighted: true
                enabled: !countdown.running && !toolbar.monitorListOpen
                onClicked: toolbar.takeCapture(false)
            }
            IconButton {
                objectName: "screenshotCancel"
                symbol: "none"
                text: qsTr("Cancel screenshot")
                onClicked: toolbar.restoreEditor()
            }
        }
        GridLayout {
            enabled: !countdown.running
            columns: toolbar.compactLayout ? 2 : 5
            columnSpacing: 6
            rowSpacing: 4
            Label {
                text: qsTr("Delay")
                color: Theme.text
            }
            Choice {
                id: delay
                objectName: "screenshotDelay"
                Accessible.name: qsTr("Capture delay")
                model: [qsTr("None"), qsTr("3 seconds"), qsTr("5 seconds"), qsTr("10 seconds")]
                currentIndex: preferences.delayIndex
                onActivated: index => preferences.delayIndex = index
            }
            Label {
                Layout.leftMargin: toolbar.compactLayout ? 0 : 8
                text: qsTr("Send to")
                color: Theme.text
            }
            Choice {
                objectName: "screenshotDestination"
                Accessible.name: qsTr("Screenshot destination")
                model: [qsTr("Canvas"), qsTr("New layer"), qsTr("Clipboard only")]
                readonly property var destinations: [ScreenshotController.Canvas, ScreenshotController.NewLayer, ScreenshotController.ClipboardOnly]
                currentIndex: destinations.indexOf(preferences.destination)
                onActivated: index => preferences.destination = destinations[index]
            }
            PaintCheckBox {
                Layout.leftMargin: toolbar.compactLayout ? 0 : 6
                Layout.columnSpan: toolbar.compactLayout ? 2 : 1
                objectName: "screenshotCopy"
                text: qsTr("Copy to clipboard")
                checked: preferences.destination === ScreenshotController.ClipboardOnly || preferences.copyToClipboard
                enabled: preferences.destination !== ScreenshotController.ClipboardOnly
                onClicked: preferences.copyToClipboard = checked
            }
        }
        CaptureCoordinates {
            visible: toolbar.coordinatePicker && preferences.mode === ScreenshotController.Area
            enabled: !countdown.running
            desktop: selection.desktop
            area: selection.area
            monitors: toolbar.targetMonitors
            onCopyCaptureRequested: toolbar.takeCapture(true)
            onAreaEdited: function (area) {
                selection.area = area;
            }
        }
        GridView {
            id: monitorList
            objectName: "screenshotMonitorList"
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Choose a monitor to capture")
            Layout.fillWidth: true
            readonly property int columns: Math.max(1, Math.floor(width / cellWidth))
            cellWidth: Math.max(1, Math.min(134, width))
            cellHeight: 80
            Layout.preferredHeight: Math.min(Math.ceil(count / columns) * cellHeight, 160, Math.max(56, toolbar.screen.height / 3))
            visible: toolbar.monitorListOpen
            activeFocusOnTab: true
            clip: true
            keyNavigationEnabled: true
            model: toolbar.targetMonitors
            onCurrentIndexChanged: {
                if (visible && currentIndex >= 0)
                    selection.monitorIndex = currentIndex;
            }
            ScrollBar.vertical: ScrollBar {}
            Keys.onReturnPressed: toolbar.chooseMonitor(currentIndex)
            Keys.onEnterPressed: toolbar.chooseMonitor(currentIndex)
            Keys.onSpacePressed: toolbar.chooseMonitor(currentIndex)
            delegate: PaintButton {
                id: monitorTile
                required property int index
                required property var modelData
                objectName: "screenshotMonitorRow" + index
                width: monitorList.cellWidth - 6
                height: monitorList.cellHeight - 6
                padding: 4
                highlighted: monitorList.currentIndex === index
                Accessible.name: {
                    const geometry = modelData.geometry;
                    const display = qsTr("Display %1").arg(index + 1);
                    const name = modelData.name ? display + " · " + modelData.name : display;
                    return qsTr("%1 · %2 × %3").arg(name).arg(geometry.width).arg(geometry.height);
                }
                contentItem: Item {
                    MonitorThumbnail {
                        id: preview
                        objectName: "screenshotMonitorPreview" + monitorTile.index
                        anchors.fill: parent
                        source: toolbar.helperMode ? externalPicker : captureService
                        monitorIndex: monitorTile.index
                    }
                    Row {
                        anchors.centerIn: parent
                        spacing: 4
                        visible: !preview.ready
                        IconImage {
                            width: 26
                            height: 26
                            source: "icons/monitor.svg"
                            color: Theme.secondaryText
                        }
                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: monitorList.count > 1
                            text: monitorTile.index + 1
                            color: Theme.text
                        }
                    }
                }
                onHoveredChanged: {
                    if (hovered)
                        monitorList.currentIndex = index;
                }
                onClicked: toolbar.chooseMonitor(index)
            }
        }
    }
}
