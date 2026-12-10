// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OpenPaint

PaintDialog {
    id: dialog
    required property Editor editor
    title: editor.floatingActive ? qsTr("Selection position") : qsTr("Selection bounds")
    modal: true
    anchors.centerIn: parent
    standardButtons: Dialog.Close
    width: 360
    Shortcut {
        sequence: "Escape"
        enabled: dialog.opened && dialog.activeFocus
        onActivated: {
            dialog.close();
            if (dialog.editor.floatingActive)
                dialog.editor.cancel();
        }
    }
    GridLayout {
        columns: 2
        Label {
            text: qsTr("X")
            color: Theme.text
        }
        PaintSpinBox {
            from: dialog.editor.floatingActive ? 1 - dialog.editor.selectionRect.width : 0
            to: dialog.editor.imageSize.width - 1
            editable: true
            value: dialog.editor.selectionRect.x
            onValueModified: dialog.editor.floatingActive ? dialog.editor.moveFloating(value, dialog.editor.floatingPosition.y) : dialog.editor.selectRect(value, dialog.editor.selectionRect.y, dialog.editor.selectionRect.width, dialog.editor.selectionRect.height)
        }
        Label {
            text: qsTr("Y")
            color: Theme.text
        }
        PaintSpinBox {
            from: dialog.editor.floatingActive ? 1 - dialog.editor.selectionRect.height : 0
            to: dialog.editor.imageSize.height - 1
            editable: true
            value: dialog.editor.selectionRect.y
            onValueModified: dialog.editor.floatingActive ? dialog.editor.moveFloating(dialog.editor.floatingPosition.x, value) : dialog.editor.selectRect(dialog.editor.selectionRect.x, value, dialog.editor.selectionRect.width, dialog.editor.selectionRect.height)
        }
        Label {
            text: qsTr("Width")
            color: Theme.text
        }
        PaintSpinBox {
            from: 1
            to: dialog.editor.imageSize.width
            editable: true
            enabled: !dialog.editor.floatingActive
            value: dialog.editor.selectionRect.width
            onValueModified: dialog.editor.selectRect(dialog.editor.selectionRect.x, dialog.editor.selectionRect.y, value, dialog.editor.selectionRect.height)
        }
        Label {
            text: qsTr("Height")
            color: Theme.text
        }
        PaintSpinBox {
            from: 1
            to: dialog.editor.imageSize.height
            editable: true
            enabled: !dialog.editor.floatingActive
            value: dialog.editor.selectionRect.height
            onValueModified: dialog.editor.selectRect(dialog.editor.selectionRect.x, dialog.editor.selectionRect.y, dialog.editor.selectionRect.width, value)
        }
        Label {
            text: qsTr("Rotation (°)")
            color: Theme.text
        }
        PaintSpinBox {
            id: angle
            objectName: "selectionAngle"
            Accessible.name: qsTr("Selection rotation in degrees")
            from: -1800
            to: 1800
            editable: true
            stepSize: 10
            value: Math.round(dialog.editor.selectionRotation * 10)
            validator: DoubleValidator {
                bottom: -180
                top: 180
                decimals: 1
                locale: angle.locale.name
            }
            textFromValue: (value, locale) => (value / 10).toLocaleString(locale, 'f', 1)
            valueFromText: (text, locale) => Math.round(Number.fromLocaleString(locale, text) * 10)
            onValueModified: {
                if (dialog.opened)
                    dialog.editor.selectionRotation = value / 10;
            }
            function acceptRotation() {
                const input = angle.contentItem as TextInput;
                if (!dialog.opened || !input.acceptableInput)
                    return;
                const degrees = angle.valueFromText(input.text, angle.locale) / 10;
                dialog.editor.selectionRotation = degrees;
                if (Math.abs(dialog.editor.selectionRotation - degrees) > 0.001)
                    return;
                dialog.close();
                if (dialog.editor.floatingActive)
                    dialog.editor.commitPreview();
            }
            Connections {
                target: angle.contentItem as TextInput
                function onAccepted() {
                    angle.acceptRotation();
                }
            }
            Connections {
                target: (angle.contentItem as TextInput).Keys
                function onShortcutOverride(event) {
                    if (event.key === Qt.Key_Enter || event.key === Qt.Key_Return)
                        event.accepted = true;
                }
                function onPressed(event) {
                    if ((event.key === Qt.Key_Enter || event.key === Qt.Key_Return) && !angle.inputMethodComposing) {
                        event.accepted = true;
                        angle.acceptRotation();
                    }
                }
            }
        }
    }
}
