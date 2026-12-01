import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

RowLayout {
    id: root

    property string label: ""
    property string type: "text"          // "text", "number", "combo", "checkbox", "formula", "date"
    property alias value: loader.fieldValue
    property string placeholder: ""
    property var comboModel: []
    property int comboCurrentIndex: 0
    property string esquemaCodigo: ""     // Only for type === "formula"
    property bool readOnly: false

    signal userFieldValueChanged(var newValue)

    // Access the internal control
    property alias control: loader.item

    Layout.fillWidth: true
    spacing: 15

    Label {
        text: root.label
        color: Theme.textColor
        font.pixelSize: 13
        Layout.alignment: Qt.AlignVCenter
        Layout.preferredWidth: root.label !== "" ? implicitWidth : 0
        visible: root.label !== ""
    }

    Loader {
        id: loader
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignVCenter

        property string fieldValue: ""
        onFieldValueChanged: root.userFieldValueChanged(fieldValue)

        sourceComponent: {
            switch(root.type) {
                case "number":   return textComponent
                case "combo":    return comboComponent
                case "checkbox": return checkboxComponent
                case "formula":  return formulaComponent
                case "date":     return dateComponent
                default:         return textComponent
            }
        }
    }

    Component {
        id: textComponent
        StyledTextField {
            placeholderText: root.placeholder
            text: loader.fieldValue
            readOnly: root.readOnly
            inputMethodHints: root.type === "number" ? Qt.ImhFormattedNumbersOnly : Qt.ImhNone
            onTextChanged: loader.fieldValue = text
        }
    }

    Component {
        id: dateComponent
        StyledDatePicker {
            id: datePicker
            Layout.fillWidth: true
            readOnly: root.readOnly

            // The picker always shows some date, so the field value must always be
            // the date on screen: follow the value when it is set from outside, and
            // write the displayed date back when the value is empty or unparseable.
            function syncFromValue() {
                var v = loader.fieldValue ? loader.fieldValue.toString().trim() : ""
                if (v === "") {
                    selectedDate = new Date()
                } else if (v !== formattedDate) {
                    selectedDateString = v
                }
                if (loader.fieldValue !== formattedDate) {
                    loader.fieldValue = formattedDate
                }
            }

            Component.onCompleted: syncFromValue()
            Connections {
                target: loader
                function onFieldValueChanged() { datePicker.syncFromValue() }
            }
            onDateSelected: function(newDate) {
                loader.fieldValue = formattedDate
            }
        }
    }

    Component {
        id: comboComponent
        StyledComboBox {
            id: comboBox
            model: root.comboModel
            textRole: (model && model.length > 0 && typeof model[0] === "object" && model[0].text !== undefined) ? "text" : ""

            Component.onCompleted: syncValue()
            onModelChanged: syncValue()
            Connections {
                target: loader
                function onFieldValueChanged() { comboBox.syncValue() }
            }

            function itemValue(item) {
                return (typeof item === "object") ? (item.id !== undefined ? item.id.toString() : (item.value !== undefined ? item.value.toString() : item.text.toString())) : item.toString();
            }

            // Keep the displayed item and the field value identical in both directions:
            // show the item matching the value, or, when nothing matches (new record,
            // model replaced), store the value of the item that is actually displayed.
            function syncValue() {
                if (!model || model.length === 0) return;
                var targetVal = loader.fieldValue ? loader.fieldValue.toString() : "";
                for (var i = 0; i < model.length; i++) {
                    if (itemValue(model[i]) === targetVal) {
                        if (currentIndex !== i) currentIndex = i;
                        return;
                    }
                }
                currentIndex = 0;
                var shown = itemValue(model[0]);
                if (loader.fieldValue !== shown) loader.fieldValue = shown;
            }

            onActivated: function(idx) {
                if (!model || idx < 0 || idx >= model.length) return;
                loader.fieldValue = itemValue(model[idx]);
            }
        }
    }

    Component {
        id: checkboxComponent
        CheckBox {
            text: root.placeholder
            checked: loader.fieldValue === "true" || loader.fieldValue === "1"
            onCheckedChanged: loader.fieldValue = checked ? "true" : "false"
        }
    }

    Component {
        id: formulaComponent
        FormulaInput {
            esquemaCodigo: root.esquemaCodigo
            placeholderText: root.placeholder
            text: loader.fieldValue
            onTextChanged: loader.fieldValue = text
        }
    }
}
