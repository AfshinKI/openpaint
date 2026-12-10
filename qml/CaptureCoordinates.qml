// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPaint

ColumnLayout {
    id: coordinates
    required property rect desktop
    required property rect area
    property var monitors: []
    signal areaEdited(rect area)
    signal copyCaptureRequested
    property bool pickerFailed: false
    spacing: 2

    function edit(index: int, value: int) {
        const d = desktop, r = area;
        const x = index === 0 ? value : r.x, y = index === 1 ? value : r.y;
        const w = index === 2 ? value : Math.min(r.width, d.x + d.width - x);
        const h = index === 3 ? value : Math.min(r.height, d.y + d.height - y);
        areaEdited(Qt.rect(x, y, w, h));
    }
    WaylandRegionChooser {
        id: chooser
        onSelected: function (region) {
            coordinates.areaEdited(region);
        }
        onFailed: coordinates.pickerFailed = true
    }
    Connections {
        target: coordinates.Window.window
        function onVisibleChanged() {
            if (!coordinates.Window.window.visible)
                chooser.cancel();
        }
    }
    onVisibleChanged: {
        if (!visible) {
            chooser.cancel();
            pickerFailed = false;
        }
    }
    RowLayout {
        Label {
            text: coordinates.pickerFailed ? qsTr("Picker unavailable. Enter coordinates.") : qsTr("Area in desktop coordinates")
            color: Theme.text
        }
        PaintButton {
            objectName: "capturePickRegion"
            visible: chooser.available && !coordinates.pickerFailed
            text: qsTr("Pick area")
            icon.source: "icons/selection.svg"
            icon.color: Theme.text
            onClicked: chooser.select()
        }
        ComboBox {
            id: displayChoice
            objectName: "captureCoordinateMonitor"
            visible: coordinates.monitors.length > 1
            model: coordinates.monitors.map(m => {
                const r = m.geometry;
                return qsTr("%1, %2 · %3×%4").arg(r.x).arg(r.y).arg(r.width).arg(r.height);
            })
            currentIndex: -1
            displayText: qsTr("Place on monitor")
            Accessible.name: qsTr("Place area on monitor")
            Layout.maximumWidth: 144
            onActivated: function (index) {
                const g = coordinates.monitors[index].geometry, r = coordinates.area;
                const w = Math.min(g.width, r.width), h = Math.min(g.height, r.height);
                coordinates.areaEdited(Qt.rect(g.x + Math.floor((g.width - w) / 2), g.y + Math.floor((g.height - h) / 2), w, h));
            }
            background: GlassSurface {
                radius: Theme.controlRadius
                backdropSource: null
                border.width: displayChoice.visualFocus ? 2 : 1
                border.color: displayChoice.visualFocus ? Theme.accent : Theme.divider
            }
        }
    }
    GridLayout {
        columns: coordinates.Screen.width < 460 ? 2 : 4
        columnSpacing: 4
        rowSpacing: 2
        Repeater {
            model: [qsTr("X"), qsTr("Y"), qsTr("Width"), qsTr("Height")]
            delegate: ColumnLayout {
                id: field
                required property int index
                required property string modelData
                spacing: 0
                Label {
                    text: field.modelData
                    color: Theme.text
                }
                PaintSpinBox {
                    id: number
                    objectName: ["captureCoordX", "captureCoordY", "captureCoordWidth", "captureCoordHeight"][field.index]
                    Accessible.name: [qsTr("Screenshot area X"), qsTr("Screenshot area Y"), qsTr("Screenshot area width"), qsTr("Screenshot area height")][field.index]
                    editable: true
                    from: [coordinates.desktop.x, coordinates.desktop.y, 1, 1][field.index]
                    to: {
                        const d = coordinates.desktop, r = coordinates.area;
                        return Math.max(from, [d.x + d.width - 1, d.y + d.height - 1, d.x + d.width - r.x, d.y + d.height - r.y][field.index]);
                    }
                    value: [coordinates.area.x, coordinates.area.y, coordinates.area.width, coordinates.area.height][field.index]
                    onValueModified: coordinates.edit(field.index, value)
                    contentItem: TextInput {
                        z: 2
                        text: number.displayText
                        font: number.font
                        color: Theme.text
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        selectByMouse: true
                        clip: width < implicitWidth
                        validator: number.validator
                        inputMethodHints: Qt.ImhFormattedNumbersOnly
                        Keys.onShortcutOverride: event => {
                            event.accepted = event.matches(StandardKey.Copy);
                        }
                        Keys.onPressed: event => {
                            event.accepted = event.matches(StandardKey.Copy);
                            if (event.matches(StandardKey.Copy)) {
                                if (acceptableInput) {
                                    coordinates.edit(field.index, number.valueFromText(text, number.locale));
                                    coordinates.copyCaptureRequested();
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
