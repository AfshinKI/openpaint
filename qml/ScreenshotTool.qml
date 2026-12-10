// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPaint

ApplicationWindow {
    id: toolbar
    required property Window editorWindow
    required property Editor editor
    signal layerAdded
    signal captureError(string message)
    property bool sessionActive: false
    property bool waitingForClipboard: false
    property int previousVisibility: Window.Windowed
    property point pasteOrigin
    property int remainingSeconds: 0
    property rect captureArea
    property int captureMonitor: 0
    property bool nativeSurfaceAttached: false
    readonly property Item canvasController: null
    readonly property real backgroundAlpha: Appearance.effectiveGlassEnabled ? Appearance.surfaceOpacity / 100 : 1
    readonly property bool compactLayout: screen.width < (captureService.monitors.length > 1 ? 720 : 580)
    title: qsTr("OpenPaint Screenshot")
    transientParent: null
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowCloseButtonHint | Qt.CustomizeWindowHint | Qt.WindowStaysOnTopHint
    visible: false
    width: Math.ceil(controls.implicitWidth) + 24
    height: Math.ceil(controls.implicitHeight) + 16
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

    function openToolbar(origin: point) {
        if (sessionActive)
            return;
        pasteOrigin = origin;
        if (!nativeSurfaceAttached) {
            BlurSupport.attachWindow(toolbar, Appearance);
            nativeSurfaceAttached = true;
        }
        previousVisibility = editorWindow.visibility;
        sessionActive = true;
        screen = editorWindow.screen;
        captureService.refreshScreens();
        editorWindow.hide();
        selection.open(screen);
        transientParent = selection.windowFor(screen);
        if (!Qt.platform.pluginName.startsWith("wayland")) {
            x = screen.virtualX + Math.round((screen.width - width) / 2);
            y = screen.virtualY + Math.max(0, screen.height - height - (screen.height < 500 ? 8 : 64));
        }
        show();
        if (!Qt.platform.pluginName.startsWith("wayland"))
            raise();
        requestActivate();
        shutter.forceActiveFocus();
    }
    function restoreEditor() {
        if (!sessionActive)
            return;
        sessionActive = false;
        waitingForClipboard = false;
        countdown.stop();
        remainingSeconds = 0;
        transientParent = null;
        selection.close();
        hide();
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
        if (visible)
            restoreEditor();
        else
            captureService.cancel();
    }
    function takeCapture() {
        if (!sessionActive || !visible || countdown.running)
            return;
        captureArea = selection.area;
        captureMonitor = selection.monitorIndex;
        transientParent = null;
        selection.close();
        remainingSeconds = [0, 3, 5, 10][delay.currentIndex];
        if (remainingSeconds > 0)
            countdown.start();
        else
            grabDesktop();
    }
    function grabDesktop() {
        hide();
        captureService.capture(editor, pasteOrigin, preferences.mode, preferences.destination, preferences.copyToClipboard, captureArea, captureMonitor);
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
        onActivated: toolbar.restoreEditor()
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
    ScreenshotController {
        id: captureService
        objectName: "screenshotController"
        onLayoutChanged: {
            if (countdown.running)
                toolbar.restoreEditor();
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
        objectName: "screenshotSelection"
        mode: preferences.mode
        monitors: captureService.monitors
        onCaptureRequested: toolbar.takeCapture()
        onCancelRequested: toolbar.restoreEditor()
    }
    component ModeButton: PaintButton {
        required property int captureMode
        enabled: !countdown.running
        checkable: true
        autoExclusive: true
        checked: preferences.mode === captureMode
        Accessible.role: Accessible.RadioButton
        onClicked: preferences.mode = captureMode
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
            Choice {
                visible: preferences.mode === ScreenshotController.Monitor && count > 1
                Layout.maximumWidth: 144
                objectName: "screenshotMonitorChoice"
                Accessible.name: qsTr("Monitor to capture")
                model: captureService.monitors
                textRole: "name"
                currentIndex: selection.monitorIndex
                onActivated: index => selection.monitorIndex = index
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
                enabled: !countdown.running
                onClicked: toolbar.takeCapture()
            }
            IconButton {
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
    }
}
