import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import LiquidacionSueldos 1.0
import "../components"

AppDialog {
    id: root

    title: "Gestión de Cierres de Período y Liquidación Batch"
    dialogWidth: 720
    dialogHeight: parent ? Math.min(parent.height - 36, 750) : 680
    standardButtons: Dialog.NoButton

    CalculationErrorDialog {
        id: batchErrDetailDialog
    }

    property int anio: AppController.selectedYear
    property int mes: AppController.selectedMonth
    property string monthName: {
        var names = ["Enero", "Febrero", "Marzo", "Abril", "Mayo", "Junio",
                     "Julio", "Agosto", "Septiembre", "Octubre", "Noviembre", "Diciembre"]
        return (mes >= 1 && mes <= 12) ? names[mes - 1] : ""
    }

    // Target Selection state
    property var targetsList: []
    property int selectedTargetIndex: 0
    property string currentTargetType: ""      // "Q1", "Q2", "M"
    property string currentEsquemaTipo: ""     // "jornal" | "mensual"
    property bool currentTargetIsClosed: false
    property bool currentTargetCanClose: false
    property bool currentTargetCanReopen: false

    // Validation State
    property bool isValidated: false
    property var validationResult: null
    property string exportFolder: ""
    property string statusMsg: ""
    property bool isProcessing: false

    function refreshTargets() {
        var list = []
        var qList = AppController.activeQuincenas
        for (var i = 0; i < qList.length; i++) {
            var qName = qList[i]
            var closed = AppController.isCierreClosed(qName, "jornal")
            var canClose = AppController.canCloseTarget(qName, "jornal")
            var canReopen = AppController.canReopenTarget(qName, "jornal")
            list.push({
                "label": "Jornaleros — " + qName,
                "tipo": qName,
                "esquemaTipo": "jornal",
                "isClosed": closed,
                "canClose": canClose,
                "canReopen": canReopen,
                "statusText": closed ? "🔒 Cerrada" : (canClose ? "🟢 Lista para liquidar" : "⏳ Pendiente (requiere anterior)")
            })
        }

        var mClosed = AppController.isCierreClosed("M", "mensual")
        var mCanClose = AppController.canCloseTarget("M", "mensual")
        var mCanReopen = AppController.canReopenTarget("M", "mensual")
        list.push({
            "label": "Mensuales — Período Completo (M)",
            "tipo": "M",
            "esquemaTipo": "mensual",
            "isClosed": mClosed,
            "canClose": mCanClose,
            "canReopen": mCanReopen,
            "statusText": mClosed ? "🔒 Cerrado" : "🟢 Listo para liquidar"
        })

        targetsList = list
        if (selectedTargetIndex >= list.length) {
            selectedTargetIndex = 0
        }
        updateSelectedTarget()
    }

    function updateSelectedTarget() {
        if (selectedTargetIndex >= 0 && selectedTargetIndex < targetsList.length) {
            var item = targetsList[selectedTargetIndex]
            currentTargetType = item.tipo
            currentEsquemaTipo = item.esquemaTipo
            currentTargetIsClosed = item.isClosed
            currentTargetCanClose = item.canClose
            currentTargetCanReopen = item.canReopen

            // Dates defaults
            if (currentTargetIsClosed) {
                var cData = AppController.getCierre(currentTargetType, currentEsquemaTipo)
                dpFechaCierre.selectedDateString = cData.fecha_cierre || AppController.fechaCierreMes
                dpFechaPago.selectedDateString = cData.fecha_pago || AppController.fechaPago
            } else {
                if (currentTargetType === "Q1") {
                    dpFechaCierre.selectedDateString = AppController.fechaCierreQ1
                } else if (currentTargetType === "Q2") {
                    dpFechaCierre.selectedDateString = AppController.fechaCierreQ2
                } else {
                    dpFechaCierre.selectedDateString = AppController.fechaCierreMes
                }
                dpFechaPago.selectedDateString = AppController.fechaPago
            }
        }
        isValidated = false
        validationResult = null
        statusMsg = ""
    }

    onAboutToShow: {
        anio = AppController.selectedYear
        mes = AppController.selectedMonth
        refreshTargets()
    }

    Connections {
        target: AppController
        function onPeriodClosedChanged() {
            root.refreshTargets()
        }
        function onBatchCloseCompleted(ok, msg) {
            root.refreshTargets()
        }
        function onSelectedMonthChanged() {
            root.mes = AppController.selectedMonth
            root.refreshTargets()
        }
        function onSelectedYearChanged() {
            root.anio = AppController.selectedYear
            root.refreshTargets()
        }
    }

    contentItem: ColumnLayout {
        spacing: 10

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                width: parent.width - 16
                spacing: 12

                // Header Description Banner
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: bannerLayout.implicitHeight + 16
                    radius: 8
                    color: Theme.isDark ? Qt.rgba(245/255, 158/255, 11/255, 0.12) : Qt.rgba(245/255, 158/255, 11/255, 0.08)
                    border.color: Qt.rgba(245/255, 158/255, 11/255, 0.35)
                    border.width: 1

                    RowLayout {
                        id: bannerLayout
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 10

                        Label {
                            text: "🔒"
                            font.pixelSize: 22
                            Layout.alignment: Qt.AlignTop
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Label {
                                text: "Liquidación y Cierre de Período: " + root.monthName + " " + root.anio
                                font.bold: true
                                font.pixelSize: 13
                                color: Theme.textColor
                            }

                            Label {
                                text: "El cierre ejecuta la liquidación batch de todos los empleados del tipo seleccionado, persiste los recibos oficiales, genera el backup y congela las variables en modo solo lectura."
                                font.pixelSize: 11
                                color: Theme.subtextColor
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                    }
                }

                // Target Selector Panel
                SectionPanel {
                    Layout.fillWidth: true
                    title: "1. Selección de Quincena o Período a Liquidar"

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Label {
                                text: "Tipo de Liquidación:"
                                color: Theme.textColor
                                font.pixelSize: 12
                                Layout.preferredWidth: 150
                            }

                            StyledComboBox {
                                id: cbTarget
                                Layout.fillWidth: true
                                model: root.targetsList
                                textRole: "label"
                                currentIndex: root.selectedTargetIndex
                                onActivated: {
                                    root.selectedTargetIndex = currentIndex
                                    root.updateSelectedTarget()
                                }
                            }

                            BadgePill {
                                text: root.selectedTargetIndex >= 0 && root.selectedTargetIndex < root.targetsList.length
                                      ? root.targetsList[root.selectedTargetIndex].statusText
                                      : ""
                                variant: root.currentTargetIsClosed ? "warning" : (root.currentTargetCanClose ? "success" : "secondary")
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Label {
                                text: "Fecha Oficial de Cierre:"
                                color: Theme.textColor
                                font.pixelSize: 12
                                Layout.preferredWidth: 150
                            }

                            StyledDatePicker {
                                id: dpFechaCierre
                                Layout.fillWidth: true
                                enabled: !root.currentTargetIsClosed
                                // Dates feed the calculation: a changed date must be validated again
                                onSelectedDateStringChanged: root.isValidated = false
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Label {
                                text: "Fecha de Pago de Haberes:"
                                color: Theme.textColor
                                font.pixelSize: 12
                                Layout.preferredWidth: 150
                            }

                            StyledDatePicker {
                                id: dpFechaPago
                                Layout.fillWidth: true
                                enabled: !root.currentTargetIsClosed
                                // Dates feed the calculation: a changed date must be validated again
                                onSelectedDateStringChanged: root.isValidated = false
                            }
                        }
                    }
                }

                // Validation & Summary Panel
                SectionPanel {
                    Layout.fillWidth: true
                    title: "2. Validación y Previsualización Batch"

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            StyledButton {
                                text: "🔍 Validar Liquidación de Empleados"
                                variant: "secondary"
                                enabled: !root.currentTargetIsClosed && root.currentTargetCanClose && !root.isProcessing
                                onClicked: {
                                    root.isProcessing = true
                                    var res = AppController.validateBatch(
                                        root.currentEsquemaTipo,
                                        root.currentTargetType,
                                        dpFechaCierre.selectedDateString,
                                        dpFechaPago.selectedDateString
                                    )
                                    root.validationResult = res
                                    root.isValidated = true
                                    root.isProcessing = false
                                }
                            }

                            Label {
                                text: root.currentTargetIsClosed
                                      ? "⚠️ Este período ya se encuentra cerrado. Para recalcular debe reabrirlo."
                                      : (!root.currentTargetCanClose ? "⚠️ Debe cerrar la quincena anterior antes de continuar." : "")
                                color: Theme.accentColor
                                font.pixelSize: 11
                                visible: root.currentTargetIsClosed || !root.currentTargetCanClose
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                            }
                        }

                        // Validation OK Summary
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: summaryLayout.implicitHeight + 16
                            radius: 6
                            visible: root.isValidated && root.validationResult && root.validationResult.valido === true
                            color: Theme.isDark ? Qt.rgba(34/255, 197/255, 94/255, 0.12) : Qt.rgba(34/255, 197/255, 94/255, 0.08)
                            border.color: Qt.rgba(34/255, 197/255, 94/255, 0.4)

                            ColumnLayout {
                                id: summaryLayout
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 4

                                Label {
                                    text: "✅ Validación Exitosa: " + (root.validationResult ? root.validationResult.empleados_procesados : 0) + " empleados listos para liquidar sin errores."
                                    font.bold: true
                                    font.pixelSize: 12
                                    color: Theme.textColor
                                }

                                RowLayout {
                                    spacing: 16
                                    Label {
                                        text: "Total Bruto: $" + (root.validationResult ? Number(root.validationResult.total_remunerativo + root.validationResult.total_no_remunerativo).toLocaleString(Qt.locale(), 'f', 2) : "0")
                                        font.pixelSize: 11
                                        color: Theme.textColor
                                    }
                                    Label {
                                        text: "Total Retenciones: $" + (root.validationResult ? Number(root.validationResult.total_descuentos).toLocaleString(Qt.locale(), 'f', 2) : "0")
                                        font.pixelSize: 11
                                        color: Theme.textColor
                                    }
                                    Label {
                                        text: "Total Neto a Cobrar: $" + (root.validationResult ? Number(root.validationResult.total_neto).toLocaleString(Qt.locale(), 'f', 2) : "0")
                                        font.bold: true
                                        font.pixelSize: 11
                                        color: Theme.accentColor
                                    }
                                }
                            }
                        }

                        // Validation Errors Summary (Blocking)
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.min(Math.max((root.validationResult && root.validationResult.errores_por_empleado ? root.validationResult.errores_por_empleado.length : 0) * 34 + 48, 85), 180)
                            radius: 6
                            visible: root.isValidated && root.validationResult && root.validationResult.valido === false
                            color: Theme.isDark ? Qt.rgba(239/255, 68/255, 68/255, 0.15) : Qt.rgba(239/255, 68/255, 68/255, 0.08)
                            border.color: Qt.rgba(239/255, 68/255, 68/255, 0.4)
                            clip: true

                            ColumnLayout {
                                id: errContentCol
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 6

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Label {
                                        text: "❌ Se encontraron errores bloqueantes en los siguientes empleados:"
                                        font.bold: true
                                        font.pixelSize: 12
                                        color: "#ef4444"
                                        Layout.fillWidth: true
                                    }

                                    Label {
                                        text: (root.validationResult && root.validationResult.errores_por_empleado ? root.validationResult.errores_por_empleado.length : 0) + " empleado(s) con errores"
                                        font.pixelSize: 10
                                        color: "#FCA5A5"
                                    }
                                }

                                ScrollView {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                    ListView {
                                        id: lvErrors
                                        width: parent.width
                                        spacing: 3
                                        model: root.validationResult ? root.validationResult.errores_por_empleado : []
                                        delegate: Rectangle {
                                            width: lvErrors.width - 8
                                            implicitHeight: 30
                                            radius: 4
                                            color: errHover.hovered ? (Theme.isDark ? Qt.rgba(255, 255, 255, 0.08) : Qt.rgba(0, 0, 0, 0.05)) : "transparent"

                                            HoverHandler {
                                                id: errHover
                                            }

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 8
                                                anchors.rightMargin: 8
                                                spacing: 8

                                                Label {
                                                    text: (modelData.tiene_errores_bloqueantes ? "❌ " : "⚠️ ") + "Leg. " + modelData.legajo + " - " + modelData.nombre
                                                    font.pixelSize: 11
                                                    font.bold: true
                                                    color: modelData.tiene_errores_bloqueantes ? "#FCA5A5" : "#FDE68A"
                                                    Layout.fillWidth: true
                                                    elide: Text.ElideRight
                                                }

                                                Label {
                                                    text: modelData.resumen_errores || (modelData.errores ? modelData.errores.join(", ") : "Error")
                                                    font.pixelSize: 11
                                                    color: modelData.tiene_errores_bloqueantes ? "#EF4444" : "#FCD34D"
                                                    elide: Text.ElideRight
                                                    Layout.maximumWidth: 260
                                                }

                                                StyledButton {
                                                    text: "🔍 Detalle"
                                                    variant: "secondary"
                                                    implicitHeight: 22
                                                    implicitWidth: 75
                                                    font.pixelSize: 10
                                                    onClicked: {
                                                        if (modelData.errores_detallados && modelData.errores_detallados.length > 0) {
                                                            batchErrDetailDialog.showErrors(modelData.errores_detallados)
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Validation Warnings Summary (Non-blocking)
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.min(Math.max((root.validationResult && root.validationResult.errores_por_empleado ? root.validationResult.errores_por_empleado.length : 0) * 34 + 48, 85), 180)
                            radius: 6
                            visible: {
                                if (!root.isValidated || !root.validationResult) return false
                                if (root.validationResult.valido !== true) return false
                                var eps = root.validationResult.errores_por_empleado || []
                                return eps.length > 0
                            }
                            color: Theme.isDark ? Qt.rgba(245/255, 158/255, 11/255, 0.12) : Qt.rgba(245/255, 158/255, 11/255, 0.06)
                            border.color: Qt.rgba(245/255, 158/255, 11/255, 0.3)
                            clip: true

                            ColumnLayout {
                                id: warnContentCol
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 6

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Label {
                                        text: "⚠️ Advertencias detectadas (no impiden el cierre):"
                                        font.bold: true
                                        font.pixelSize: 12
                                        color: "#F59E0B"
                                        Layout.fillWidth: true
                                    }

                                    Label {
                                        text: (root.validationResult && root.validationResult.errores_por_empleado ? root.validationResult.errores_por_empleado.length : 0) + " empleado(s) con avisos"
                                        font.pixelSize: 10
                                        color: "#FCD34D"
                                    }
                                }

                                ScrollView {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                    ListView {
                                        id: lvWarnings
                                        width: parent.width
                                        spacing: 3
                                        model: root.validationResult ? root.validationResult.errores_por_empleado : []
                                        delegate: Rectangle {
                                            width: lvWarnings.width - 8
                                            implicitHeight: 30
                                            radius: 4
                                            color: warnHover.hovered ? (Theme.isDark ? Qt.rgba(255, 255, 255, 0.08) : Qt.rgba(0, 0, 0, 0.05)) : "transparent"

                                            HoverHandler {
                                                id: warnHover
                                            }

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 8
                                                anchors.rightMargin: 8
                                                spacing: 8

                                                Label {
                                                    text: "⚠️ Leg. " + modelData.legajo + " - " + modelData.nombre
                                                    font.pixelSize: 11
                                                    font.bold: true
                                                    color: "#FDE68A"
                                                    Layout.fillWidth: true
                                                    elide: Text.ElideRight
                                                }

                                                Label {
                                                    text: modelData.resumen_errores || "Advertencia(s)"
                                                    font.pixelSize: 11
                                                    color: "#FCD34D"
                                                }

                                                StyledButton {
                                                    text: "🔍 Detalle"
                                                    variant: "secondary"
                                                    implicitHeight: 22
                                                    implicitWidth: 75
                                                    font.pixelSize: 10
                                                    onClicked: {
                                                        if (modelData.errores_detallados && modelData.errores_detallados.length > 0) {
                                                            batchErrDetailDialog.showErrors(modelData.errores_detallados)
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Export PDF Folder Section
                SectionPanel {
                    Layout.fillWidth: true
                    title: "3. Exportación Masiva de Recibos PDF (Obligatorio)"
                    visible: !root.currentTargetIsClosed

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Label {
                                text: "Carpeta Destino:"
                                color: Theme.textColor
                                font.pixelSize: 12
                                Layout.preferredWidth: 120
                            }

                            StyledTextField {
                                id: tfExportFolder
                                Layout.fillWidth: true
                                text: root.exportFolder
                                placeholderText: "Debe seleccionar una carpeta para guardar todos los PDFs..."
                                readOnly: true
                            }

                            StyledButton {
                                text: "📁 Explorar..."
                                variant: "secondary"
                                onClicked: {
                                    var folder = AppController.selectFolder("Seleccionar carpeta para exportar recibos PDF", root.exportFolder)
                                    if (folder !== "") {
                                        root.exportFolder = folder
                                    }
                                }
                            }
                        }

                        Label {
                            text: root.exportFolder.trim() === ""
                                  ? "⚠️ Obligatorio: Seleccione una carpeta de destino para generar y archivar los recibos PDF antes de ejecutar el cierre."
                                  : "✅ Carpeta asignada: Se exportarán automáticamente los recibos PDF oficiales de todos los empleados al ejecutar el cierre."
                            color: root.exportFolder.trim() === "" ? "#F59E0B" : "#22C55E"
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }
            }
        }

        // Reminder when validated but folder not selected
        Label {
            text: "⚠️ Falta seleccionar la carpeta de exportación de recibos PDF en el punto 3 para poder confirmar el cierre."
            visible: !root.currentTargetIsClosed && root.isValidated && root.validationResult && root.validationResult.valido === true && root.exportFolder.trim() === ""
            color: "#F59E0B"
            font.pixelSize: 11
            font.bold: true
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        // Status message
        Label {
            text: root.statusMsg
            visible: root.statusMsg !== ""
            color: Theme.accentColor
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        // Action Buttons
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Layout.topMargin: 4

            StyledButton {
                text: "🔓 Reabrir este Cierre"
                variant: "danger"
                visible: root.currentTargetIsClosed && AppController.currentRole === "admin" && root.currentTargetCanReopen
                onClicked: {
                    var ok = AppController.reopenCierre(root.currentTargetType, root.currentEsquemaTipo)
                    if (ok) {
                        root.refreshTargets()
                        root.statusMsg = "Cierre reabierto exitosamente."
                    }
                }
            }

            Item { Layout.fillWidth: true }

            StyledButton {
                text: "Cerrar Ventana"
                variant: "secondary"
                onClicked: root.close()
            }

            StyledButton {
                text: "🔒 Confirmar y Ejecutar Cierre"
                variant: "primary"
                enabled: !root.currentTargetIsClosed &&
                         root.isValidated &&
                         root.validationResult &&
                         root.validationResult.valido === true &&
                         root.exportFolder.trim() !== "" &&
                         !root.isProcessing
                onClicked: {
                    if (root.exportFolder.trim() === "") {
                        root.statusMsg = "⚠️ Debe seleccionar una carpeta para exportar los recibos PDF."
                        return
                    }
                    root.isProcessing = true
                    var res = AppController.executeBatchClose(
                        root.currentEsquemaTipo,
                        root.currentTargetType,
                        dpFechaCierre.selectedDateString,
                        dpFechaPago.selectedDateString,
                        root.exportFolder.trim()
                    )
                    root.isProcessing = false
                    if (res.ok) {
                        root.refreshTargets()
                        root.statusMsg = res.mensaje || "Cierre completado con éxito."
                        root.isValidated = false
                    } else {
                        root.statusMsg = "Error: " + (res.mensaje || "Fallo en el cierre.")
                    }
                }
            }
        }
    }
}
