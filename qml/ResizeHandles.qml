// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import OpenPaint

Item {
    id: handles
    required property Editor editor
    required property CanvasItem canvas
    readonly property bool canvasMode: editor.resizeBounds.width <= 0 && !editor.previewActive && !editor.hasSelection
    readonly property rect activeBounds: canvasMode ? Qt.rect(0, 0, editor.imageSize.width, editor.imageSize.height) : editor.resizeBounds
    property bool dragging: false
    property rect initialBounds
    property rect draftBounds
    property point pressPoint
    property int activeCorner: 0
    readonly property rect bounds: dragging ? draftBounds : activeBounds
    visible: bounds.width > 0 && bounds.height > 0 && !editor.busy
    function corner(rect, index) {
        if (index >= 4)
            return [Qt.point(rect.x, rect.y + rect.height / 2), Qt.point(rect.x + rect.width, rect.y + rect.height / 2), Qt.point(rect.x + rect.width / 2, rect.y), Qt.point(rect.x + rect.width / 2, rect.y + rect.height)][index - 4];
        return Qt.point(rect.x + (index % 2 ? rect.width : 0), rect.y + (index >= 2 ? rect.height : 0));
    }
    function adjust(point) {
        if (activeCorner >= 4) {
            const b = initialBounds;
            const horizontal = activeCorner < 6;
            const leading = activeCorner === 4 || activeCorner === 6;
            const fixed = horizontal ? (leading ? b.x + b.width : b.x) : (leading ? b.y + b.height : b.y);
            const coordinate = horizontal ? point.x : point.y;
            const edge = Math.round(Math.max(leading ? fixed - handles.editor.maxImageDimension : fixed + 1, Math.min(leading ? fixed - 1 : fixed + handles.editor.maxImageDimension, coordinate)));
            draftBounds = horizontal ? Qt.rect(leading ? edge : fixed, b.y, Math.abs(edge - fixed), b.height) : Qt.rect(b.x, leading ? edge : fixed, b.width, Math.abs(edge - fixed));
            return;
        }
        const opposite = corner(initialBounds, 3 - activeCorner);
        const left = activeCorner % 2 === 0;
        const top = activeCorner < 2;
        const x = Math.round(Math.max(left ? (canvasMode ? opposite.x - handles.editor.maxImageDimension : 0) : opposite.x + 1, Math.min(left ? opposite.x - 1 : (canvasMode ? opposite.x + handles.editor.maxImageDimension : editor.imageSize.width), point.x)));
        const y = Math.round(Math.max(top ? (canvasMode ? opposite.y - handles.editor.maxImageDimension : 0) : opposite.y + 1, Math.min(top ? opposite.y - 1 : (canvasMode ? opposite.y + handles.editor.maxImageDimension : editor.imageSize.height), point.y)));
        draftBounds = Qt.rect(left ? x : opposite.x, top ? y : opposite.y, Math.abs(x - opposite.x), Math.abs(y - opposite.y));
    }
    function apply() {
        const result = draftBounds;
        dragging = false;
        if (canvasMode)
            editor.resizeCanvas(Math.round(result.x), Math.round(result.y), Math.round(result.width), Math.round(result.height));
        else
            editor.resizeActiveBounds(Math.round(result.x), Math.round(result.y), Math.round(result.width), Math.round(result.height));
    }
    Connections {
        target: handles.canvas
        function onViewportChanged() {
            handles.dragging = false;
        }
    }
    Connections {
        target: handles.editor
        function onChanged() {
            handles.dragging = false;
        }
    }
    Rectangle {
        x: handles.canvas.origin.x + handles.bounds.x * handles.canvas.zoom
        y: handles.canvas.origin.y + handles.bounds.y * handles.canvas.zoom
        width: handles.bounds.width * handles.canvas.zoom
        height: handles.bounds.height * handles.canvas.zoom
        color: "transparent"
        border.width: 1
        border.color: Theme.accent
        visible: handles.dragging
    }
    Repeater {
        model: handles.editor.textReady ? 4 : 0
        delegate: MouseArea {
            id: frameEdge
            required property int index
            readonly property bool horizontal: index < 2
            readonly property rect box: Qt.rect(handles.canvas.origin.x + handles.bounds.x * handles.canvas.zoom, handles.canvas.origin.y + handles.bounds.y * handles.canvas.zoom, handles.bounds.width * handles.canvas.zoom, handles.bounds.height * handles.canvas.zoom)
            x: box.x + (index === 3 ? box.width : 0) - (horizontal ? 0 : 3)
            y: box.y + (index === 1 ? box.height : 0) - (horizontal ? 3 : 0)
            width: horizontal ? box.width : 6
            height: horizontal ? 6 : box.height
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            acceptedButtons: Qt.LeftButton
            preventStealing: true
            property point pressPoint
            property rect originalBounds
            property bool moved: false
            onPressed: mouse => {
                moved = false;
                pressPoint = mapToItem(handles.canvas, mouse.x, mouse.y);
                originalBounds = handles.activeBounds;
            }
            function move(mouse) {
                const point = mapToItem(handles.canvas, mouse.x, mouse.y);
                if (!moved && point.x === pressPoint.x && point.y === pressPoint.y)
                    return;
                moved = true;
                handles.editor.moveActiveBounds(Math.round(originalBounds.x + (point.x - pressPoint.x) / handles.canvas.zoom), Math.round(originalBounds.y + (point.y - pressPoint.y) / handles.canvas.zoom), mouse.modifiers & Qt.ControlModifier ? 0 : 6 / handles.canvas.zoom);
            }
            onPositionChanged: mouse => {
                if (pressed)
                    move(mouse);
            }
            onReleased: mouse => {
                move(mouse);
                handles.editor.clearGuides();
            }
            onCanceled: handles.editor.clearGuides()
        }
    }
    Rectangle {
        id: moveGrip
        objectName: "movePreviewHandle"
        visible: !handles.canvasMode
        x: Math.max(0, Math.min(handles.width - width, handles.canvas.origin.x + (handles.bounds.x + handles.bounds.width / 2) * handles.canvas.zoom - width / 2))
        y: Math.max(0, handles.canvas.origin.y + handles.bounds.y * handles.canvas.zoom - height - 10)
        width: 36
        height: 20
        radius: 3
        color: Theme.panel
        border.color: activeFocus ? Theme.accent : Theme.secondaryText
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Move selection, shape or text")
        property point startPoint
        property rect startBounds
        Keys.onEscapePressed: {
            handles.editor.cancel();
            handles.canvas.forceActiveFocus();
        }
        Keys.onPressed: event => {
            let dx = 0, dy = 0;
            if (event.key === Qt.Key_Left)
                dx = -1;
            else if (event.key === Qt.Key_Right)
                dx = 1;
            else if (event.key === Qt.Key_Up)
                dy = -1;
            else if (event.key === Qt.Key_Down)
                dy = 1;
            else
                return;
            const step = event.modifiers & Qt.ShiftModifier ? 10 : 1;
            handles.editor.moveActiveBounds(Math.round(handles.bounds.x + dx * step), Math.round(handles.bounds.y + dy * step), 0);
            event.accepted = true;
        }
        Label {
            anchors.centerIn: parent
            text: "↔"
            color: Theme.text
        }
        MouseArea {
            id: moveArea
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            preventStealing: true
            onPressed: mouse => {
                moveGrip.forceActiveFocus();
                moveGrip.startPoint = mapToItem(handles.canvas, mouse.x, mouse.y);
                moveGrip.startBounds = handles.activeBounds;
            }
            function move(mouse) {
                const point = mapToItem(handles.canvas, mouse.x, mouse.y);
                handles.editor.moveActiveBounds(Math.round(moveGrip.startBounds.x + (point.x - moveGrip.startPoint.x) / handles.canvas.zoom), Math.round(moveGrip.startBounds.y + (point.y - moveGrip.startPoint.y) / handles.canvas.zoom), mouse.modifiers & Qt.ControlModifier ? 0 : 6 / handles.canvas.zoom);
            }
            onPositionChanged: mouse => {
                if (pressed)
                    move(mouse);
            }
            onReleased: mouse => {
                move(mouse);
                handles.editor.clearGuides();
            }
            onCanceled: handles.editor.clearGuides()
        }
        ToolTip.visible: activeFocus || moveArea.containsMouse
        ToolTip.text: qsTr("Drag to move · Ctrl bypasses smart guides · arrow keys nudge")
    }
    Rectangle {
        id: rotateGrip
        objectName: "rotateShapeHandle"
        visible: handles.editor.shapeActive || (handles.editor.hasSelection && !handles.editor.textActive && (handles.editor.floatingActive || handles.editor.tool === Editor.Select))
        x: Math.max(0, Math.min(handles.width - width, handles.canvas.origin.x + (handles.bounds.x + handles.bounds.width / 2) * handles.canvas.zoom - width / 2))
        y: Math.max(0, Math.min(handles.height - height, handles.canvas.origin.y + (handles.bounds.y + handles.bounds.height) * handles.canvas.zoom + 10))
        width: 36
        height: 24
        radius: 3
        color: Theme.panel
        border.color: activeFocus ? Theme.accent : Theme.secondaryText
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: handles.editor.shapeActive ? qsTr("Rotate shape") : qsTr("Rotate selection")
        readonly property real rotationDegrees: handles.editor.shapeActive ? handles.editor.shapeRotation : handles.editor.selectionRotation
        function setDegrees(degrees) {
            if (handles.editor.shapeActive)
                handles.editor.shapeRotation = degrees;
            else
                handles.editor.selectionRotation = degrees;
        }
        property point pivot
        property real startPointerAngle: 0
        property real startRotation: 0
        function angle(point) {
            return Math.atan2(point.y - pivot.y, point.x - pivot.x) * 180 / Math.PI;
        }
        Keys.onEscapePressed: {
            handles.editor.cancel();
            handles.canvas.forceActiveFocus();
        }
        Keys.onReturnPressed: handles.editor.finish()
        Keys.onEnterPressed: handles.editor.finish()
        Keys.onPressed: event => {
            if (event.key !== Qt.Key_Left && event.key !== Qt.Key_Right)
                return;
            const step = event.modifiers & Qt.ShiftModifier ? 15 : 1;
            setDegrees(rotationDegrees + (event.key === Qt.Key_Left ? -step : step));
            event.accepted = true;
        }
        Label {
            anchors.centerIn: parent
            text: "↻"
            color: Theme.text
            font.pixelSize: 20
        }
        MouseArea {
            id: rotateArea
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            preventStealing: true
            onPressed: mouse => {
                rotateGrip.forceActiveFocus();
                const bounds = handles.activeBounds;
                rotateGrip.pivot = Qt.point(handles.canvas.origin.x + (bounds.x + bounds.width / 2) * handles.canvas.zoom, handles.canvas.origin.y + (bounds.y + bounds.height / 2) * handles.canvas.zoom);
                rotateGrip.startRotation = rotateGrip.rotationDegrees;
                rotateGrip.startPointerAngle = rotateGrip.angle(mapToItem(handles.canvas, mouse.x, mouse.y));
            }
            function rotate(mouse) {
                const point = mapToItem(handles.canvas, mouse.x, mouse.y);
                if (Math.hypot(point.x - rotateGrip.pivot.x, point.y - rotateGrip.pivot.y) < 2)
                    return;
                let degrees = rotateGrip.startRotation + rotateGrip.angle(point) - rotateGrip.startPointerAngle;
                if (mouse.modifiers & Qt.ShiftModifier)
                    degrees = Math.round(degrees / 15) * 15;
                rotateGrip.setDegrees(degrees);
            }
            onPositionChanged: mouse => {
                if (pressed)
                    rotate(mouse);
            }
            onReleased: mouse => rotate(mouse)
            onCanceled: rotateGrip.setDegrees(rotateGrip.startRotation)
        }
        ToolTip.visible: activeFocus || rotateArea.containsMouse
        ToolTip.text: qsTr("Drag to rotate · Shift snaps to 15° · arrow keys adjust · Enter applies")
    }
    Repeater {
        model: 8
        delegate: Item {
            id: handle
            required property int index
            visible: index < 4 || handles.canvasMode
            objectName: (handles.canvasMode ? "canvasResizeCorner" : "resizeCorner") + index
            readonly property point position: handles.corner(handles.bounds, index)
            x: handles.canvas.origin.x + position.x * handles.canvas.zoom - width / 2
            y: handles.canvas.origin.y + position.y * handles.canvas.zoom - height / 2
            width: 16
            height: 16
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: (handles.canvasMode ? qsTr("Canvas: ") : "") + [qsTr("Resize top left"), qsTr("Resize top right"), qsTr("Resize bottom left"), qsTr("Resize bottom right"), qsTr("Resize left edge"), qsTr("Resize right edge"), qsTr("Resize top edge"), qsTr("Resize bottom edge")][index]
            Keys.onEscapePressed: event => {
                if (handles.dragging)
                    handles.dragging = false;
                else
                    handles.editor.cancel();
                event.accepted = true;
            }
            Keys.onPressed: event => {
                let dx = 0, dy = 0;
                if (event.key === Qt.Key_Left)
                    dx = -1;
                else if (event.key === Qt.Key_Right)
                    dx = 1;
                else if (event.key === Qt.Key_Up)
                    dy = -1;
                else if (event.key === Qt.Key_Down)
                    dy = 1;
                else
                    return;
                handles.initialBounds = handles.activeBounds;
                handles.activeCorner = index;
                const step = event.modifiers & Qt.ShiftModifier ? 10 : 1;
                handles.adjust(Qt.point(position.x + dx * step, position.y + dy * step));
                handles.apply();
                event.accepted = true;
            }
            Rectangle {
                anchors.centerIn: parent
                width: handle.activeFocus ? 10 : 8
                height: width
                color: Theme.panel
                border.color: handle.activeFocus ? Theme.accent : Theme.text
                border.width: handle.activeFocus ? 2 : 1
            }
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
                cursorShape: handle.index >= 6 ? Qt.SizeVerCursor : handle.index >= 4 ? Qt.SizeHorCursor : handle.index === 0 || handle.index === 3 ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                preventStealing: true
                onPressed: mouse => {
                    handle.forceActiveFocus();
                    handles.initialBounds = handles.activeBounds;
                    handles.draftBounds = handles.initialBounds;
                    handles.activeCorner = handle.index;
                    handles.pressPoint = mapToItem(handles.canvas, mouse.x, mouse.y);
                    handles.dragging = true;
                }
                function move(mouse) {
                    const point = mapToItem(handles.canvas, mouse.x, mouse.y);
                    const start = handles.corner(handles.initialBounds, handle.index);
                    handles.adjust(Qt.point(start.x + (point.x - handles.pressPoint.x) / handles.canvas.zoom, start.y + (point.y - handles.pressPoint.y) / handles.canvas.zoom));
                }
                onPositionChanged: mouse => {
                    if (handles.dragging)
                        move(mouse);
                }
                onReleased: mouse => {
                    if (handles.dragging) {
                        move(mouse);
                        handles.apply();
                    }
                }
                onCanceled: handles.dragging = false
            }
            ToolTip.visible: activeFocus
            ToolTip.text: Accessible.name + qsTr(" · arrow keys resize; Shift = 10 px")
        }
    }
}
