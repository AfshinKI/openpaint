// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import OpenPaint

GlassSurface {
    id: dialog
    required property Editor editor
    signal returnToText
    signal chooseBorderColor
    width: Math.min(parent.width - 32, 896)
    height: controls.implicitHeight + 16
    radius: Theme.surfaceRadius
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }
    RowLayout {
        id: controls
        anchors.fill: parent
        anchors.margins: 8
        spacing: 6
        PaintButton {
            objectName: "fontButton"
            text: dialog.editor.textFamily
            Layout.fillWidth: true
            Layout.minimumWidth: 120
            onClicked: fontDialog.open()
            Accessible.name: qsTr("Choose text font")
        }
        PaintSpinBox {
            objectName: "textSize"
            from: 1
            to: 512
            editable: true
            value: dialog.editor.textSize
            onValueModified: dialog.editor.textSize = value
            Accessible.name: qsTr("Text size in pixels")
            implicitWidth: 108
        }
        PaintButton {
            objectName: "textBold"
            text: "B"
            font.bold: true
            implicitWidth: 32
            checkable: true
            checked: dialog.editor.textBold
            Accessible.name: qsTr("Bold")
            onToggled: {
                dialog.editor.textBold = checked;
                dialog.returnToText();
            }
        }
        PaintButton {
            text: "I"
            font.italic: true
            implicitWidth: 32
            checkable: true
            checked: dialog.editor.textItalic
            Accessible.name: qsTr("Italic")
            onToggled: {
                dialog.editor.textItalic = checked;
                dialog.returnToText();
            }
        }
        PaintButton {
            text: "U"
            font.underline: true
            implicitWidth: 32
            checkable: true
            checked: dialog.editor.textUnderline
            Accessible.name: qsTr("Underline")
            onToggled: {
                dialog.editor.textUnderline = checked;
                dialog.returnToText();
            }
        }
        PaintButton {
            text: "S"
            font.strikeout: true
            implicitWidth: 32
            checkable: true
            checked: dialog.editor.textStrikeout
            Accessible.name: qsTr("Strikeout")
            onToggled: {
                dialog.editor.textStrikeout = checked;
                dialog.returnToText();
            }
        }
        Repeater {
            model: 3
            delegate: IconButton {
                required property int index
                symbol: ["align-left", "align-center", "align-right"][index]
                text: [qsTr("Align left"), qsTr("Align center"), qsTr("Align right")][index]
                highlighted: dialog.editor.textAlignment === index
                onClicked: {
                    dialog.editor.textAlignment = index;
                    dialog.returnToText();
                }
            }
        }
        PaintCheckBox {
            text: qsTr("Background")
            Accessible.name: qsTr("Opaque text background")
            checked: dialog.editor.textBackground
            onToggled: {
                dialog.editor.textBackground = checked;
                dialog.returnToText();
            }
        }
        PaintButton {
            objectName: "textBorderButton"
            text: qsTr("Border")
            onClicked: borderDialog.open()
            Accessible.name: qsTr("Text box border")
        }
    }
    PaintDialog {
        id: borderDialog
        objectName: "textBorderDialog"
        title: qsTr("Text box border")
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Close
        onClosed: dialog.returnToText()
        contentItem: GridLayout {
            columns: 2
            Label {
                text: qsTr("Style")
                color: Theme.text
            }
            PaintButton {
                id: styleButton
                objectName: "textBorderStyleButton"
                readonly property list<string> styles: [qsTr("None"), qsTr("Solid"), qsTr("Dashed"), qsTr("Dotted"), qsTr("Dash-dot"), qsTr("Dash-dot-dot")]
                readonly property list<string> symbols: ["", "outline-solid", "outline-dash", "outline-dot", "outline-dash-dot", "outline-dash-dot-dot"]
                readonly property int selected: dialog.editor.textBorderStyle + 1
                text: styles[selected]
                icon.source: selected ? "icons/" + symbols[selected] + ".svg" : ""
                icon.width: 48
                Layout.fillWidth: true
                onClicked: stylesMenu.open()
                Accessible.name: qsTr("Border style: %1").arg(text)
                PaintMenu {
                    id: stylesMenu
                    y: styleButton.height
                    Repeater {
                        model: styleButton.styles
                        PaintMenuItem {
                            required property int index
                            required property string modelData
                            objectName: "textBorderStyle" + index
                            text: modelData
                            symbol: styleButton.symbols[index]
                            icon.width: 48
                            checkable: true
                            checked: styleButton.selected === index
                            onTriggered: dialog.editor.textBorderStyle = index - 1
                        }
                    }
                }
            }
            Label {
                text: qsTr("Width (px)")
                color: Theme.text
            }
            PaintSpinBox {
                objectName: "textBorderWidth"
                from: 1
                to: 128
                editable: true
                enabled: dialog.editor.textBorderStyle >= 0
                value: dialog.editor.textBorderWidth
                onValueModified: dialog.editor.textBorderWidth = value
                Accessible.name: qsTr("Border width in pixels")
            }
            Label {
                text: qsTr("Color")
                color: Theme.text
            }
            PaintButton {
                text: dialog.editor.textBorderColor.toString()
                enabled: dialog.editor.textBorderStyle >= 0
                Layout.fillWidth: true
                onClicked: dialog.chooseBorderColor()
                Accessible.name: qsTr("Choose border color")
            }
        }
    }
    FontPicker {
        id: fontDialog
        objectName: "fontPicker"
        editor: dialog.editor
        parent: Overlay.overlay
        onClosed: dialog.returnToText()
    }
}
