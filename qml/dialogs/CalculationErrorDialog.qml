import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../components"

AppDialog {
    id: root

    property var allItems: []
    property string filterMode: "all"  // "all" | "error" | "warning"
    property int countErrors: 0
    property int countWarnings: 0
    property int countInfos: 0
    property bool tieneErroresBloqueantes: countErrors > 0
    property bool tieneAdvertencias: countWarnings > 0
    property string resumenErrores: ""

    title: countErrors > 0 ? "❌ Errores en la Liquidación" : "⚠️ Advertencias en la Liquidación"
    dialogWidth: 760
    dialogHeight: 560
    standardButtons: Dialog.Close

    readonly property var displayList: {
        if (!allItems || allItems.length === 0) return []
        if (filterMode === "error") {
            return allItems.filter(function(x) { return x.severity === "error" })
        }
        if (filterMode === "warning") {
            return allItems.filter(function(x) { return x.severity === "warning" })
        }
        return allItems
    }

    function parseItem(item) {
        if (item === null || item === undefined) return null

        // If item is a plain string
        if (typeof item === "string") {
            var isWarn = item.indexOf("Advertencia") !== -1 ||
                         item.indexOf("ADVERTENCIA") !== -1 ||
                         item.indexOf("⚠️") !== -1 ||
                         item.indexOf("[Advertencia]") !== -1
            return {
                severity: isWarn ? "warning" : "error",
                category: "formula",
                concept_code: "",
                concept_description: "",
                formula_field: "",
                formula_text: "",
                error_message: item,
                suggestion: "",
                legacy_string: item,
                isStructured: false
            }
        }

        // If item is a QVariantMap or JS object
        var sev = "error"
        if (item.severity !== undefined && item.severity !== null) {
            sev = item.severity.toString().toLowerCase()
        } else if (item["severity"] !== undefined && item["severity"] !== null) {
            sev = item["severity"].toString().toLowerCase()
        }
        if (sev !== "warning" && sev !== "info") sev = "error"

        var cat = (item.category || item["category"] || "formula").toString()
        var code = (item.concept_code || item["concept_code"] || "").toString()
        var desc = (item.concept_description || item["concept_description"] || "").toString()
        var field = (item.formula_field || item["formula_field"] || "").toString()
        var fText = (item.formula_text || item["formula_text"] || "").toString()
        var msg = (item.error_message || item["error_message"] || (item.legacy_string || item["legacy_string"] || "")).toString()
        var sug = (item.suggestion || item["suggestion"] || "").toString()
        var leg = (item.legacy_string || item["legacy_string"] || "").toString()

        // Fallback message if empty
        if (!msg) {
            msg = leg ? leg : "Error en el cálculo del concepto."
        }

        return {
            severity: sev,
            category: cat,
            concept_code: code,
            concept_description: desc,
            formula_field: field,
            formula_text: fText,
            error_message: msg,
            suggestion: sug,
            legacy_string: leg,
            isStructured: (code !== "" || desc !== "" || fText !== "")
        }
    }

    function unpackList(input) {
        if (!input) return []
        var rawList = []

        // If input is an object containing 'errores_detallados'
        if (typeof input === "object" && input !== null) {
            var det = input.errores_detallados || input["errores_detallados"]
            if (det !== undefined && det !== null) {
                if (typeof det.length === "number") {
                    for (var d = 0; d < det.length; d++) rawList.push(det[d])
                    return processRawList(rawList)
                }
            }
            var leg = input.errores || input["errores"]
            if (leg !== undefined && leg !== null && typeof input.length !== "number") {
                if (typeof leg.length === "number") {
                    for (var l = 0; l < leg.length; l++) rawList.push(leg[l])
                    return processRawList(rawList)
                }
            }
        }

        // If input is list-like (Array, QVariantList from C++ sequence)
        if (typeof input.length === "number") {
            for (var i = 0; i < input.length; i++) {
                rawList.push(input[i])
            }
        } else {
            rawList.push(input)
        }

        return processRawList(rawList)
    }

    function processRawList(rawList) {
        var result = []
        for (var j = 0; j < rawList.length; j++) {
            var parsed = parseItem(rawList[j])
            if (parsed) result.push(parsed)
        }
        return result
    }

    function populate(items, customSummary) {
        var parsed = unpackList(items)
        if (!parsed || parsed.length === 0) return

        var errCount = 0
        var warnCount = 0
        var infoCount = 0

        for (var i = 0; i < parsed.length; i++) {
            if (parsed[i].severity === "error") errCount++
            else if (parsed[i].severity === "warning") warnCount++
            else infoCount++
        }

        root.allItems = parsed
        root.countErrors = errCount
        root.countWarnings = warnCount
        root.countInfos = infoCount
        root.filterMode = "all"

        if (customSummary) {
            root.resumenErrores = customSummary
        } else if (errCount > 0 && warnCount > 0) {
            root.resumenErrores = "❌ " + errCount + " error(es) bloqueante(s) y ⚠️ " + warnCount + " advertencia(s)"
        } else if (errCount > 0) {
            root.resumenErrores = "❌ " + errCount + " error(es) bloqueante(s)"
        } else if (warnCount > 0) {
            root.resumenErrores = "⚠️ " + warnCount + " advertencia(s) (no bloqueante)"
        } else {
            root.resumenErrores = ""
        }

        root.open()
    }

    function showErrors(errs) {
        if (!errs) return
        populate(errs, "")
    }

    function showStructuredErrors(result) {
        if (!result) return
        var customResumen = result.resumen_errores || result["resumen_errores"] || ""
        populate(result, customResumen)
    }

    contentItem: ColumnLayout {
        spacing: 12

        // ═══════════════════════════════════════════════════════════
        // Summary Banner
        // ═══════════════════════════════════════════════════════════
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: bannerCol.implicitHeight + 20
            color: root.countErrors > 0
                ? Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.16)
                : Qt.rgba(245 / 255, 158 / 255, 11 / 255, 0.16)
            radius: 8
            border.color: root.countErrors > 0 ? "#EF4444" : "#F59E0B"
            border.width: 1

            RowLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 12

                Label {
                    text: root.countErrors > 0 ? "❌" : "⚠️"
                    font.pixelSize: 24
                    Layout.alignment: Qt.AlignVCenter
                }

                ColumnLayout {
                    id: bannerCol
                    spacing: 3
                    Layout.fillWidth: true

                    Label {
                        text: root.resumenErrores !== ""
                            ? root.resumenErrores
                            : (root.countErrors > 0
                                ? ("Se detectaron " + root.countErrors + " error(es) bloqueante(s).")
                                : ("Se detectaron " + root.countWarnings + " advertencia(s)."))
                        color: "#F8FAFC"
                        font.bold: true
                        font.pixelSize: 14
                    }

                    Label {
                        visible: root.countErrors > 0
                        text: "Los errores bloqueantes impiden guardar en el historial o cerrar el período hasta que se corrijan las fórmulas."
                        color: "#FCA5A5"
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Label {
                        visible: root.countErrors === 0 && root.countWarnings > 0
                        text: "Las advertencias son informativas (ej: variables auto-inicializadas o divisiones por cero corregidas a 0.0) y no impiden continuar."
                        color: "#FCD34D"
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }
        }

        // ═══════════════════════════════════════════════════════════
        // Filter Tabs & Counter Bar
        // ═══════════════════════════════════════════════════════════
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                text: "Filtrar por tipo:"
                color: Theme.subtextColor
                font.pixelSize: 12
                font.bold: true
            }

            // Tab: Todos
            Rectangle {
                implicitWidth: tabAllText.implicitWidth + 18
                implicitHeight: 28
                radius: 14
                color: root.filterMode === "all"
                    ? (Theme.isDark ? "#334155" : "#E2E8F0")
                    : "transparent"
                border.color: root.filterMode === "all" ? Theme.accentColor : "#475569"
                border.width: 1

                Label {
                    id: tabAllText
                    anchors.centerIn: parent
                    text: "📋 Todos (" + root.allItems.length + ")"
                    color: root.filterMode === "all" ? "#FFFFFF" : "#94A3B8"
                    font.pixelSize: 11
                    font.bold: root.filterMode === "all"
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.filterMode = "all"
                }
            }

            // Tab: Errores (solo si hay)
            Rectangle {
                visible: root.countErrors > 0
                implicitWidth: tabErrText.implicitWidth + 18
                implicitHeight: 28
                radius: 14
                color: root.filterMode === "error"
                    ? Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.25)
                    : "transparent"
                border.color: root.filterMode === "error" ? "#EF4444" : "#7F1D1D"
                border.width: 1

                Label {
                    id: tabErrText
                    anchors.centerIn: parent
                    text: "❌ Errores (" + root.countErrors + ")"
                    color: root.filterMode === "error" ? "#FCA5A5" : "#EF4444"
                    font.pixelSize: 11
                    font.bold: root.filterMode === "error"
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.filterMode = "error"
                }
            }

            // Tab: Advertencias (solo si hay)
            Rectangle {
                visible: root.countWarnings > 0
                implicitWidth: tabWarnText.implicitWidth + 18
                implicitHeight: 28
                radius: 14
                color: root.filterMode === "warning"
                    ? Qt.rgba(245 / 255, 158 / 255, 11 / 255, 0.25)
                    : "transparent"
                border.color: root.filterMode === "warning" ? "#F59E0B" : "#78350F"
                border.width: 1

                Label {
                    id: tabWarnText
                    anchors.centerIn: parent
                    text: "⚠️ Advertencias (" + root.countWarnings + ")"
                    color: root.filterMode === "warning" ? "#FCD34D" : "#F59E0B"
                    font.pixelSize: 11
                    font.bold: root.filterMode === "warning"
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.filterMode = "warning"
                }
            }

            Item { Layout.fillWidth: true }

            Label {
                text: "Mostrando " + root.displayList.length + " de " + root.allItems.length
                color: "#64748B"
                font.pixelSize: 11
            }
        }

        // ═══════════════════════════════════════════════════════════
        // Structured Cards List
        // ═══════════════════════════════════════════════════════════
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            ListView {
                id: errorListView
                width: parent.width
                model: root.displayList
                spacing: 10

                delegate: Rectangle {
                    id: errorDelegate
                    width: ListView.view ? (ListView.view.width - 12) : 700
                    implicitHeight: cardCol.implicitHeight + 20
                    radius: 8
                    border.width: 1

                    property var err: modelData
                    property bool isError: err && err.severity === "error"
                    property bool isWarning: err && err.severity === "warning"

                    color: isError
                        ? (Theme.isDark ? "#1C1318" : "#FEF2F2")
                        : (isWarning ? (Theme.isDark ? "#1C1913" : "#FFFBEB") : (Theme.isDark ? "#13171F" : "#F0F9FF"))
                    border.color: isError
                        ? (Theme.isDark ? "#7F1D1D" : "#F87171")
                        : (isWarning ? (Theme.isDark ? "#78350F" : "#FBBF24") : (Theme.isDark ? "#1E3A5F" : "#93C5FD"))

                    ColumnLayout {
                        id: cardCol
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 8

                        // Header row: Badge + Category + Concept title
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            // Badge
                            Rectangle {
                                width: badgeLabel.implicitWidth + 14
                                height: 22
                                radius: 4
                                color: errorDelegate.isError ? "#7F1D1D" : (errorDelegate.isWarning ? "#78350F" : "#1E3A5F")

                                Label {
                                    id: badgeLabel
                                    anchors.centerIn: parent
                                    text: errorDelegate.isError ? "❌ ERROR" : (errorDelegate.isWarning ? "⚠️ ADVERTENCIA" : "ℹ️ INFO")
                                    color: errorDelegate.isError ? "#FCA5A5" : (errorDelegate.isWarning ? "#FCD34D" : "#93C5FD")
                                    font.pixelSize: 10
                                    font.bold: true
                                }
                            }

                            // Category pill (Formula, Variable, etc.)
                            Rectangle {
                                visible: err.category !== ""
                                width: catLabel.implicitWidth + 10
                                height: 20
                                radius: 3
                                color: Theme.isDark ? "#1E293B" : "#E2E8F0"

                                Label {
                                    id: catLabel
                                    anchors.centerIn: parent
                                    text: {
                                        var c = (err.category || "").toLowerCase()
                                        if (c === "formula") return "Fórmula"
                                        if (c === "variable") return "Variable"
                                        if (c === "condition") return "Condición"
                                        if (c === "chart") return "Gráfico"
                                        return err.category || ""
                                    }
                                    color: Theme.isDark ? "#94A3B8" : "#475569"
                                    font.pixelSize: 10
                                }
                            }

                            Item { Layout.fillWidth: true }
                        }

                        // Prominent Concept Header
                        Rectangle {
                            visible: (err.concept_description !== "" || err.concept_code !== "")
                            Layout.fillWidth: true
                            implicitHeight: conceptInfoRow.implicitHeight + 10
                            color: Theme.isDark ? Qt.rgba(99/255, 102/255, 241/255, 0.14) : Qt.rgba(99/255, 102/255, 241/255, 0.08)
                            radius: 5
                            border.color: Theme.isDark ? Qt.rgba(99/255, 102/255, 241/255, 0.35) : Qt.rgba(99/255, 102/255, 241/255, 0.25)
                            border.width: 1

                            RowLayout {
                                id: conceptInfoRow
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8

                                Label {
                                    text: "📌 Concepto:"
                                    color: "#818CF8"
                                    font.bold: true
                                    font.pixelSize: 12
                                }

                                Label {
                                    text: err.concept_description ? ('"' + err.concept_description + '"') : ""
                                    color: Theme.isDark ? "#FFFFFF" : "#0F172A"
                                    font.bold: true
                                    font.pixelSize: 13
                                }

                                Rectangle {
                                    visible: err.concept_code !== ""
                                    implicitWidth: codeText.implicitWidth + 12
                                    implicitHeight: 22
                                    radius: 4
                                    color: Theme.isDark ? "#1E1B4B" : "#EEF2FF"
                                    border.color: "#6366F1"
                                    border.width: 1

                                    Label {
                                        id: codeText
                                        anchors.centerIn: parent
                                        text: "variable: " + err.concept_code
                                        color: Theme.isDark ? "#A5B4FC" : "#4338CA"
                                        font.family: "Monospace"
                                        font.bold: true
                                        font.pixelSize: 11
                                    }
                                }

                                Item { Layout.fillWidth: true }
                            }
                        }

                        // Formula block (if formula exists)
                        Rectangle {
                            visible: err.formula_text !== ""
                            Layout.fillWidth: true
                            implicitHeight: formulaCol.implicitHeight + 12
                            color: Theme.isDark ? "#0B0F19" : "#F1F5F9"
                            radius: 5
                            border.color: Theme.isDark ? "#1E293B" : "#CBD5E1"
                            border.width: 1

                            ColumnLayout {
                                id: formulaCol
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 3

                                Label {
                                    text: "→ " + (err.formula_field !== "" ? err.formula_field : "Fórmula") + 
                                          (err.concept_code ? (" de '" + err.concept_code + "':") : ":")
                                    color: Theme.isDark ? "#94A3B8" : "#475569"
                                    font.pixelSize: 10
                                    font.bold: true
                                }

                                Label {
                                    text: err.formula_text || ""
                                    color: Theme.isDark ? "#A5B4FC" : "#4338CA"
                                    font.family: "Monospace"
                                    font.pixelSize: 12
                                    font.bold: true
                                    wrapMode: Text.WrapAnywhere
                                    Layout.fillWidth: true
                                }
                            }
                        }

                        // Error Message
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Label {
                                text: "→"
                                color: errorDelegate.isError ? "#EF4444" : (errorDelegate.isWarning ? "#F59E0B" : "#3B82F6")
                                font.bold: true
                                font.pixelSize: 12
                                Layout.alignment: Qt.AlignTop
                            }

                            Label {
                                text: err.error_message || "Problema detectado durante la evaluación."
                                color: errorDelegate.isError
                                    ? (Theme.isDark ? "#FCA5A5" : "#DC2626")
                                    : (errorDelegate.isWarning
                                        ? (Theme.isDark ? "#FDE68A" : "#D97706")
                                        : (Theme.isDark ? "#BFDBFE" : "#2563EB"))
                                font.pixelSize: 12
                                wrapMode: Text.WrapAnywhere
                                Layout.fillWidth: true
                            }
                        }

                        // Suggestion box
                        Rectangle {
                            visible: err.suggestion !== ""
                            Layout.fillWidth: true
                            implicitHeight: sugLabel.implicitHeight + 12
                            color: Qt.rgba(59 / 255, 130 / 255, 246 / 255, 0.12)
                            radius: 5
                            border.color: Qt.rgba(59 / 255, 130 / 255, 246 / 255, 0.35)
                            border.width: 1

                            Label {
                                id: sugLabel
                                anchors.fill: parent
                                anchors.margins: 8
                                text: "💡 Sugerencia: " + (err.suggestion || "")
                                color: Theme.isDark ? "#93C5FD" : "#1D4ED8"
                                font.pixelSize: 11
                                font.bold: true
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                }
            }
        }
    }
}
