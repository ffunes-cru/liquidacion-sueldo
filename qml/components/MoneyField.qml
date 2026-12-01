import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// Numeric input for money amounts.
// The text is always a plain number (no "$" decoration) so it stays valid for
// the validator while the user edits it, and "," is accepted as decimal separator.
TextField {
    id: control

    property real value: 0.0

    placeholderText: "0.00"
    color: Theme.textColor
    horizontalAlignment: Text.AlignRight
    inputMethodHints: Qt.ImhFormattedNumbersOnly

    text: formatVal(value)

    function formatVal(val) {
        if (val === undefined || val === null || isNaN(val)) return "0.00";
        var str = Number(val).toFixed(4).replace(/0+$/, "");
        var p = str.split(".");
        if (p.length < 2) p.push("");
        while (p[1].length < 2) p[1] += "0";
        return p.join(".");
    }

    // Number currently on screen, whether or not editing has "finished".
    function numericValue() {
        var v = parseFloat(text.replace(/[$%\s]/g, "").replace(",", "."));
        return isNaN(v) ? 0.0 : v;
    }

    background: Rectangle {
        color: Theme.inputBg
        radius: 6
        border.color: control.activeFocus ? Theme.accentColor : Theme.borderColor
        border.width: 1
    }

    validator: RegularExpressionValidator {
        regularExpression: /^-?\d*([.,]\d{0,6})?$/
    }

    onEditingFinished: {
        value = numericValue()
        text = formatVal(value)
    }
}
