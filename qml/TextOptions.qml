// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.impl
import OpenPaint

GlassSurface {
    id: dialog
    required property Editor editor
    readonly property list<string> borderStyles: [qsTr("None"), qsTr("Solid"), qsTr("Dashed"), qsTr("Dotted"), qsTr("Dash-dot"), qsTr("Dash-dot-dot")]
    readonly property list<string> borderSymbols: ["none", "outline-solid", "outline-dash", "outline-dot", "outline-dash-dot", "outline-dash-dot-dot"]
    readonly property int borderIndex: editor.textBorderStyle + 1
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
            icon.source: "icons/" + (dialog.borderIndex === 0 ? "shape-outline-off" : dialog.borderSymbols[dialog.borderIndex]) + ".svg"
            icon.color: Theme.text
            icon.width: 28
            icon.height: 20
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
                text: dialog.borderStyles[dialog.borderIndex]
                icon.source: "icons/" + dialog.borderSymbols[dialog.borderIndex] + ".svg"
                icon.color: Theme.text
                icon.width: dialog.borderIndex === 0 ? 20 : 48
                icon.height: 24
                Layout.fillWidth: true
                onClicked: stylesMenu.open()
                Accessible.name: qsTr("Border style: %1").arg(text)
                PaintMenu {
                    id: stylesMenu
                    objectName: "textBorderStyleMenu"
                    y: styleButton.height
                    Repeater {
                        model: dialog.borderStyles
                        PaintMenuItem {
                            required property int index
                            required property string modelData
                            objectName: "textBorderStyle" + index
                            text: modelData
                            symbol: dialog.borderSymbols[index]
                            icon.width: index === 0 ? 20 : 48
                            icon.height: 24
                            autoExclusive: true
                            checkable: true
                            checked: dialog.borderIndex === index
                            onTriggered: dialog.editor.textBorderStyle = index - 1
                        }
                    }
                }
            }
            RowLayout {
                IconImage {
                    source: "icons/stroke-size.svg"
                    color: Theme.text
                    sourceSize: Qt.size(20, 20)
                }
                Label {
                    text: qsTr("Width (px)")
                    color: Theme.text
                }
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
                id: colorButton
                objectName: "textBorderColorButton"
                text: dialog.editor.textBorderColor.toString()
                contentItem: RowLayout {
                    spacing: 8
                    Item {
                        Layout.preferredWidth: 20
                        Layout.preferredHeight: 20
                        Image {
                            anchors.fill: parent
                            source: "icons/transparent.svg"
                            visible: dialog.editor.textBorderColor.a < 1
                        }
                        Rectangle {
                            objectName: "textBorderColorSwatch"
                            anchors.fill: parent
                            radius: width / 2
                            color: dialog.editor.textBorderColor
                            border.color: Theme.divider
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: colorButton.text
                        color: colorButton.enabled ? Theme.text : Theme.secondaryText
                    }
                }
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
