// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQml.Models
import OpenPaint

ApplicationWindow {
    id: window
    property Action lastRotation: rotateRightAction
    property Action lastFlip: flipHorizontalAction
    readonly property bool documentOptionsOpen: resizeDialog.visible || exportOptions.visible || exportDialog.visible || saveAsFileDialog.visible || layersPanel.propertiesOpen
    readonly property bool textInputFocused: activeFocusItem instanceof TextInput || activeFocusItem instanceof TextEdit
    readonly property Editor editorController: editor
    readonly property CanvasItem canvasController: canvas
    readonly property list<Item> glassOverlayBackdropLayers: [window.background, window.menuBar, window.header, window.footer, canvas, floatingControls, textOptions, shapeToolbar, updateNotice]
    readonly property list<Item> glassBackdropLayers: [window.background, window.menuBar, window.header, window.footer, canvas]
    objectName: "mainWindow"
    width: 1449
    height: 1008
    minimumWidth: Math.max(1024, Math.ceil(ribbonControls.implicitWidth + 16))
    minimumHeight: 640
    visible: false
    Component.onCompleted: Qt.callLater(function () {
        BlurSupport.attachWindow(window, Appearance);
        window.show();
        BlurSupport.refresh();
    })
    title: (editor.dirty ? "* " : "") + editor.fileName + qsTr(" — OpenPaint")
    readonly property real backgroundAlpha: Appearance.effectiveGlassEnabled ? Appearance.surfaceOpacity / 100 : 1
    readonly property real clientRadius: Qt.platform.os !== "linux" || visibility === Window.Maximized || visibility === Window.FullScreen ? 0 : 12
    color: "transparent"
    Overlay.modal: Rectangle {
        color: "#66000000"
        bottomLeftRadius: window.clientRadius
        bottomRightRadius: window.clientRadius
    }
    background: Rectangle {
        objectName: "workspaceSurface"
        bottomLeftRadius: window.clientRadius
        bottomRightRadius: window.clientRadius
        color: Qt.rgba(Theme.workspace.r, Theme.workspace.g, Theme.workspace.b, window.backgroundAlpha)
    }
    palette.window: Theme.window
    palette.windowText: Theme.text
    palette.base: Theme.panel
    palette.text: Theme.text
    palette.button: Theme.panel
    palette.buttonText: Theme.text
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.accentText
    readonly property bool rulersVisible: Appearance.rulersVisible
    Action {
        id: rulersAction
        objectName: "rulersAction"
        text: qsTr("Rulers")
        shortcut: Qt.platform.os === "osx" ? "Meta+R" : "Ctrl+R"
        checkable: true
        checked: window.rulersVisible
        enabled: !window.textInputFocused
        onTriggered: Appearance.rulersVisible = !Appearance.rulersVisible
    }
    PrintService {
        id: printService
        onError: function (message) {
            printError.text = message;
            printError.open();
        }
    }
    MessageDialog {
        id: printError
        title: qsTr("Printing")
    }
    ScreenshotTool {
        id: screenshotTool
        objectName: "screenshotToolbar"
        editorWindow: window
        editor: window.editorController
        onLayerAdded: window.layersVisible = true
        onCaptureError: function (message) {
            screenshotError.text = message;
            screenshotError.open();
        }
    }
    MessageDialog {
        id: screenshotError
        title: qsTr("Screenshot")
    }
    Action {
        id: printAction
        text: qsTr("Print…")
        shortcut: StandardKey.Print
        enabled: editor.canEditLayers && !printService.active && !window.textInputFocused
        onTriggered: printService.printImage(editor, false)
    }
    BrushOptions {
        id: brushOptions
        objectName: "brushOptions"
        editor: window.editorController
    }
    PaintDialog {
        id: backgroundOptions
        objectName: "backgroundOptions"
        title: qsTr("Remove plain background")
        anchors.centerIn: parent
        modal: true
        width: 420
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: editor.removeBackground(backgroundTolerance.value)
        contentItem: ColumnLayout {
            Label {
                Layout.fillWidth: true
                text: qsTr("Removes border-connected colors similar to the dominant edge color on the active layer. Best for plain backgrounds; no AI model or download.")
                wrapMode: Text.WordWrap
                color: Theme.text
            }
            Label {
                text: qsTr("Color tolerance")
                color: Theme.text
            }
            PaintSpinBox {
                id: backgroundTolerance
                from: 0
                to: 255
                value: 24
                Accessible.name: qsTr("Background color tolerance")
            }
        }
    }
    property bool navigatorVisible: false
    property bool layersVisible: false
    function toggleLayers() {
        if (layersVisible) {
            layersVisible = false;
            canvas.forceActiveFocus();
        } else if (editor.enableLayers()) {
            layersVisible = true;
        }
    }
    Action {
        id: newLayerAction
        text: qsTr("New layer")
        shortcut: "Ctrl+Shift+N"
        enabled: editor.canEditLayers && editor.layers.length < 32 && !window.documentOptionsOpen && !window.textInputFocused
        onTriggered: {
            editor.addLayer();
            window.layersVisible = true;
        }
    }
    Connections {
        target: editor
        function onDocumentSessionChanged() {
            window.layersVisible = editor.needsProject;
        }
    }
    property bool discardClose: false
    property string pendingAction: ""
    function performPending() {
        const action = pendingAction;
        pendingAction = "";
        if (action === "close") {
            discardClose = true;
            close();
        } else if (action === "new")
            editor.newDocument();
        else if (action === "open")
            openDialog.open();
    }
    function requestChange(action: string) {
        if (editor.busy)
            return;
        if (editor.textActive) {
            pendingAction = action;
            textTransition.open();
            return;
        }
        editor.finish();
        if (editor.busy)
            return;
        pendingAction = action;
        if (editor.dirty)
            closeDialog.open();
        else
            performPending();
    }
    function saveDrawing() {
        editor.commitPreview();
        if (editor.busy)
            return;
        if (editor.fileUrl.toString() === "" || (editor.needsProject && !editor.fileUrl.toString().toLowerCase().endsWith(".ora")))
            saveDialog.open();
        else
            editor.saveFile(editor.fileUrl);
    }
    onClosing: function (close) {
        if (screenshotTool.sessionActive) {
            close.accepted = false;
            screenshotTool.cancelCapture();
            return;
        }
        if (editor.busy) {
            close.accepted = false;
            return;
        }
        if (editor.textActive) {
            close.accepted = false;
            window.requestChange("close");
            return;
        }
        editor.finish();
        if (editor.busy)
            close.accepted = false;
        else if (editor.dirty && !discardClose) {
            close.accepted = false;
            requestChange("close");
        }
    }
    Binding {
        target: Appearance
        property: "desktopBlurAvailable"
        value: BlurSupport.ready
    }
    Timer {
        interval: 800
        repeat: true
        running: Appearance.welcomePending && !welcomeDialog.visible
        onTriggered: {
            if (window.visible && !window.Overlay.overlay.visible && !editor.busy && !editor.interactionActive)
                welcomeDialog.open();
        }
    }
    WelcomeDialog {
        id: welcomeDialog
        objectName: "welcomeDialog"
        parent: Overlay.overlay
        onClosed: canvas.forceActiveFocus()
    }
    GlassSetupDialog {
        id: glassSetup
        objectName: "glassSetupDialog"
        parent: Overlay.overlay
        onClosed: {
            if (appearanceDialog.visible)
                appearanceDialog.focusGlassSetup();
            else if (updatesDialog.visible)
                updatesDialog.focusBlurHelp();
            else
                canvas.forceActiveFocus();
        }
    }
    UpdateService {
        id: updateService
        objectName: "updateService"
        onUpdateFound: updateNotice.dismissed = false
    }
    AppearanceDialog {
        id: appearanceDialog
        onGlassSetupRequested: glassSetup.open()
        objectName: "appearanceDialog"
        parent: Overlay.overlay
    }
    UpdatesDialog {
        id: updatesDialog
        service: updateService
        onBlurHelpRequested: glassSetup.open()
        objectName: "updatesDialog"
        parent: Overlay.overlay
    }
    ExportDialog {
        id: exportOptions
        objectName: "exportOptions"
        editor: window.editorController
        parent: Overlay.overlay
        onChooseDestination: {
            if (exportOptions.savesDocument)
                saveAsFileDialog.open();
            else
                exportDialog.open();
        }
    }
    ResizeDialog {
        id: resizeDialog
        objectName: "resizeDialog"
        editor: window.editorController
        parent: Overlay.overlay
    }
    SelectionOptions {
        id: selectionOptions
        objectName: "selectionOptions"
        editor: window.editorController
        parent: Overlay.overlay
    }
    TextOptions {
        id: textOptions
        objectName: "textOptions"
        editor: window.editorController
        anchors.top: canvas.top
        anchors.topMargin: 8
        anchors.horizontalCenter: parent.horizontalCenter
        z: 3
        visible: window.editorController.tool === Editor.Text
        onChooseBorderColor: colorDialog.begin(window.editorController.textBorderColor, "textBorder")
        onReturnToText: {
            if (window.editorController.textReady)
                textOverlay.focusInput();
        }
    }
    PaintDialog {
        id: textTransition
        objectName: "textTransition"
        title: qsTr("Finish editing text?")
        anchors.centerIn: parent
        modal: true
        property bool resumeAction: false
        standardButtons: Dialog.Apply | Dialog.Discard | Dialog.Cancel
        onApplied: {
            editor.commitPreview();
            resumeAction = true;
            close();
        }
        onDiscarded: {
            editor.cancel();
            resumeAction = true;
        }
        onRejected: {
            resumeAction = false;
            window.pendingAction = "";
        }
        onClosed: {
            if (resumeAction) {
                resumeAction = false;
                const action = window.pendingAction;
                window.pendingAction = "";
                window.requestChange(action);
            } else if (editor.textActive)
                textOverlay.focusInput();
        }
        Label {
            text: qsTr("Apply text, discard this text box, or keep editing.")
            color: Theme.text
        }
    }
    GlassSurface {
        id: shapeToolbar
        objectName: "shapeToolbar"
        anchors.top: canvas.top
        anchors.topMargin: 8
        anchors.horizontalCenter: canvas.horizontalCenter
        width: shapeControls.implicitWidth + 16
        height: shapeControls.implicitHeight + 16
        radius: Theme.surfaceRadius
        z: 3
        visible: editor.previewActive && !editor.textActive && !editor.floatingActive
        enabled: !editor.busy
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: wheel => wheel.accepted = true
        }
        RowLayout {
            id: shapeControls
            anchors.fill: parent
            anchors.margins: 8
            spacing: 6
            Label {
                text: qsTr("Shape")
                color: Theme.secondaryText
                Layout.leftMargin: 4
                Layout.rightMargin: 6
            }
            PaintButton {
                objectName: "shapeOptionsButton"
                text: qsTr("Options")
                onClicked: shapeOptions.open()
            }
            PaintButton {
                objectName: "applyPreviewButton"
                text: qsTr("Apply")
                onClicked: {
                    editor.commitPreview();
                    canvas.forceActiveFocus();
                }
            }
            PaintButton {
                objectName: "cancelShapeButton"
                text: qsTr("Cancel")
                onClicked: {
                    editor.cancel();
                    canvas.forceActiveFocus();
                }
            }
        }
        Keys.onEscapePressed: {
            editor.cancel();
            canvas.forceActiveFocus();
        }
    }
    ShapeOptions {
        id: shapeOptions
        objectName: "shapeOptions"
        editor: window.editorController
        parent: Overlay.overlay
    }
    ColorPalette {
        id: customPalette
        objectName: "customPalette"
    }
    Editor {
        id: editor
        objectName: "editor"
        smartGuides: Appearance.smartGuides
    }
    Connections {
        target: editor
        function onErrorChanged() {
            if (!screenshotTool.sessionActive)
                errorDialog.open();
        }
        function onSaved(success: bool) {
            if (success && !editor.dirty)
                window.performPending();
            else
                window.pendingAction = "";
        }
    }
    Shortcut {
        sequence: "Escape"
        enabled: editor.loading
        onActivated: editor.cancelIo()
    }
    Shortcut {
        sequence: "Escape"
        enabled: screenshotTool.waitingForClipboard
        onActivated: screenshotTool.cancelCapture()
    }
    Action {
        id: newAction
        icon.source: "icons/new.svg"
        objectName: "newAction"
        text: qsTr("&New")
        shortcut: StandardKey.New
        enabled: !editor.busy && !window.documentOptionsOpen
        onTriggered: window.requestChange("new")
    }
    Action {
        id: openAction
        icon.source: "icons/open.svg"
        objectName: "openAction"
        text: qsTr("&Open…")
        shortcut: StandardKey.Open
        enabled: !editor.busy && !window.documentOptionsOpen
        onTriggered: window.requestChange("open")
    }
    Action {
        id: saveAction
        icon.source: "icons/save.svg"
        objectName: "saveAction"
        text: qsTr("&Save")
        shortcut: StandardKey.Save
        enabled: !editor.busy && !window.documentOptionsOpen
        onTriggered: window.saveDrawing()
    }
    Action {
        id: saveAsAction
        objectName: "saveAsAction"
        icon.source: "icons/save.svg"
        text: qsTr("Save &As…")
        shortcut: StandardKey.SaveAs
        enabled: !editor.busy && !window.documentOptionsOpen
        onTriggered: {
            editor.commitPreview();
            exportOptions.saveAsMode = true;
            exportOptions.open();
        }
    }
    Action {
        id: exportAction
        icon.source: "icons/export.svg"
        objectName: "exportAction"
        text: qsTr("Export &copy…")
        enabled: !editor.busy && !editor.previewActive && !window.documentOptionsOpen
        onTriggered: {
            exportOptions.saveAsMode = false;
            exportOptions.open();
        }
    }
    Action {
        id: quitAction
        icon.source: "icons/exit.svg"
        objectName: "quitAction"
        text: qsTr("&Quit")
        shortcut: "Ctrl+Q"
        enabled: !window.documentOptionsOpen
        onTriggered: window.close()
    }
    Action {
        id: undoAction
        icon.source: "icons/undo.svg"
        text: qsTr("Undo")
        shortcut: StandardKey.Undo
        enabled: editor.canUndo && !editor.loading && !editor.textActive && !window.documentOptionsOpen
        onTriggered: editor.undo()
    }
    Action {
        id: redoAction
        icon.source: "icons/redo.svg"
        text: qsTr("Redo")
        shortcut: "Ctrl+Y"
        enabled: editor.canRedo && !editor.loading && !editor.textActive && !window.documentOptionsOpen
        onTriggered: editor.redo()
    }
    Shortcut {
        sequence: "Ctrl+Shift+Z"
        enabled: !editor.textActive && !window.documentOptionsOpen
        onActivated: editor.redo()
    }
    Action {
        id: fitAction
        icon.source: "icons/fit.svg"
        text: qsTr("Fit")
        shortcut: "Ctrl+0"
        onTriggered: canvas.fit()
    }
    Action {
        id: zoomInAction
        icon.source: "icons/zoom-in.svg"
        text: qsTr("Zoom in")
        enabled: canvas.zoom < 32
        shortcut: StandardKey.ZoomIn
        onTriggered: canvas.zoomBy(1.25)
    }
    Action {
        id: zoomOutAction
        icon.source: "icons/zoom-out.svg"
        text: qsTr("Zoom out")
        enabled: canvas.zoom > 0.01
        shortcut: StandardKey.ZoomOut
        onTriggered: canvas.zoomBy(0.8)
    }
    Action {
        id: invertColorsAction
        objectName: "invertColorsAction"
        icon.source: "icons/invert-colors.svg"
        text: qsTr("Invert colors")
        enabled: editor.canInvertColors && !window.documentOptionsOpen
        onTriggered: editor.invertColors()
    }
    Action {
        id: rotateRightAction
        objectName: "rotateRightAction"
        icon.source: "icons/rotate-right.svg"
        text: editor.hasSelection ? qsTr("Rotate selection right 90°") : qsTr("Rotate image right 90°")
        enabled: editor.canSelect && !editor.busy && !window.documentOptionsOpen
        onTriggered: {
            window.lastRotation = rotateRightAction;
            editor.transformImage(0);
        }
    }
    Action {
        id: rotateLeftAction
        objectName: "rotateLeftAction"
        icon.source: "icons/rotate-left.svg"
        text: editor.hasSelection ? qsTr("Rotate selection left 90°") : qsTr("Rotate image left 90°")
        enabled: editor.canSelect && !editor.busy && !window.documentOptionsOpen
        onTriggered: {
            window.lastRotation = rotateLeftAction;
            editor.transformImage(1);
        }
    }
    Action {
        id: rotateHalfAction
        objectName: "rotateHalfAction"
        icon.source: "icons/rotate-half.svg"
        text: editor.hasSelection ? qsTr("Rotate selection 180°") : qsTr("Rotate image 180°")
        enabled: editor.canSelect && !editor.busy && !window.documentOptionsOpen
        onTriggered: {
            window.lastRotation = rotateHalfAction;
            editor.transformImage(2);
        }
    }
    Action {
        id: flipHorizontalAction
        objectName: "flipHorizontalAction"
        icon.source: "icons/flip.svg"
        text: editor.hasSelection ? qsTr("Flip selection horizontally") : qsTr("Flip image horizontally")
        enabled: editor.canSelect && !editor.busy && !window.documentOptionsOpen
        onTriggered: {
            window.lastFlip = flipHorizontalAction;
            editor.transformImage(3);
        }
    }
    Action {
        id: flipVerticalAction
        objectName: "flipVerticalAction"
        icon.source: "icons/flip-vertical.svg"
        text: editor.hasSelection ? qsTr("Flip selection vertically") : qsTr("Flip image vertically")
        enabled: editor.canSelect && !editor.busy && !window.documentOptionsOpen
        onTriggered: {
            window.lastFlip = flipVerticalAction;
            editor.transformImage(4);
        }
    }
    Action {
        id: resizeAction
        icon.source: "icons/resize.svg"
        objectName: "resizeAction"
        text: editor.hasSelection ? qsTr("Resize/skew selection…") : qsTr("Resize/skew image…")
        enabled: editor.canSelect && !editor.busy && !window.documentOptionsOpen
        onTriggered: resizeDialog.open()
    }
    Action {
        id: cropAction
        icon.source: "icons/crop.svg"
        text: qsTr("Crop to selection")
        enabled: editor.canSelect && editor.hasSelection && !editor.busy && !window.documentOptionsOpen
        onTriggered: editor.transformImage(5)
    }
    Action {
        id: copyAction
        icon.source: "icons/copy.svg"
        text: qsTr("Copy")
        shortcut: StandardKey.Copy
        enabled: editor.canSelect && !editor.busy && editor.hasSelection && !window.textInputFocused && !window.documentOptionsOpen
        onTriggered: editor.copySelection()
    }
    Action {
        id: copyVisibleAction
        icon.source: "icons/copy.svg"
        text: qsTr("Copy visible layers")
        shortcut: "Ctrl+Shift+C"
        enabled: copyAction.enabled
        onTriggered: editor.copyVisibleLayers()
    }
    Action {
        id: cutAction
        icon.source: "icons/cut.svg"
        text: qsTr("Cut")
        shortcut: StandardKey.Cut
        enabled: editor.canSelect && !editor.busy && editor.hasSelection && !window.textInputFocused && !window.documentOptionsOpen
        onTriggered: editor.cutSelection()
    }
    Action {
        id: pasteAction
        icon.source: "icons/paste.svg"
        text: qsTr("Paste")
        shortcut: StandardKey.Paste
        enabled: editor.canSelect && !editor.busy && !window.textInputFocused && !window.documentOptionsOpen
        onTriggered: editor.pasteClipboard(canvas.pasteOrigin(), false)
    }
    Action {
        id: pasteLayerAction
        objectName: "pasteLayerAction"
        icon.source: "icons/layer-add.svg"
        text: qsTr("Paste as New Layer")
        enabled: pasteAction.enabled
        onTriggered: editor.pasteClipboard(canvas.pasteOrigin(), true)
    }
    Action {
        id: selectAllAction
        icon.source: "icons/selection.svg"
        objectName: "selectAllAction"
        text: qsTr("Select all")
        shortcut: StandardKey.SelectAll
        enabled: !editor.busy && !editor.textActive && !window.textInputFocused && !window.documentOptionsOpen
        onTriggered: editor.selectAll()
    }
    Action {
        id: deselectAction
        icon.source: "icons/selection.svg"
        text: qsTr("Deselect")
        shortcut: "Ctrl+D"
        enabled: editor.canSelect && editor.hasSelection && !window.textInputFocused && !window.documentOptionsOpen
        onTriggered: editor.deselect()
    }
    Action {
        id: deleteSelectionAction
        icon.source: "icons/delete.svg"
        text: qsTr("Delete selection")
        shortcut: "Delete"
        enabled: editor.canSelect && editor.hasSelection && !window.textInputFocused && !window.documentOptionsOpen
        onTriggered: editor.deleteSelection()
    }
    Action {
        id: aboutAction
        icon.source: "icons/info.svg"
        objectName: "aboutAction"
        text: qsTr("&About OpenPaint")
        shortcut: "F1"
        onTriggered: aboutDialog.open()
    }
    ActionGroup {
        Action {
            id: systemThemeAction
            icon.source: "icons/menu.svg"
            objectName: "systemThemeAction"
            text: qsTr("&System")
            checkable: true
            checked: Theme.mode === 0
            onTriggered: Appearance.themeMode = 0
        }
        Action {
            id: lightThemeAction
            icon.source: "icons/palette.svg"
            objectName: "lightThemeAction"
            text: qsTr("&Light")
            checkable: true
            checked: Theme.mode === 1
            onTriggered: Appearance.themeMode = 1
        }
        Action {
            id: darkThemeAction
            icon.source: "icons/palette.svg"
            objectName: "darkThemeAction"
            text: qsTr("&Dark")
            checkable: true
            checked: Theme.mode === 2
            onTriggered: Appearance.themeMode = 2
        }
    }

    menuBar: ToolBar {
        leftPadding: 12
        rightPadding: 12
        topPadding: 2
        bottomPadding: 2
        background: GlassSurface {
            backdropSource: null
            raisedSurface: false
            radius: 0
            topLeftRadius: 0
            topRightRadius: 0
            border.width: 0
        }
        contentItem: RowLayout {
            spacing: 4
            MenuBar {
                objectName: "primaryMenuBar"
                background: Item {}
                delegate: MenuBarItem {
                    id: menuEntry
                    objectName: menu === fileMenu ? "fileMenuButton" : ""
                    contentItem: Text {
                        text: menuEntry.text.replace(/&/g, "")
                        textFormat: Text.PlainText
                        font: menuEntry.font
                        color: menuEntry.enabled ? Theme.text : Theme.secondaryText
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: GlassSurface {
                        backdropLayers: [window.background, canvas]
                        radius: Theme.controlRadius
                        selectedSurface: menuEntry.highlighted
                        visible: selectedSurface || menuEntry.visualFocus
                        color: menuEntry.highlighted ? Theme.hover : "transparent"
                    }
                }
                PaintMenu {
                    id: fileMenu
                    objectName: "fileMenu"
                    title: qsTr("&File")
                    PaintMenuItem {
                        action: newAction
                    }
                    PaintMenuItem {
                        action: openAction
                    }
                    PaintMenuItem {
                        action: saveAction
                    }
                    PaintMenuItem {
                        action: saveAsAction
                    }
                    PaintMenuItem {
                        action: exportAction
                    }
                    MenuSeparator {}
                    PaintMenuItem {
                        objectName: "updatesMenuItem"
                        symbol: "update"
                        text: qsTr("Updates…")
                        onTriggered: updatesDialog.open()
                    }
                    PaintMenuItem {
                        action: aboutAction
                    }
                    PaintMenuItem {
                        action: printAction
                    }
                    PaintMenuItem {
                        text: qsTr("Print preview…")
                        enabled: editor.canEditLayers && !printService.active
                        onTriggered: printService.printImage(editor, true)
                    }

                    MenuSeparator {}
                    PaintMenuItem {
                        action: quitAction
                    }
                }
                PaintMenu {
                    objectName: "editMenu"
                    title: qsTr("&Edit")
                    PaintMenuItem {
                        text: qsTr("Remove plain background")
                        enabled: editor.canEditLayers
                        onTriggered: backgroundOptions.open()
                    }
                    PaintMenu {
                        title: qsTr("Gradient")
                        implicitWidth: 304
                        PaintMenuItem {
                            text: qsTr("Linear gradient")
                            checkable: true
                            checked: editor.tool === Editor.Gradient && !editor.gradientRadial
                            enabled: !editor.busy && !editor.textActive
                            onTriggered: {
                                editor.gradientRadial = false;
                                editor.tool = Editor.Gradient;
                            }
                        }
                        PaintMenuItem {
                            text: qsTr("Radial gradient")
                            checkable: true
                            checked: editor.tool === Editor.Gradient && editor.gradientRadial
                            enabled: !editor.busy && !editor.textActive
                            onTriggered: {
                                editor.gradientRadial = true;
                                editor.tool = Editor.Gradient;
                            }
                        }
                        PaintMenuItem {
                            text: qsTr("Limit gradient to connected area")
                            checkable: true
                            checked: editor.gradientConnectedOnly
                            enabled: !editor.busy
                            onTriggered: editor.gradientConnectedOnly = !editor.gradientConnectedOnly
                        }
                    }
                    PaintMenuItem {
                        action: undoAction
                    }
                    PaintMenuItem {
                        action: redoAction
                    }
                    MenuSeparator {}
                    PaintMenuItem {
                        action: cutAction
                    }
                    PaintMenuItem {
                        action: copyAction
                    }
                    PaintMenuItem {
                        action: pasteAction
                    }
                    PaintMenuItem {
                        action: pasteLayerAction
                    }
                    MenuSeparator {}
                    PaintMenuItem {
                        action: copyVisibleAction
                    }
                    MenuSeparator {}
                    PaintMenuItem {
                        action: selectAllAction
                    }
                    PaintMenuItem {
                        action: deselectAction
                    }
                    PaintMenuItem {
                        action: deleteSelectionAction
                    }
                }
                PaintMenu {
                    title: qsTr("&View")
                    PaintMenuItem {
                        objectName: "gridMenuItem"
                        text: qsTr("Canvas grid")
                        checkable: true
                        checked: canvas.gridVisible
                        onTriggered: canvas.gridVisible = !canvas.gridVisible
                    }
                    PaintMenu {
                        title: qsTr("Grid spacing")
                        Repeater {
                            model: [1, 8, 16, 32, 64]
                            PaintMenuItem {
                                required property int modelData
                                text: qsTr("%1 px").arg(modelData)
                                checkable: true
                                checked: canvas.gridSpacing === modelData
                                onTriggered: canvas.gridSpacing = modelData
                            }
                        }
                    }
                    PaintMenuItem {
                        objectName: "navigatorMenuItem"
                        text: qsTr("Navigator")
                        checkable: true
                        checked: window.navigatorVisible
                        onTriggered: window.navigatorVisible = !window.navigatorVisible
                    }
                    PaintMenuItem {
                        action: rulersAction
                    }
                    PaintMenuItem {
                        objectName: "smartGuidesMenuItem"
                        text: qsTr("Smart guides")
                        checkable: true
                        checked: editor.smartGuides
                        onTriggered: Appearance.smartGuides = !Appearance.smartGuides
                    }
                    MenuSeparator {}
                    PaintMenuItem {
                        text: qsTr("Layers")
                        checkable: true
                        checked: window.layersVisible
                        enabled: window.layersVisible || editor.canEditLayers
                        onTriggered: window.toggleLayers()
                    }
                    PaintMenuItem {
                        action: fitAction
                    }
                    PaintMenuItem {
                        action: zoomInAction
                    }
                    PaintMenuItem {
                        action: zoomOutAction
                    }
                    PaintMenu {
                        title: qsTr("&Theme")
                        PaintMenuItem {
                            action: systemThemeAction
                        }
                        PaintMenuItem {
                            action: lightThemeAction
                        }
                        PaintMenuItem {
                            action: darkThemeAction
                        }
                    }
                }
            }
            ToolSeparator {}
            IconButton {
                objectName: "quickSaveButton"
                flat: true
                symbol: "save"
                shortcutLabel: "Ctrl+S"
                action: saveAction
                Accessible.name: text
            }
            IconButton {
                objectName: "quickUndoButton"
                flat: true
                symbol: "undo"
                shortcutLabel: "Ctrl+Z"
                action: undoAction
                Accessible.name: text
            }
            IconButton {
                objectName: "quickRedoButton"
                flat: true
                symbol: "redo"
                shortcutLabel: "Ctrl+Y"
                action: redoAction
                Accessible.name: text
            }
            Item {
                Layout.fillWidth: true
            }
            IconButton {
                objectName: "quickUpdatesButton"
                flat: true
                symbol: "update"
                text: updateService.available ? qsTr("OpenPaint %1 is available").arg(updateService.latestVersion) : qsTr("Check for updates")
                highlighted: updateService.available
                onClicked: updatesDialog.open()
            }
            IconButton {
                objectName: "settingsButton"
                flat: true
                symbol: "settings"
                text: qsTr("Settings")
                onClicked: settingsMenu.open()
                PaintMenu {
                    id: settingsMenu
                    objectName: "settingsMenu"
                    x: parent.width - width
                    y: parent.height
                    title: qsTr("Settings")
                    PaintMenuItem {
                        text: qsTr("Appearance")
                        enabled: false
                    }
                    PaintMenuItem {
                        action: systemThemeAction
                    }
                    PaintMenuItem {
                        action: lightThemeAction
                    }
                    PaintMenuItem {
                        action: darkThemeAction
                    }
                    MenuSeparator {}
                    PaintMenuItem {
                        objectName: "glassSettingsMenuItem"
                        text: qsTr("Glass appearance…")
                        onTriggered: appearanceDialog.open()
                    }
                }
            }
        }
    }
    header: ToolBar {
        objectName: "mainToolbar"
        height: 112
        background: GlassSurface {
            objectName: "ribbonSurface"
            backdropSource: null
            raisedSurface: false
            anchors.fill: parent
            anchors.margins: 4
            anchors.bottomMargin: 0
        }
        RowLayout {
            id: ribbonControls
            anchors.fill: parent
            anchors.margins: 8
            spacing: window.width < 1100 ? 0 : 4
            ColumnLayout {
                Layout.alignment: Qt.AlignBottom
                spacing: 0
                Item {
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 56
                    Layout.alignment: Qt.AlignHCenter
                    GlassSurface {
                        objectName: "selectSelectedSurface"
                        anchors.fill: parent
                        selectedSurface: true
                        radius: Theme.controlRadius
                        visible: editor.tool === Editor.Select || selectionMain.hovered || selectionDropdown.hovered || selectionMain.visualFocus || selectionDropdown.visualFocus
                        backdropLayers: [window.background, canvas]
                        border.width: 0
                    }
                    IconButton {
                        id: selectionMain
                        icon.width: 24
                        icon.height: 24
                        padding: 4
                        objectName: "selectionButton"
                        symbol: editor.colorSelection ? "wand" : editor.freeFormSelection ? "lasso" : "selection"
                        text: editor.colorSelection ? qsTr("Select by color") : editor.freeFormSelection ? qsTr("Select free-form") : qsTr("Select rectangle")
                        Accessible.name: text
                        background: Rectangle {
                            radius: Theme.controlRadius
                            bottomLeftRadius: 0
                            bottomRightRadius: 0
                            color: selectionMain.down ? Theme.pressed : selectionMain.hovered ? Theme.hover : "transparent"
                        }
                        enabled: editor.canSelect
                        onClicked: editor.tool = Editor.Select
                        width: parent.width
                        height: 36
                    }
                    PaintButton {
                        id: selectionDropdown
                        objectName: "selectionMenuButton"
                        text: "⌄"
                        Accessible.name: qsTr("Selection options")
                        y: 36
                        width: parent.width
                        height: 20
                        background: Rectangle {
                            radius: Theme.controlRadius
                            topLeftRadius: 0
                            topRightRadius: 0
                            color: selectionDropdown.down ? Theme.pressed : selectionDropdown.hovered ? Theme.hover : (Theme.dark ? "#0CFFFFFF" : "#08000000")
                            Rectangle {
                                width: parent.width - 2
                                x: 1
                                height: 1
                                color: Theme.text
                                opacity: 0.14
                            }
                        }
                        enabled: editor.canSelect || editor.floatingActive
                        onClicked: selectionMenu.open()
                        PaintMenu {
                            id: selectionMenu
                            objectName: "selectionMenu"
                            y: parent.height
                            PaintMenuItem {
                                symbol: "selection"
                                text: qsTr("Rectangle")
                                checkable: true
                                checked: editor.tool === Editor.Select && !editor.colorSelection && !editor.freeFormSelection
                                enabled: editor.canSelect
                                onTriggered: {
                                    editor.colorSelection = false;
                                    editor.freeFormSelection = false;
                                    editor.tool = Editor.Select;
                                }
                            }
                            PaintMenuItem {
                                objectName: "freeFormSelectionItem"
                                symbol: "lasso"
                                text: qsTr("Free-form")
                                checkable: true
                                checked: editor.tool === Editor.Select && !editor.colorSelection && editor.freeFormSelection
                                enabled: editor.canSelect
                                onTriggered: {
                                    editor.colorSelection = false;
                                    editor.freeFormSelection = true;
                                    editor.tool = Editor.Select;
                                }
                            }
                            PaintMenuItem {
                                objectName: "colorSelectionItem"
                                symbol: "wand"
                                text: qsTr("By color")
                                checkable: true
                                checked: editor.tool === Editor.Select && editor.colorSelection
                                enabled: editor.canSelect
                                onTriggered: {
                                    editor.freeFormSelection = false;
                                    editor.colorSelection = true;
                                    editor.tool = Editor.Select;
                                }
                            }
                            MenuSeparator {}
                            PaintMenuItem {
                                action: selectAllAction
                            }
                            PaintMenuItem {
                                symbol: "invert"
                                text: qsTr("Invert selection")
                                enabled: editor.canSelect && editor.hasSelection
                                onTriggered: editor.invertSelection()
                            }
                            PaintMenuItem {
                                symbol: "opacity"
                                text: qsTr("Transparent selection")
                                checkable: true
                                checked: editor.transparentSelection
                                onTriggered: editor.transparentSelection = !editor.transparentSelection
                            }
                            PaintMenuItem {
                                action: deselectAction
                            }
                            PaintMenuItem {
                                symbol: "resize"
                                text: editor.floatingActive ? qsTr("Selection position…") : qsTr("Selection bounds…")
                                enabled: editor.hasSelection
                                onTriggered: selectionOptions.open()
                            }
                            PaintMenuItem {
                                action: deleteSelectionAction
                            }
                        }
                    }
                    Rectangle {
                        anchors.fill: parent
                        radius: Theme.controlRadius
                        color: "transparent"
                        border.color: Appearance.effectiveGlassEnabled ? Theme.selectionOutline : Theme.accent
                        border.width: selectionMain.visualFocus || selectionDropdown.visualFocus ? 2 : editor.tool === Editor.Select ? 1 : 0
                    }
                }
                Label {
                    text: qsTr("Selection")
                    font.pointSize: window.font.pointSize * 0.9
                    color: Theme.secondaryText
                    Layout.topMargin: 4
                    Layout.alignment: Qt.AlignHCenter
                }
            }
            ToolSeparator {
                Layout.fillHeight: true
            }
            ColumnLayout {
                Layout.alignment: Qt.AlignBottom
                spacing: 4
                GridLayout {
                    columns: 3
                    rowSpacing: 2
                    columnSpacing: 4
                    IconButton {
                        Layout.row: 0
                        Layout.column: 0
                        flat: true
                        symbol: "crop"
                        ribbonIcon: true
                        objectName: "cropButton"
                        action: cropAction
                    }
                    Item {
                        Layout.row: 0
                        Layout.column: 1
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 32
                        GlassSurface {
                            anchors.fill: parent
                            radius: Theme.controlRadius
                            raisedSurface: false
                            backdropLayers: [window.background, canvas]
                            visible: rotateMain.hovered || rotateDropdown.hovered || rotateMain.visualFocus || rotateDropdown.visualFocus
                            border.width: rotateMain.visualFocus || rotateDropdown.visualFocus ? 2 : 1
                            border.color: Theme.divider
                        }
                        IconButton {
                            id: rotateMain
                            background: Rectangle {
                                radius: Theme.controlRadius
                                topRightRadius: 0
                                bottomRightRadius: 0
                                color: rotateMain.down ? Theme.pressed : rotateMain.hovered ? Theme.hover : "transparent"
                            }
                            width: 32
                            height: 32
                            flat: true
                            ribbonIcon: true
                            objectName: "rotateButton"
                            icon.source: window.lastRotation.icon.source
                            action: window.lastRotation
                        }
                        PaintButton {
                            id: rotateDropdown
                            padding: 0
                            background: Rectangle {
                                radius: Theme.controlRadius
                                topLeftRadius: 0
                                bottomLeftRadius: 0
                                color: rotateDropdown.down ? Theme.pressed : rotateDropdown.hovered ? Theme.hover : (Theme.dark ? "#0CFFFFFF" : "#08000000")
                                Rectangle {
                                    y: 1
                                    width: 1
                                    height: parent.height - 2
                                    color: Theme.text
                                    opacity: 0.14
                                }
                            }
                            x: 32
                            width: 16
                            height: 32
                            flat: true
                            objectName: "rotateMenuButton"
                            text: "⌄"
                            Accessible.name: qsTr("Rotation options")
                            implicitWidth: 16
                            implicitHeight: 32
                            enabled: rotateRightAction.enabled
                            onClicked: rotateMenu.open()
                            PaintMenu {
                                id: rotateMenu
                                objectName: "rotateMenu"
                                y: parent.height
                                PaintMenuItem {
                                    action: rotateRightAction
                                }
                                PaintMenuItem {
                                    action: rotateLeftAction
                                }
                                PaintMenuItem {
                                    action: rotateHalfAction
                                }
                            }
                        }
                    }
                    IconButton {
                        Layout.row: 1
                        Layout.column: 0
                        flat: true
                        symbol: "resize"
                        ribbonIcon: true
                        objectName: "resizeButton"
                        action: resizeAction
                    }
                    Item {
                        Layout.row: 1
                        Layout.column: 1
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 32
                        GlassSurface {
                            anchors.fill: parent
                            radius: Theme.controlRadius
                            raisedSurface: false
                            backdropLayers: [window.background, canvas]
                            visible: flipMain.hovered || flipDropdown.hovered || flipMain.visualFocus || flipDropdown.visualFocus
                            border.width: flipMain.visualFocus || flipDropdown.visualFocus ? 2 : 1
                            border.color: Theme.divider
                        }
                        IconButton {
                            id: flipMain
                            background: Rectangle {
                                radius: Theme.controlRadius
                                topRightRadius: 0
                                bottomRightRadius: 0
                                color: flipMain.down ? Theme.pressed : flipMain.hovered ? Theme.hover : "transparent"
                            }
                            width: 32
                            height: 32
                            flat: true
                            ribbonIcon: true
                            objectName: "flipButton"
                            icon.source: window.lastFlip.icon.source
                            action: window.lastFlip
                        }
                        PaintButton {
                            id: flipDropdown
                            padding: 0
                            background: Rectangle {
                                radius: Theme.controlRadius
                                topLeftRadius: 0
                                bottomLeftRadius: 0
                                color: flipDropdown.down ? Theme.pressed : flipDropdown.hovered ? Theme.hover : (Theme.dark ? "#0CFFFFFF" : "#08000000")
                                Rectangle {
                                    y: 1
                                    width: 1
                                    height: parent.height - 2
                                    color: Theme.text
                                    opacity: 0.14
                                }
                            }
                            x: 32
                            width: 16
                            height: 32
                            flat: true
                            objectName: "flipMenuButton"
                            text: "⌄"
                            Accessible.name: qsTr("Flip options")
                            implicitWidth: 16
                            implicitHeight: 32
                            enabled: flipHorizontalAction.enabled
                            onClicked: flipMenu.open()
                            PaintMenu {
                                id: flipMenu
                                objectName: "flipMenu"
                                y: parent.height
                                PaintMenuItem {
                                    action: flipHorizontalAction
                                }
                                PaintMenuItem {
                                    action: flipVerticalAction
                                }
                            }
                        }
                    }
                    IconButton {
                        Layout.row: 0
                        Layout.column: 2
                        flat: true
                        symbol: "invert-colors"
                        ribbonIcon: true
                        objectName: "invertColorsButton"
                        action: invertColorsAction
                    }
                    IconButton {
                        Layout.row: 1
                        Layout.column: 2
                        flat: true
                        symbol: "screenshot"
                        ribbonIcon: true
                        objectName: "screenshotButton"
                        text: qsTr("Take screenshot")
                        enabled: !screenshotTool.sessionActive && !editor.busy && !editor.interactionActive && !window.documentOptionsOpen
                        onHoveredChanged: {
                            if (hovered)
                                screenshotHover.restart();
                            else
                                screenshotHover.stop();
                        }
                        onVisualFocusChanged: {
                            if (visualFocus)
                                screenshotTool.prepareToolbar();
                        }
                        onPressed: screenshotTool.prepareToolbar()
                        onClicked: screenshotTool.openToolbar(canvas.pasteOrigin())
                        Timer {
                            id: screenshotHover
                            interval: 70
                            onTriggered: screenshotTool.prepareToolbar()
                        }
                    }
                }
                Label {
                    text: qsTr("Image")
                    font.pointSize: window.font.pointSize * 0.9
                    color: Theme.secondaryText
                    Layout.alignment: Qt.AlignHCenter
                }
            }
            ToolSeparator {
                Layout.fillHeight: true
            }
            ColumnLayout {
                Layout.alignment: Qt.AlignBottom
                GridLayout {
                    columns: 3
                    IconButton {
                        flat: true
                        Layout.row: 0
                        Layout.column: 0
                        symbol: "pencil"
                        ribbonIcon: true
                        objectName: "pencilButton"
                        text: qsTr("Pencil")
                        enabled: !editor.textActive
                        checkable: true
                        autoExclusive: true
                        checked: editor.tool === Editor.Pencil
                        onClicked: editor.tool = Editor.Pencil
                        Accessible.name: text
                    }
                    Item {
                        Layout.row: 0
                        Layout.column: 1
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 32
                        GlassSurface {
                            anchors.fill: parent
                            radius: Theme.controlRadius
                            raisedSurface: false
                            backdropLayers: [window.background, canvas]
                            selectedSurface: editor.tool === Editor.Fill || editor.tool === Editor.Gradient
                            visible: selectedSurface || fillMain.hovered || fillDropdown.hovered || fillMain.visualFocus || fillDropdown.visualFocus
                            border.width: fillMain.visualFocus || fillDropdown.visualFocus ? 2 : 1
                            border.color: selectedSurface ? Theme.selectionOutline : Theme.divider
                        }
                        IconButton {
                            id: fillMain
                            width: 32
                            height: 32
                            background: Rectangle {
                                radius: Theme.controlRadius
                                topRightRadius: 0
                                bottomRightRadius: 0
                                color: fillMain.down ? Theme.pressed : fillMain.hovered ? Theme.hover : "transparent"
                            }
                            flat: true
                            symbol: editor.tool === Editor.Gradient ? "gradient" : editor.fillAllMatching ? "fill-all" : "fill"
                            ribbonIcon: true
                            objectName: "fillButton"
                            text: editor.tool === Editor.Gradient ? (editor.gradientRadial ? qsTr("Radial gradient") : qsTr("Linear gradient")) : editor.fillAllMatching ? qsTr("Replace matching color") : qsTr("Contiguous fill")
                            enabled: !editor.textActive && !editor.busy
                            checkable: true
                            autoExclusive: true
                            checked: editor.tool === Editor.Fill || editor.tool === Editor.Gradient
                            onClicked: editor.tool = editor.tool === Editor.Gradient ? Editor.Gradient : Editor.Fill
                            Accessible.name: text
                        }
                        PaintButton {
                            id: fillDropdown
                            x: 32
                            background: Rectangle {
                                radius: Theme.controlRadius
                                topLeftRadius: 0
                                bottomLeftRadius: 0
                                color: fillDropdown.down ? Theme.pressed : fillDropdown.hovered ? Theme.hover : (Theme.dark ? "#0CFFFFFF" : "#08000000")
                                Rectangle {
                                    y: 1
                                    width: 1
                                    height: parent.height - 2
                                    color: Theme.text
                                    opacity: 0.14
                                }
                            }
                            objectName: "fillMenuButton"
                            text: "⌄"
                            flat: true
                            width: 16
                            implicitWidth: 16
                            height: 32
                            padding: 0
                            enabled: !editor.textActive && !editor.busy
                            Accessible.name: qsTr("Fill mode")
                            ToolTip.visible: hovered
                            ToolTip.text: Accessible.name
                            onClicked: fillModeMenu.open()
                            PaintMenu {
                                id: fillModeMenu
                                objectName: "fillModeMenu"
                                implicitWidth: 304
                                y: parent.height
                                PaintMenuItem {
                                    objectName: "contiguousFillItem"
                                    text: qsTr("Contiguous fill")
                                    symbol: "fill"
                                    checkable: true
                                    checked: editor.tool !== Editor.Gradient && !editor.fillAllMatching
                                    onTriggered: {
                                        editor.fillAllMatching = false;
                                        editor.tool = Editor.Fill;
                                    }
                                }
                                PaintMenuItem {
                                    objectName: "replaceMatchingFillItem"
                                    text: qsTr("Replace matching color")
                                    symbol: "fill-all"
                                    checkable: true
                                    checked: editor.tool !== Editor.Gradient && editor.fillAllMatching
                                    onTriggered: {
                                        editor.fillAllMatching = true;
                                        editor.tool = Editor.Fill;
                                    }
                                }
                                MenuSeparator {}
                                PaintMenuItem {
                                    text: qsTr("Linear gradient")
                                    symbol: "gradient"
                                    checkable: true
                                    checked: editor.tool === Editor.Gradient && !editor.gradientRadial
                                    onTriggered: {
                                        editor.gradientRadial = false;
                                        editor.tool = Editor.Gradient;
                                    }
                                }
                                PaintMenuItem {
                                    text: qsTr("Radial gradient")
                                    symbol: "gradient"
                                    checkable: true
                                    checked: editor.tool === Editor.Gradient && editor.gradientRadial
                                    onTriggered: {
                                        editor.gradientRadial = true;
                                        editor.tool = Editor.Gradient;
                                    }
                                }
                                PaintMenuItem {
                                    text: qsTr("Limit gradient to connected area")
                                    checkable: true
                                    checked: editor.gradientConnectedOnly
                                    enabled: !editor.busy
                                    onTriggered: editor.gradientConnectedOnly = !editor.gradientConnectedOnly
                                }
                            }
                        }
                    }
                    IconButton {
                        flat: true
                        Layout.row: 0
                        Layout.column: 2
                        symbol: "text"
                        ribbonIcon: true
                        objectName: "textButton"
                        text: qsTr("Text")
                        enabled: !editor.textActive
                        checkable: true
                        autoExclusive: true
                        checked: editor.tool === Editor.Text
                        onClicked: editor.tool = Editor.Text
                        Accessible.name: text
                    }
                    IconButton {
                        Layout.row: 1
                        Layout.column: 2
                        flat: true
                        symbol: "zoom-region"
                        objectName: "regionZoomButton"
                        text: qsTr("Zoom to region")
                        Accessible.description: qsTr("Drag a rectangle on the canvas to zoom into it. Escape cancels.")
                        enabled: !editor.textActive && !editor.busy
                        checkable: true
                        checked: editor.tool === Editor.Zoom
                        onClicked: editor.tool = Editor.Zoom
                    }
                    IconButton {
                        flat: true
                        Layout.row: 1
                        Layout.column: 0
                        symbol: "eyedropper"
                        ribbonIcon: true
                        objectName: "pickerButton"
                        text: qsTr("Color picker")
                        enabled: !editor.textActive
                        checkable: true
                        autoExclusive: true
                        checked: editor.tool === Editor.ColorPicker
                        onClicked: editor.tool = Editor.ColorPicker
                        Accessible.name: text
                    }
                    Item {
                        Layout.row: 1
                        Layout.column: 1
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 32
                        GlassSurface {
                            anchors.fill: parent
                            radius: Theme.controlRadius
                            raisedSurface: false
                            backdropLayers: [window.background, canvas]
                            objectName: "eraserSelectedSurface"
                            selectedSurface: editor.tool === Editor.Eraser
                            visible: selectedSurface || eraserMain.hovered || eraserDropdown.hovered || eraserMain.visualFocus || eraserDropdown.visualFocus
                            border.width: eraserMain.visualFocus || eraserDropdown.visualFocus ? 2 : 1
                            border.color: selectedSurface ? Theme.selectionOutline : Theme.divider
                        }
                        IconButton {
                            id: eraserMain
                            width: 32
                            height: 32
                            background: Rectangle {
                                radius: Theme.controlRadius
                                topRightRadius: 0
                                bottomRightRadius: 0
                                color: eraserMain.down ? Theme.pressed : eraserMain.hovered ? Theme.hover : "transparent"
                            }
                            flat: true
                            symbol: editor.transparentEraser ? "eraser" : "eraser-paper"
                            ribbonIcon: true
                            objectName: "eraserButton"
                            text: qsTr("Eraser")
                            enabled: !editor.textActive && !editor.busy
                            checkable: true
                            autoExclusive: true
                            checked: editor.tool === Editor.Eraser
                            onClicked: editor.tool = Editor.Eraser
                            Accessible.name: text
                        }
                        PaintButton {
                            id: eraserDropdown
                            x: 32
                            background: Rectangle {
                                radius: Theme.controlRadius
                                topLeftRadius: 0
                                bottomLeftRadius: 0
                                color: eraserDropdown.down ? Theme.pressed : eraserDropdown.hovered ? Theme.hover : (Theme.dark ? "#0CFFFFFF" : "#08000000")
                                Rectangle {
                                    y: 1
                                    width: 1
                                    height: parent.height - 2
                                    color: Theme.text
                                    opacity: 0.14
                                }
                            }
                            objectName: "eraserMenuButton"
                            text: "⌄"
                            flat: true
                            width: 16
                            implicitWidth: 16
                            height: 32
                            padding: 0
                            enabled: !editor.textActive && !editor.busy
                            Accessible.name: qsTr("Eraser: %1, %2").arg(editor.eraserSquare ? qsTr("square") : qsTr("round")).arg(editor.transparentEraser ? qsTr("transparent") : qsTr("paper white"))
                            ToolTip.visible: hovered
                            ToolTip.text: Accessible.name
                            onClicked: eraserMenu.open()
                            PaintMenu {
                                id: eraserMenu
                                objectName: "eraserMenu"
                                y: parent.height
                                PaintMenuItem {
                                    objectName: "erasePaperItem"
                                    symbol: "eraser-paper"
                                    text: qsTr("Paper white")
                                    checkable: true
                                    checked: !editor.transparentEraser
                                    onTriggered: editor.transparentEraser = false
                                }
                                PaintMenuItem {
                                    objectName: "eraseTransparentItem"
                                    symbol: "eraser"
                                    text: qsTr("Transparent")
                                    checkable: true
                                    checked: editor.transparentEraser
                                    onTriggered: editor.transparentEraser = true
                                }
                                MenuSeparator {}
                                PaintMenuItem {
                                    objectName: "eraseRoundItem"
                                    symbol: "eraser-round"
                                    text: qsTr("Round tip")
                                    checkable: true
                                    checked: !editor.eraserSquare
                                    onTriggered: {
                                        editor.tool = Editor.Eraser;
                                        editor.eraserSquare = false;
                                    }
                                }
                                PaintMenuItem {
                                    objectName: "eraseSquareItem"
                                    symbol: "eraser-square"
                                    text: qsTr("Square tip")
                                    checkable: true
                                    checked: editor.eraserSquare
                                    onTriggered: {
                                        editor.tool = Editor.Eraser;
                                        editor.eraserSquare = true;
                                    }
                                }
                            }
                        }
                    }
                }
                Label {
                    text: qsTr("Tools")
                    font.pointSize: window.font.pointSize * 0.9
                    color: Theme.secondaryText
                    Layout.alignment: Qt.AlignHCenter
                }
            }
            ToolSeparator {
                Layout.fillHeight: true
            }
            ColumnLayout {
                Layout.alignment: Qt.AlignBottom
                spacing: 0
                Item {
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 56
                    Layout.alignment: Qt.AlignHCenter
                    GlassSurface {
                        objectName: "brushSelectedSurface"
                        anchors.fill: parent
                        selectedSurface: true
                        radius: Theme.controlRadius
                        visible: editor.tool === Editor.Brush || brushesButton.hovered || brushDropdown.hovered || brushesButton.visualFocus || brushDropdown.visualFocus
                        backdropLayers: [window.background, canvas]
                        border.width: 0
                    }
                    IconButton {
                        id: brushesButton
                        flat: true
                        objectName: "brushesButton"
                        enabled: !editor.textActive
                        symbol: "brush"
                        icon.width: 24
                        icon.height: 24
                        width: 40
                        height: 36
                        padding: 2
                        text: qsTr("Brush")
                        background: Rectangle {
                            radius: Theme.controlRadius
                            bottomLeftRadius: 0
                            bottomRightRadius: 0
                            color: brushesButton.down ? Theme.pressed : brushesButton.hovered ? Theme.hover : "transparent"
                        }
                        onClicked: editor.tool = Editor.Brush
                        Accessible.name: text
                    }
                    PaintButton {
                        id: brushDropdown
                        objectName: "brushMenuButton"
                        flat: true
                        text: "⌄"
                        width: 40
                        height: 20
                        y: 36
                        background: Rectangle {
                            radius: Theme.controlRadius
                            topLeftRadius: 0
                            topRightRadius: 0
                            color: brushDropdown.down ? Theme.pressed : brushDropdown.hovered ? Theme.hover : (Theme.dark ? "#0CFFFFFF" : "#08000000")
                            Rectangle {
                                width: parent.width - 2
                                x: 1
                                height: 1
                                color: Theme.text
                                opacity: 0.14
                            }
                        }
                        enabled: !editor.textActive && !editor.busy
                        Accessible.name: qsTr("Brush styles")
                        onClicked: brushesMenu.open()
                        BrushMenu {
                            id: brushesMenu
                            onSettingsRequested: brushOptions.open()
                            objectName: "brushesMenu"
                            editor: window.editorController
                            y: brushDropdown.height
                        }
                    }
                    Rectangle {
                        anchors.fill: parent
                        radius: Theme.controlRadius
                        color: "transparent"
                        border.color: Appearance.effectiveGlassEnabled ? Theme.selectionOutline : Theme.accent
                        border.width: brushesButton.visualFocus || brushDropdown.visualFocus ? 2 : editor.tool === Editor.Brush ? 1 : 0
                    }
                }
                Label {
                    text: qsTr("Brushes")
                    font.pointSize: window.font.pointSize * 0.9
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 4
                    color: Theme.secondaryText
                }
            }
            ToolSeparator {
                Layout.fillHeight: true
            }
            ColumnLayout {
                Layout.alignment: Qt.AlignBottom
                spacing: 2
                RowLayout {
                    spacing: 2
                    ShapeGallery {
                        editor: window.editorController
                    }
                    ColumnLayout {
                        spacing: 2
                        IconButton {
                            objectName: "shapeOutlineButton"
                            flat: true
                            symbol: editor.shapeOutline ? ["outline-solid", "outline-dash", "outline-dot", "outline-dash-dot", "outline-dash-dot-dot"][editor.shapeLineStyle] : "shape-outline-off"
                            text: "⌄"
                            display: AbstractButton.TextBesideIcon
                            implicitWidth: 48
                            implicitHeight: 32
                            enabled: !editor.textActive && !editor.busy
                            Accessible.name: !editor.shapeOutline ? qsTr("Shape outline: off") : [qsTr("Shape outline: solid"), qsTr("Shape outline: dashed"), qsTr("Shape outline: dotted"), qsTr("Shape outline: dash-dot"), qsTr("Shape outline: dash-dot-dot")][editor.shapeLineStyle]
                            ToolTip.text: Accessible.name
                            onClicked: outlineMenu.open()
                            PaintMenu {
                                id: outlineMenu
                                objectName: "shapeOutlineMenu"
                                y: parent.height
                                PaintMenuItem {
                                    objectName: "noOutlineItem"
                                    autoExclusive: true
                                    symbol: "none"
                                    text: qsTr("No outline")
                                    checkable: true
                                    checked: !editor.shapeOutline
                                    onTriggered: editor.shapeOutline = false
                                }
                                PaintMenuItem {
                                    objectName: "solidOutlineItem"
                                    autoExclusive: true
                                    symbol: "outline-solid"
                                    text: qsTr("Solid outline")
                                    checkable: true
                                    checked: editor.shapeOutline && editor.shapeLineStyle === 0
                                    onTriggered: {
                                        editor.shapeLineStyle = 0;
                                        editor.shapeOutline = true;
                                    }
                                }
                                PaintMenuItem {
                                    objectName: "dashedOutlineItem"
                                    autoExclusive: true
                                    symbol: "outline-dash"
                                    text: qsTr("Dashed outline")
                                    checkable: true
                                    checked: editor.shapeOutline && editor.shapeLineStyle === 1
                                    onTriggered: {
                                        editor.shapeLineStyle = 1;
                                        editor.shapeOutline = true;
                                    }
                                }
                                PaintMenuItem {
                                    objectName: "dottedOutlineItem"
                                    autoExclusive: true
                                    symbol: "outline-dot"
                                    text: qsTr("Dotted outline")
                                    checkable: true
                                    checked: editor.shapeOutline && editor.shapeLineStyle === 2
                                    onTriggered: {
                                        editor.shapeLineStyle = 2;
                                        editor.shapeOutline = true;
                                    }
                                }
                                PaintMenuItem {
                                    objectName: "dashDotOutlineItem"
                                    autoExclusive: true
                                    symbol: "outline-dash-dot"
                                    text: qsTr("Dash-dot outline")
                                    checkable: true
                                    checked: editor.shapeOutline && editor.shapeLineStyle === 3
                                    onTriggered: {
                                        editor.shapeLineStyle = 3;
                                        editor.shapeOutline = true;
                                    }
                                }
                                PaintMenuItem {
                                    objectName: "dashDotDotOutlineItem"
                                    autoExclusive: true
                                    symbol: "outline-dash-dot-dot"
                                    text: qsTr("Dash-dot-dot outline")
                                    checkable: true
                                    checked: editor.shapeOutline && editor.shapeLineStyle === 4
                                    onTriggered: {
                                        editor.shapeLineStyle = 4;
                                        editor.shapeOutline = true;
                                    }
                                }
                            }
                        }
                        IconButton {
                            objectName: "shapeFillButton"
                            flat: true
                            symbol: editor.shapeFill ? "fill-solid" : "fill-none"
                            text: "⌄"
                            display: AbstractButton.TextBesideIcon
                            implicitWidth: 48
                            implicitHeight: 32
                            enabled: !editor.textActive && !editor.busy
                            Accessible.name: editor.shapeFill ? qsTr("Shape fill: solid") : qsTr("Shape fill: none")
                            ToolTip.text: Accessible.name
                            onClicked: fillMenu.open()
                            PaintMenu {
                                id: fillMenu
                                objectName: "shapeFillMenu"
                                y: parent.height
                                PaintMenuItem {
                                    objectName: "noFillItem"
                                    autoExclusive: true
                                    symbol: "fill-none"
                                    text: qsTr("No fill")
                                    checkable: true
                                    checked: !editor.shapeFill
                                    onTriggered: editor.shapeFill = false
                                }
                                PaintMenuItem {
                                    objectName: "solidFillItem"
                                    autoExclusive: true
                                    symbol: "fill-solid"
                                    text: qsTr("Solid fill")
                                    checkable: true
                                    checked: editor.shapeFill
                                    onTriggered: editor.shapeFill = true
                                }
                            }
                        }
                    }
                }
                Label {
                    text: qsTr("Shapes")
                    font.pointSize: window.font.pointSize * 0.9
                    color: Theme.secondaryText
                    Layout.alignment: Qt.AlignHCenter
                }
            }
            ToolSeparator {
                Layout.fillHeight: true
            }
            ColumnLayout {
                spacing: 2
                ColorSwatch {
                    objectName: "primaryButton"
                    implicitWidth: 32
                    implicitHeight: 32
                    diameter: 26
                    swatchColor: editor.primary
                    checked: !editor.editingSecondary
                    checkable: true
                    autoExclusive: true
                    enabled: !editor.busy
                    text: qsTr("Choose drawing color")
                    onClicked: editor.editingSecondary = false
                }
                ColorSwatch {
                    objectName: "secondaryButton"
                    implicitWidth: 32
                    implicitHeight: 32
                    diameter: 24
                    swatchColor: editor.secondary
                    checked: editor.editingSecondary
                    checkable: true
                    autoExclusive: true
                    enabled: !editor.busy
                    text: qsTr("Choose background and fill color")
                    onClicked: editor.editingSecondary = true
                }
            }
            ColumnLayout {
                Layout.alignment: Qt.AlignBottom
                GridLayout {
                    columns: 10
                    rowSpacing: 0
                    columnSpacing: 0
                    Repeater {
                        model: ["#000000", "#6b7280", "#8b4513", "#e53935", "#ff8c00", "#ffd600", "#2e9b46", "#00a6a6", "#1976d2", "#7b1fa2", "#ffffff", "#d1d5db", "#d7a47b", "#ff9aa2", "#ffc777", "#fff59d", "#a5d6a7", "#80deea", "#90caf9", "#ce93d8"]
                        delegate: ColorSwatch {
                            objectName: "colorSwatch"
                            required property string modelData
                            swatchColor: modelData
                            checked: editor.selectedColor.toString() === modelData
                            onClicked: editor.selectedColor = modelData
                        }
                    }
                }
                RowLayout {
                    spacing: 0
                    Repeater {
                        model: 10
                        delegate: ColorSwatch {
                            id: toolbarSlot
                            objectName: "customToolbarSwatch"
                            required property int index
                            empty: customPalette.toolbarColors[index] === ""
                            swatchColor: empty ? "transparent" : customPalette.toolbarColors[index]
                            checked: !empty && editor.selectedColor.toString() === swatchColor.toString()
                            text: empty ? qsTr("Empty custom slot %1 · edit colors").arg(index + 1) : qsTr("Custom color %1").arg(swatchColor.toString())
                            onClicked: {
                                if (empty)
                                    colorDialog.begin(editor.selectedColor, editor.editingSecondary ? "secondary" : "primary");
                                else
                                    editor.selectedColor = swatchColor;
                            }
                            function replaceColor() {
                                colorDialog.begin(empty ? editor.selectedColor : swatchColor, editor.editingSecondary ? "secondary" : "primary");
                                if (!empty)
                                    colorDialog.replacementSlot = index;
                            }
                            TapHandler {
                                acceptedButtons: Qt.RightButton
                                onTapped: slotMenu.open()
                            }
                            Keys.onPressed: function (event) {
                                if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
                                    slotMenu.open();
                                    event.accepted = true;
                                }
                            }
                            PaintMenu {
                                id: slotMenu
                                y: parent.height
                                PaintMenuItem {
                                    symbol: "palette"
                                    text: toolbarSlot.empty ? qsTr("Set color…") : qsTr("Replace color…")
                                    onTriggered: toolbarSlot.replaceColor()
                                }
                            }
                        }
                    }
                }
                Label {
                    text: qsTr("Colors")
                    font.pointSize: window.font.pointSize * 0.9
                    color: Theme.secondaryText
                    Layout.alignment: Qt.AlignHCenter
                }
            }
            Item {
                Layout.preferredWidth: 40
                Layout.preferredHeight: 72
                Layout.alignment: Qt.AlignTop
                IconButton {
                    id: editColorsOption
                    objectName: "editColorsButton"
                    background: GlassSurface {
                        backdropLayers: [window.background, canvas]
                        radius: width / 2
                        selectedSurface: editColorsOption.down || editColorsOption.hovered
                        visible: selectedSurface || editColorsOption.visualFocus
                        color: editColorsOption.down ? Theme.pressed : editColorsOption.hovered ? Theme.hover : "transparent"
                        border.width: editColorsOption.visualFocus ? 2 : 0
                        border.color: Theme.accent
                    }
                    flat: true
                    width: 28
                    height: 28
                    x: 6
                    y: 10
                    icon.width: 26
                    icon.height: 26
                    padding: 1
                    symbol: "palette"
                    icon.color: "transparent"
                    text: qsTr("Edit colors")
                    onClicked: colorDialog.begin(editor.selectedColor, editor.editingSecondary ? "secondary" : "primary")
                }
                IconButton {
                    id: transparencyOption
                    objectName: "transparentBackgroundButton"
                    background: GlassSurface {
                        backdropLayers: [window.background, canvas]
                        anchors.centerIn: parent
                        width: 28
                        height: 28
                        radius: 14
                        selectedSurface: transparencyOption.highlighted || transparencyOption.down || transparencyOption.hovered
                        visible: selectedSurface || transparencyOption.visualFocus
                        color: transparencyOption.down ? Theme.pressed : transparencyOption.hovered ? Theme.hover : "transparent"
                        border.width: transparencyOption.visualFocus ? 2 : transparencyOption.highlighted || transparencyOption.hovered ? 1 : 0
                        border.color: Theme.accent
                    }
                    width: 28
                    height: 28
                    x: 6
                    y: 40
                    padding: 3
                    icon.width: 22
                    icon.height: 22
                    flat: true
                    symbol: "transparent"
                    icon.color: "transparent"
                    text: qsTr("Transparent background color")
                    highlighted: editor.secondary.a === 0
                    enabled: !editor.busy
                    onClicked: {
                        editor.editingSecondary = true;
                        editor.selectedColor = "transparent";
                    }
                }
            }
            Rectangle {
                objectName: "layersRibbonDivider"
                Layout.preferredWidth: 1
                Layout.preferredHeight: 80
                Layout.leftMargin: 4
                Layout.rightMargin: 4
                color: Theme.divider
            }
            ColumnLayout {
                Layout.alignment: Qt.AlignBottom
                spacing: 0
                IconButton {
                    Layout.preferredWidth: 48
                    Layout.preferredHeight: 56
                    icon.width: 30
                    icon.height: 30
                    objectName: "layersButton"
                    flat: true
                    symbol: "layers"
                    text: qsTr("Layers")
                    checkable: true
                    checked: window.layersVisible
                    enabled: window.layersVisible || editor.canEditLayers
                    onClicked: window.toggleLayers()
                }
                Label {
                    objectName: "layersCaption"
                    text: qsTr("Layers")
                    font.pointSize: window.font.pointSize * 0.9
                    color: Theme.secondaryText
                    Layout.topMargin: 4
                    Layout.alignment: Qt.AlignHCenter
                }
            }
            Item {
                Layout.fillWidth: true
            }
        }
    }
    LayersPanel {
        id: layersPanel
        objectName: "layersPanel"
        editor: window.editorController
        visible: window.layersVisible
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.margins: 4
        width: 200
        z: 5
    }
    ImageRuler {
        objectName: "horizontalRuler"
        viewport: canvas
        imageLength: editor.imageSize.width
        visible: window.rulersVisible
        x: canvas.x
        width: canvas.width
        height: 28
    }
    ImageRuler {
        objectName: "verticalRuler"
        viewport: canvas
        imageLength: editor.imageSize.height
        vertical: true
        visible: window.rulersVisible
        y: canvas.y
        height: canvas.height
        width: 28
    }
    CanvasItem {
        id: canvas
        objectName: "canvas"
        fitLeftInset: floatingControls.width > 0 ? floatingControls.x - canvas.x + floatingControls.width : 0
        anchors.fill: parent
        anchors.leftMargin: window.rulersVisible ? 28 : 0
        anchors.topMargin: window.rulersVisible ? 28 : 0
        anchors.rightMargin: window.layersVisible ? layersPanel.width + 8 : 0
        editor: window.editorController
        enabled: !window.editorController.loading || window.editorController.filling
        focus: true
        Accessible.name: qsTr("Drawing canvas")
        Accessible.role: Accessible.Canvas
        InlineText {
            id: textOverlay
            editor: window.editorController
            canvas: window.canvasController
        }
        ResizeHandles {
            anchors.fill: parent
            editor: window.editorController
            canvas: window.canvasController
            z: 2
        }
    }
    Rectangle {
        visible: window.navigatorVisible
        anchors.right: canvas.right
        anchors.bottom: canvas.bottom
        anchors.margins: 12
        width: 200
        height: 146
        color: Theme.panel
        border.color: Theme.divider
        radius: Theme.surfaceRadius
        z: 3
        Label {
            text: qsTr("Navigator")
            x: 8
            y: 4
            color: Theme.text
        }
        Navigator {
            objectName: "navigator"
            anchors.fill: parent
            anchors.margins: 8
            anchors.topMargin: 26
            canvas: window.canvasController
            Accessible.name: qsTr("Navigator: click, drag or use arrow keys to pan")
            Accessible.role: Accessible.Canvas
        }
    }
    Rectangle {
        id: updateNotice
        property bool dismissed: false
        visible: updateService.available && !updateService.skipped && !dismissed
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        width: Math.min(380, parent.width - 24)
        height: noticeContent.implicitHeight + 24
        radius: Theme.surfaceRadius
        color: Theme.panel
        border.color: Theme.accent
        z: 4
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: wheel => wheel.accepted = true
        }
        ColumnLayout {
            id: noticeContent
            anchors.fill: parent
            anchors.margins: 12
            Label {
                text: qsTr("OpenPaint %1 is available").arg(updateService.latestVersion)
                textFormat: Text.PlainText
                color: Theme.text
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                Accessible.role: Accessible.StaticText
            }
            RowLayout {
                PaintButton {
                    text: qsTr("Details")
                    onClicked: {
                        updateNotice.dismissed = true;
                        updatesDialog.open();
                    }
                }
                PaintButton {
                    text: qsTr("Dismiss")
                    onClicked: updateNotice.dismissed = true
                }
            }
        }
    }
    Column {
        id: floatingControls
        objectName: "floatingToolControls"
        anchors.left: canvas.left
        anchors.top: canvas.top
        anchors.leftMargin: 12
        anchors.topMargin: 24
        spacing: 8
        z: 2
        enabled: !editor.busy
        property real panelHeight: Math.max(120, Math.min(280, (parent.height - 64) / 2))
        ToolSlider {
            id: sizeControl
            visible: editor.tool === Editor.Pencil || editor.tool === Editor.Brush || editor.tool === Editor.Eraser || editor.tool === Editor.Shape
            height: parent.panelHeight
            label: qsTr("Size")
            symbol: "stroke-size"
            controlName: "strokeSize"
            minimum: 1
            maximum: 128
            value: editor.brushSize
            suffix: qsTr(" px")
            onAdjusted: value => editor.brushSize = value
        }
        ToolSlider {
            id: opacityControl
            visible: editor.tool === Editor.Brush || editor.tool === Editor.Pencil || editor.tool === Editor.Fill || editor.tool === Editor.Shape || editor.tool === Editor.Gradient
            height: parent.panelHeight
            label: qsTr("Opacity")
            symbol: "opacity"
            controlName: "brushOpacity"
            minimum: 0
            maximum: 100
            value: editor.opacity
            suffix: "%"
            onAdjusted: value => editor.opacity = value
        }
    }
    Item {
        objectName: "toolAdjustmentPreview"
        // View-only overlay: never consumes pointer input or changes document pixels.
        // Child anchors must also use this parent's exact fractional center.
        anchors.alignWhenCentered: false
        readonly property real leftEdge: Math.max(0, canvas.origin.x)
        readonly property real topEdge: Math.max(0, canvas.origin.y)
        x: canvas.x + leftEdge
        y: canvas.y + topEdge
        width: Math.max(0, Math.min(canvas.width, canvas.origin.x + editor.imageSize.width * canvas.zoom) - leftEdge)
        height: Math.max(0, Math.min(canvas.height, canvas.origin.y + editor.imageSize.height * canvas.zoom) - topEdge)
        clip: true
        z: 1
        visible: !editor.busy && (sizeControl.previewActive || opacityControl.previewActive)
        Rectangle {
            objectName: "toolPreviewCircle"
            visible: editor.tool !== Editor.Eraser
            anchors.centerIn: parent
            anchors.alignWhenCentered: false
            width: editor.brushSize * canvas.zoom
            height: width
            radius: width / 2
            color: editor.primary
            opacity: editor.opacity / 100
        }
        Rectangle {
            visible: editor.tool !== Editor.Eraser
            anchors.centerIn: parent
            anchors.alignWhenCentered: false
            width: editor.brushSize * canvas.zoom + 2
            height: width
            radius: width / 2
            color: "transparent"
            border.width: 1
            border.color: Theme.text
            opacity: 0.5
        }
        Item {
            id: eraserOutline
            objectName: "eraserAdjustmentOutline"
            visible: editor.tool === Editor.Eraser
            anchors.centerIn: parent
            anchors.alignWhenCentered: false
            width: editor.brushSize * canvas.zoom
            height: width
            readonly property bool square: editor.eraserSquare
            readonly property bool outlineClipped: square ? width > Math.max(parent.width, parent.height) + 4 : width > Math.hypot(parent.width, parent.height) + 4
            // Rectangle borders are inset; expand by their stroke width so the
            // center of each outline follows the exact eraser footprint.
            Rectangle {
                anchors.centerIn: parent
                anchors.alignWhenCentered: false
                width: parent.width + 3
                height: parent.height + 3
                radius: eraserOutline.square ? 0 : width / 2
                color: "transparent"
                border.width: 3
                border.color: "white"
            }
            Rectangle {
                anchors.centerIn: parent
                anchors.alignWhenCentered: false
                width: parent.width + 1
                height: parent.height + 1
                radius: eraserOutline.square ? 0 : width / 2
                color: "transparent"
                border.width: 1
                border.color: "black"
            }
        }
        Item {
            objectName: "eraserPreviewCenterMarker"
            anchors.centerIn: parent
            anchors.alignWhenCentered: false
            width: 8
            height: 8
            visible: eraserOutline.visible && eraserOutline.outlineClipped
            Repeater {
                model: [0, 90]
                Rectangle {
                    required property int modelData
                    anchors.centerIn: parent
                    anchors.alignWhenCentered: false
                    width: 11
                    height: 3
                    rotation: modelData
                    color: "white"
                    Rectangle {
                        anchors.centerIn: parent
                        anchors.alignWhenCentered: false
                        width: 9
                        height: 1
                        color: "black"
                    }
                }
            }
        }
    }
    footer: ToolBar {
        height: 36
        background: GlassSurface {
            backdropSource: null
            raisedSurface: false
            baseTintPower: 3
            radius: 0
            bottomLeftRadius: window.clientRadius
            bottomRightRadius: window.clientRadius
            border.width: 0
        }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 12
            spacing: 12
            Label {
                text: Math.floor(canvas.cursorPosition.x) + ", " + Math.floor(canvas.cursorPosition.y) + " px"
                color: Theme.secondaryText
                Layout.preferredWidth: 115
            }
            Label {
                text: editor.imageSize.width + " × " + editor.imageSize.height + " px"
                color: Theme.secondaryText
            }
            Label {
                text: editor.tool === Editor.Zoom ? qsTr("Drag a region to zoom · Escape cancels") : editor.floatingActive ? qsTr("Drag to move · Enter applies · Escape cancels") : editor.textActive ? qsTr("Click outside text to apply · Escape cancels") : editor.previewActive ? ((editor.shapeKind === 15 || editor.shapeKind === 19) ? qsTr("Add points · Backspace removes · Enter applies") : qsTr("Enter to apply · Escape to cancel")) : editor.transforming ? qsTr("Transforming image…") : editor.clipboardBusy ? qsTr("Processing clipboard…") : editor.filling ? qsTr("Filling…") : editor.exporting ? qsTr("Exporting copy…") : editor.busy ? (editor.loading ? qsTr("Opening image…") : qsTr("Saving PNG…")) : qsTr("Right-drag or Space+drag to pan")
                color: Theme.secondaryText
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                elide: Text.ElideRight
            }
            PaintButton {
                flat: Appearance.effectiveGlassEnabled
                objectName: "selectionOptionsButton"
                text: qsTr("Options")
                visible: editor.floatingActive
                onClicked: editor.floatingActive ? selectionOptions.open() : shapeOptions.open()
            }
            PaintButton {
                flat: Appearance.effectiveGlassEnabled
                objectName: "applySelectionButton"
                text: qsTr("Apply")
                visible: editor.floatingActive
                onClicked: {
                    editor.commitPreview();
                }
            }
            PaintButton {
                flat: Appearance.effectiveGlassEnabled
                text: qsTr("Cancel")
                visible: editor.floatingActive || editor.textActive
                onClicked: editor.cancel()
            }
            BusyIndicator {
                running: editor.busy
                visible: editor.busy
                implicitWidth: 24
                implicitHeight: 24
            }
            PaintButton {
                text: qsTr("Cancel")
                visible: editor.busy
                onClicked: editor.cancelIo()
            }
            IconButton {
                flat: Appearance.effectiveGlassEnabled
                symbol: "fit"
                shortcutLabel: "Ctrl+0"
                action: fitAction
            }
            PaintButton {
                id: zoomPresetButton
                objectName: "zoomPercentage"
                text: Math.round(canvas.zoom * 100) + "% ⌄"
                Layout.preferredWidth: 80
                Layout.preferredHeight: 28
                flat: true
                Accessible.name: qsTr("Zoom %1%, choose preset").arg(Math.round(canvas.zoom * 100))
                onClicked: zoomPresetMenu.open()
                PaintMenu {
                    id: zoomPresetMenu
                    objectName: "zoomPresetMenu"
                    y: -height
                    implicitWidth: 144
                    Instantiator {
                        model: [25, 50, 100, 200, 400, 800, 1600]
                        delegate: PaintMenuItem {
                            required property int modelData
                            objectName: "zoomPreset" + modelData
                            text: modelData + "%"
                            checkable: true
                            checked: Math.abs(canvas.zoom * 100 - modelData) < 0.001
                            onTriggered: canvas.zoomBy(modelData / (100 * canvas.zoom))
                        }
                        onObjectAdded: (index, object) => zoomPresetMenu.insertItem(index, object)
                        onObjectRemoved: (index, object) => zoomPresetMenu.removeItem(object)
                    }
                }
            }
            IconButton {
                flat: Appearance.effectiveGlassEnabled
                symbol: "zoom-out"
                shortcutLabel: "Ctrl+-"
                action: zoomOutAction
                Accessible.name: qsTr("Zoom out")
            }
            Slider {
                id: zoomSlider
                objectName: "zoomSlider"
                Layout.preferredWidth: 120
                Layout.preferredHeight: 28
                // Logarithmic travel keeps low zoom levels easy to reach.
                from: Math.log2(0.01)
                to: Math.log2(32)
                stepSize: 0.05
                value: Math.log2(canvas.zoom)
                Accessible.name: qsTr("Zoom %1%").arg(Math.round(canvas.zoom * 100))
                Accessible.description: qsTr("Adjust zoom from 1% to 3200%")
                onMoved: canvas.zoomBy(Math.pow(2, value) / canvas.zoom)
                ToolTip.visible: hovered || pressed
                ToolTip.text: Math.round(canvas.zoom * 100) + "%"
                background: Rectangle {
                    x: zoomSlider.leftPadding
                    y: (zoomSlider.height - height) / 2
                    width: zoomSlider.availableWidth
                    height: 4
                    radius: 2
                    color: Theme.divider
                    Rectangle {
                        width: zoomSlider.position * parent.width
                        height: parent.height
                        radius: 2
                        color: Theme.sliderAccent
                    }
                }
                handle: Rectangle {
                    x: zoomSlider.leftPadding + zoomSlider.visualPosition * (zoomSlider.availableWidth - width)
                    y: (zoomSlider.height - height) / 2
                    width: 16
                    height: 16
                    radius: 8
                    color: Theme.sliderAccent
                    border.width: zoomSlider.visualFocus ? 3 : 2
                    border.color: zoomSlider.visualFocus ? Theme.text : Theme.panel
                }
            }
            IconButton {
                flat: Appearance.effectiveGlassEnabled
                symbol: "zoom-in"
                shortcutLabel: "Ctrl++"
                action: zoomInAction
                Accessible.name: qsTr("Zoom in")
            }
        }
    }
    FileDialog {
        id: openDialog
        objectName: "openDialog"
        title: qsTr("Open image")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Images and projects (*.ora *.png *.jpg *.jpeg *.bmp *.webp *.tif *.tiff *.ico *.svg)"), qsTr("OpenRaster projects (*.ora)"), qsTr("PNG images (*.png)"), qsTr("JPEG images (*.jpg *.jpeg)"), qsTr("BMP images (*.bmp)"), qsTr("WebP images (*.webp)"), qsTr("TIFF images (*.tif *.tiff)"), qsTr("Icons (*.ico)"), qsTr("SVG raster import (*.svg)"), qsTr("All files (*)")]
        onAccepted: editor.openFile(selectedFile)
    }
    FileDialog {
        id: exportDialog
        objectName: "exportFileDialog"
        title: qsTr("Export copy (.%1)").arg(exportOptions.suffix)
        fileMode: FileDialog.SaveFile
        // Keep the exact portal grant; the selected format also accepts no extension.
        defaultSuffix: ""
        nameFilters: [exportOptions.fileFilter]
        onAccepted: editor.exportFile(selectedFile, exportOptions.formatIndex, exportOptions.quality, exportOptions.lossless, exportOptions.flatten, exportOptions.backgroundColor)
    }
    FileDialog {
        id: saveAsFileDialog
        objectName: "saveAsFileDialog"
        title: qsTr("Save drawing (.%1)").arg(exportOptions.suffix)
        fileMode: FileDialog.SaveFile
        defaultSuffix: ""
        nameFilters: [exportOptions.fileFilter]
        onAccepted: editor.saveFile(selectedFile, exportOptions.formatIndex)
    }
    FileDialog {
        id: saveDialog
        objectName: "saveDialog"
        title: editor.needsProject ? qsTr("Save project (.ora)") : qsTr("Save drawing")
        fileMode: FileDialog.SaveFile
        // Appending a suffix after portal selection writes outside its file grant.
        defaultSuffix: ""
        nameFilters: editor.needsProject ? [qsTr("OpenRaster projects (*.ora)")] : [qsTr("PNG images (*.png)"), qsTr("OpenRaster projects (*.ora)")]
        onAccepted: editor.saveFile(selectedFile, editor.needsProject || selectedNameFilter.index === 1 ? 5 : 0)
        onRejected: window.pendingAction = ""
    }
    PaintDialog {
        id: errorDialog
        objectName: "errorDialog"
        title: qsTr("File operation failed")
        anchors.centerIn: parent
        width: Math.min(window.width - 64, 480)
        modal: true
        standardButtons: Dialog.Ok
        Label {
            width: parent.width
            text: editor.error
            wrapMode: Text.WordWrap
            color: Theme.text
        }
    }
    ColorEditor {
        id: colorDialog
        paletteStore: customPalette
        onColorChosen: function (chosen) {
            customPalette.remember(chosen, replacementSlot);
            if (colorTarget === "primary")
                editor.primary = chosen;
            else if (colorTarget === "textBorder")
                editor.textBorderColor = chosen;
            else
                editor.secondary = chosen;
        }
    }

    PaintDialog {
        id: closeDialog
        title: qsTr("Save changes?")
        objectName: "unsavedDialog"
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Save | Dialog.Discard | Dialog.Cancel
        onAccepted: window.saveDrawing()
        onDiscarded: window.performPending()
        onRejected: window.pendingAction = ""
        Label {
            text: qsTr("Save your changes before continuing?")
            color: Theme.text
        }
    }
    PaintDialog {
        id: aboutDialog
        objectName: "aboutDialog"
        anchors.centerIn: parent
        width: Math.min(window.width - 64, 520)
        title: qsTr("About OpenPaint")
        modal: true
        standardButtons: Dialog.Ok
        closePolicy: Popup.CloseOnEscape
        property string browserError: ""
        onOpened: browserError = ""
        contentItem: ColumnLayout {
            spacing: 12
            Label {
                objectName: "aboutVersion"
                text: qsTr("OpenPaint %1").arg(AppInfo.version)
                font.bold: true
                font.pixelSize: 22
                color: Theme.text
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
            Label {
                text: qsTr("Open-source painting for Linux and macOS.\nDrawing tools, raster layers and editable OpenRaster projects.")
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.text
            }
            Label {
                objectName: "aboutDeveloper"
                text: qsTr("Developed and designed by Afshin Kashani, PhD, P.Eng")
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.text
            }
            PaintButton {
                objectName: "aboutWebsite"
                text: qsTr("Website")
                Layout.fillWidth: true
                onClicked: if (!AppInfo.openWebsite())
                    aboutDialog.browserError = qsTr("Open https://afshinki.github.io/openpaint/ in your browser.")
            }
            PaintButton {
                objectName: "aboutContact"
                text: qsTr("Contact / report an issue")
                Layout.fillWidth: true
                onClicked: if (!AppInfo.openContact())
                    aboutDialog.browserError = qsTr("Open https://github.com/AfshinKI/openpaint/issues in your browser.")
            }
            Label {
                text: qsTr("Links open in your browser. GitHub issues are public; do not include private artwork or personal information.")
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.secondaryText
            }
            Label {
                text: aboutDialog.browserError
                visible: text.length > 0
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.text
            }
            Label {
                text: qsTr("GPL-3.0-or-later. Independent of Microsoft.")
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.secondaryText
            }
        }
    }
}
