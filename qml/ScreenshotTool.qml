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
    title: qsTr("OpenPaint Screenshot")
    transientParent: null
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowCloseButtonHint | Qt.CustomizeWindowHint | Qt.WindowStaysOnTopHint
    visible: false
    width: Math.ceil(controls.implicitWidth) + 24
    height: Math.ceil(controls.implicitHeight) + 16
    color: Theme.window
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
        previousVisibility = editorWindow.visibility;
        sessionActive = true;
        screen = editorWindow.screen;
        if (!Qt.platform.pluginName.startsWith("wayland")) {
            x = editorWindow.x + Math.round((editorWindow.width - width) / 2);
            y = editorWindow.y + Math.round((editorWindow.height - height) / 2);
        }
        show();
        editorWindow.hide();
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
        selection.hide();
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
        remainingSeconds = [0, 3, 5, 10][delay.currentIndex];
        if (remainingSeconds > 0)
            countdown.start();
        else
            grabDesktop();
    }
    function grabDesktop() {
        hide();
        captureService.capture(editor, pasteOrigin, preferences.mode, preferences.destination, 0);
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
    }
    ScreenshotController {
        id: captureService
        objectName: "screenshotController"
        onSelectionReady: {
            selection.screen = toolbar.screen;
            selection.openSelection(preferences.mode === ScreenshotController.Monitor);
        }
        onClipboardFocusNeeded: {
            toolbar.waitingForClipboard = true;
            selection.hide();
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
    CaptureSelection {
        id: selection
        objectName: "screenshotSelectionWindow"
        controller: captureService
    }
    component ModeButton: RadioButton {
        required property int captureMode
        enabled: !countdown.running
        checked: preferences.mode === captureMode
        onClicked: preferences.mode = captureMode
    }
    ColumnLayout {
        id: controls
        anchors.centerIn: parent
        spacing: 8
        RowLayout {
            spacing: 6
            ModeButton {
                objectName: "screenshotArea"
                text: qsTr("Area")
                captureMode: ScreenshotController.Area
            }
            ModeButton {
                objectName: "screenshotMonitor"
                text: qsTr("Monitor")
                captureMode: ScreenshotController.Monitor
            }
            ModeButton {
                objectName: "screenshotAll"
                text: qsTr("All monitors")
                captureMode: ScreenshotController.All
            }
            ToolSeparator {}
            ToolButton {
                id: settingsButton
                objectName: "screenshotSettings"
                text: qsTr("Screenshot settings")
                display: AbstractButton.IconOnly
                icon.source: "icons/settings.svg"
                icon.color: Theme.text
                checkable: true
                enabled: !countdown.running
                Accessible.name: text
                ToolTip.text: text
                ToolTip.visible: hovered
            }
            Button {
                id: shutter
                objectName: "screenshotShutter"
                text: countdown.running ? qsTr("Capture in %1 s").arg(toolbar.remainingSeconds) : qsTr("Capture")
                highlighted: true
                enabled: !countdown.running
                onClicked: toolbar.takeCapture()
            }
            Button {
                text: qsTr("Cancel")
                onClicked: toolbar.restoreEditor()
            }
        }
        RowLayout {
            visible: settingsButton.checked
            enabled: !countdown.running
            spacing: 6
            Label {
                text: qsTr("Delay")
            }
            ComboBox {
                id: delay
                objectName: "screenshotDelay"
                palette.dark: Theme.secondaryText
                Accessible.name: qsTr("Capture delay")
                model: [qsTr("None"), qsTr("3 seconds"), qsTr("5 seconds"), qsTr("10 seconds")]
                currentIndex: preferences.delayIndex
                onActivated: index => preferences.delayIndex = index
            }
            Label {
                Layout.leftMargin: 8
                text: qsTr("Send to")
            }
            ComboBox {
                objectName: "screenshotDestination"
                palette.dark: Theme.secondaryText
                implicitContentWidthPolicy: ComboBox.WidestText
                Accessible.name: qsTr("Screenshot destination")
                model: [qsTr("Canvas and clipboard"), qsTr("New layer and clipboard"), qsTr("Clipboard only")]
                readonly property var destinations: [ScreenshotController.Canvas, ScreenshotController.NewLayer, ScreenshotController.ClipboardOnly]
                currentIndex: destinations.indexOf(preferences.destination)
                onActivated: index => preferences.destination = destinations[index]
            }
        }
    }
}
