// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPaint

PaintDialog {
    id: dialog
    required property Editor editor
    title: qsTr("Brush settings")
    modal: true
    width: Math.min(parent.width - 48, 480)
    height: Math.min(parent.height - 48, 680)
    anchors.centerIn: parent
    standardButtons: Dialog.Close
    contentItem: ScrollView {
        id: scroll
        clip: true
        contentWidth: availableWidth
        ColumnLayout {
            width: scroll.availableWidth
            spacing: 8
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(60, dialog.editor.brushSize * 1.7 + 8)
                color: "#d6d6d6"
                radius: 4
                BrushPreview {
                    objectName: "brushSettingsSample"
                    anchors.fill: parent
                    style: dialog.editor.brushStyle
                    tipSize: dialog.editor.brushSize
                    color: dialog.editor.primary
                    strokeOpacity: dialog.editor.opacity
                    hardness: dialog.editor.brushHardness
                    spacing: dialog.editor.brushSpacing
                    flow: dialog.editor.brushFlow
                    stabilization: dialog.editor.brushStabilization
                    Accessible.role: Accessible.Graphic
                    Accessible.name: qsTr("Current brush stroke sample")
                }
            }
            Label {
                text: qsTr("Settings apply to the next brush stroke. Opacity limits the whole stroke; flow controls paint deposited by each stamp.")
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.text
            }
            GridLayout {
                columns: 2
                Label {
                    text: qsTr("Hardness (%)")
                    color: Theme.text
                }
                PaintSpinBox {
                    objectName: "brushHardness"
                    from: 0
                    to: 100
                    editable: true
                    value: dialog.editor.brushHardness
                    onValueModified: dialog.editor.brushHardness = value
                    Accessible.name: qsTr("Brush hardness percent")
                }
                Label {
                    text: qsTr("Spacing (% of diameter)")
                    color: Theme.text
                }
                PaintSpinBox {
                    objectName: "brushSpacing"
                    from: 1
                    to: 200
                    editable: true
                    value: dialog.editor.brushSpacing
                    onValueModified: dialog.editor.brushSpacing = value
                    Accessible.name: qsTr("Brush spacing percent of diameter")
                }
                Label {
                    text: qsTr("Stabilization (%)")
                    color: Theme.text
                }
                PaintSpinBox {
                    objectName: "brushStabilization"
                    from: 0
                    to: 100
                    editable: true
                    value: dialog.editor.brushStabilization
                    onValueModified: dialog.editor.brushStabilization = value
                    Accessible.name: qsTr("Brush stabilization percent")
                }
                Label {
                    text: qsTr("Flow (%)")
                    color: Theme.text
                }
                PaintSpinBox {
                    objectName: "brushFlow"
                    from: 0
                    to: 100
                    editable: true
                    value: dialog.editor.brushFlow
                    onValueModified: dialog.editor.brushFlow = value
                    Accessible.name: qsTr("Brush flow percent")
                }
            }
            Label {
                text: qsTr("Stabilization smooths motion and leaves a trailing endpoint. Zero disables it.")
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.secondaryText
            }
            RowLayout {
                PaintButton {
                    text: qsTr("Hard")
                    onClicked: {
                        dialog.editor.brushHardness = 100;
                        dialog.editor.brushSpacing = 15;
                        dialog.editor.brushFlow = 100;
                    }
                }
                PaintButton {
                    text: qsTr("Soft")
                    onClicked: {
                        dialog.editor.brushHardness = 0;
                        dialog.editor.brushSpacing = 10;
                        dialog.editor.brushFlow = 25;
                    }
                }
                PaintButton {
                    text: qsTr("Spaced")
                    onClicked: {
                        dialog.editor.brushHardness = 100;
                        dialog.editor.brushSpacing = 150;
                        dialog.editor.brushFlow = 100;
                    }
                }
            }
            Label {
                text: qsTr("Saved presets (style, size, opacity and brush settings)")
                color: Theme.text
            }
            RowLayout {
                ComboBox {
                    id: savedPresets
                    objectName: "savedBrushPresets"
                    palette.buttonText: Theme.text
                    palette.dark: Theme.text
                    Layout.fillWidth: true
                    model: dialog.editor.brushPresets
                    Accessible.name: qsTr("Saved brush presets")
                }
                PaintButton {
                    text: qsTr("Load")
                    enabled: savedPresets.currentIndex >= 0 && !dialog.editor.busy && !dialog.editor.interactionActive
                    onClicked: dialog.editor.loadBrushPreset(savedPresets.currentText)
                }
                PaintButton {
                    text: qsTr("Remove")
                    enabled: savedPresets.currentIndex >= 0
                    onClicked: dialog.editor.removeBrushPreset(savedPresets.currentText)
                }
            }
            RowLayout {
                TextField {
                    id: presetName
                    objectName: "brushPresetName"
                    Layout.fillWidth: true
                    maximumLength: 64
                    placeholderText: qsTr("Preset name")
                    placeholderTextColor: Theme.secondaryText
                    Accessible.name: qsTr("Brush preset name")
                }
                PaintButton {
                    objectName: "saveBrushPresetButton"
                    text: qsTr("Save preset")
                    enabled: presetName.text.trim().length > 0
                    onClicked: dialog.editor.saveBrushPreset(presetName.text)
                }
            }
        }
    }
}
