import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import LiquidacionSueldos 1.0
import "../components"

MasterDetailView {
    id: root

    masterWidth: 380
    masterTitle: "Historial de Recibos"
    masterCountSuffix: "recibos"
    masterModel: AppController.receiptHistoryModel

    property int selectedReceiptId: -1
    property var receiptDetails: null
    property string statusMsg: ""
    property bool statusIsError: false

    property var parsedJson: {
        if (!root.receiptDetails || !root.receiptDetails["datos_json"]) return null
        try {
            return JSON.parse(root.receiptDetails["datos_json"])
        } catch(e) {
            return null
        }
    }

    // The employee model is shared and gets reset by searches in other views: keep
    // the combo showing the employee whose receipts are actually listed.
    Connections {
        target: AppController.employeeModel
        function onCountChanged() { Qt.callLater(root.resyncEmployeeCombo) }
    }

    function resyncEmployeeCombo() {
        var empId = AppController.receiptHistoryModel.employeeId
        if (empId > 0) {
            var idx = cbFilterEmployee.indexOfValue(empId)
            if (cbFilterEmployee.currentIndex !== idx) cbFilterEmployee.currentIndex = idx
        } else if (AppController.employeeModel.count > 0) {
            cbFilterEmployee.currentIndex = 0
            AppController.receiptHistoryModel.employeeId = AppController.employeeModel.idAtRow(0)
        }
    }

    ConfirmDialog {
        id: confirmDeleteReceiptDialog
        title: "🗑️ Eliminar Recibo"
        message: "¿Está seguro de eliminar este recibo del historial? Esta acción no se puede deshacer."
        confirmButtonText: "Sí, Eliminar"
        confirmButtonVariant: "danger"
        onConfirmed: {
            if (root.selectedReceiptId > 0) {
                if (AppController.receiptHistoryModel.removeReceipt(root.selectedReceiptId)) {
                    root.selectedReceiptId = -1
                    root.receiptDetails = null
                    root.statusIsError = false
                    root.statusMsg = "Recibo eliminado del historial."
                } else {
                    root.statusIsError = true
                    root.statusMsg = "No se puede eliminar: el recibo pertenece a un período cerrado. Reabra el cierre para modificarlo."
                }
            }
        }
    }

    Component.onCompleted: {
        if (AppController.employeeModel.count > 0) {
            cbFilterEmployee.currentIndex = 0
            var firstId = AppController.employeeModel.get(0).id
            AppController.receiptHistoryModel.employeeId = firstId
        }
    }

    // ── Master Delegate ─────────────────────────────────────────
    masterDelegate: Component {
        CrudDelegate {
            height: 60
            primaryText: model.periodo || ("Período " + model.mes + "/" + model.anio)
            secondaryText: "Emisión: " + (model.fechaEmision || "N/A")
            badgeText: "#" + model.receiptId
            showAdminActions: false
            valueText: ""

            color: root.selectedReceiptId === model.receiptId ? Theme.selectedBg :
                   (mouseArea.containsMouse ? Theme.hoverBg : Theme.cardBg)
            border.color: root.selectedReceiptId === model.receiptId ? Theme.accentColor : Theme.borderColor

            MouseArea {
                id: mouseArea
                anchors.fill: parent
                hoverEnabled: true
                onClicked: {
                    root.selectedReceiptId = model.receiptId
                    root.receiptDetails = AppController.receiptHistoryModel.getReceipt(model.receiptId)
                }
            }
        }
    }

    // ── Master Footer ───────────────────────────────────────────
    masterFooter: [
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Label {
                text: "Empleado:"
                color: Theme.textColor
                font.pixelSize: 13
            }

            StyledComboBox {
                id: cbFilterEmployee
                Layout.fillWidth: true
                model: AppController.employeeModel
                textRole: "nombre"
                valueRole: "employeeId"
                onActivated: {
                    var empId = currentValue !== undefined ? currentValue : -1
                    AppController.receiptHistoryModel.employeeId = empId
                    root.selectedReceiptId = -1
                    root.receiptDetails = null
                }
            }
        },

        StyledButton {
            Layout.fillWidth: true
            variant: "danger"
            text: "🗑️ Eliminar Recibo"
            visible: AppController.currentRole === "admin"
            enabled: root.selectedReceiptId > 0
            onClicked: {
                if (root.selectedReceiptId > 0) {
                    confirmDeleteReceiptDialog.open()
                }
            }
        }
    ]

    // ══════════════════════════════════════════════════════════════
    // DETAIL CONTENT (Right Panel)
    // ══════════════════════════════════════════════════════════════
    ColumnLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 15

        // Title + Export button
        RowLayout {
            Layout.fillWidth: true

            Label {
                text: root.selectedReceiptId > 0
                      ? "Recibo Histórico #" + root.selectedReceiptId
                      : "Seleccione un recibo del historial"
                font.pixelSize: 18
                font.bold: true
                color: Theme.textColor
            }

            Item { Layout.fillWidth: true }

            StyledButton {
                variant: "secondary"
                text: "📄 Exportar PDF"
                visible: root.receiptDetails !== null
                onClicked: {
                    if (root.receiptDetails) {
                        try {
                            var jsonStr = root.receiptDetails["datos_json"]
                            var parsedData = JSON.parse(jsonStr)
                            var empId = root.receiptDetails["empleado_id"] || cbFilterEmployee.currentValue
                            var legajo = root.receiptDetails["legajo"] || (parsedData["empleado"] ? parsedData["empleado"]["legajo"] : parsedData["legajo"]) || empId
                            var defaultName = "recibo_legajo_" + legajo + "_" + root.receiptDetails["mes"] + "_" + root.receiptDetails["anio"] + ".pdf"
                            var savePath = AppController.selectSaveFile("Guardar Recibo de Sueldo PDF", defaultName, "Archivos PDF (*.pdf)")
                            if (savePath === "") return   // cancelled
                            var pdfPath = AppController.exportReceiptPdf(empId, parsedData, savePath)
                            root.statusIsError = (pdfPath === "")
                            root.statusMsg = pdfPath !== "" ? ("Recibo PDF exportado: " + pdfPath) : "Error al generar el PDF. Verifique la carpeta de destino."
                        } catch(e) {
                            root.statusIsError = true
                            root.statusMsg = "Error al parsear datos JSON del recibo."
                        }
                    }
                }
            }
        }

        StatusBanner {
            message: root.statusMsg
            isError: root.statusIsError
            autoDismissMs: 5000
            onDismissed: root.statusMsg = ""
        }

    // Receipt metadata card
    SectionPanel {
        visible: root.receiptDetails !== null

        GridLayout {
            Layout.fillWidth: true
            columns: 4
            rowSpacing: 10
            columnSpacing: 15

            Label { text: "Empleado:"; color: Theme.subtextColor; font.pixelSize: 12 }
            Label {
                text: root.parsedJson && root.parsedJson.empleado ? (root.parsedJson.empleado.nombre_completo + " (Leg. " + (root.parsedJson.empleado.legajo || "-") + ")") : (root.receiptDetails ? (root.receiptDetails["nombre_completo"] || root.receiptDetails["empleado_id"]) : "")
                color: Theme.textColor; font.bold: true; font.pixelSize: 13
            }

            Label { text: "Período:"; color: Theme.subtextColor; font.pixelSize: 12 }
            Label {
                text: root.receiptDetails ? root.receiptDetails["periodo"] : ""
                color: Theme.accentColor; font.bold: true; font.pixelSize: 13
            }

            Label { text: "Fecha Cierre:"; color: Theme.subtextColor; font.pixelSize: 12 }
            Label {
                text: root.parsedJson && root.parsedJson.meta ? (root.parsedJson.meta.fecha_cierre || root.parsedJson.meta.fecha_calculo || "-") : "-"
                color: Theme.textColor; font.pixelSize: 13
            }

            Label { text: "Fecha Pago:"; color: Theme.subtextColor; font.pixelSize: 12 }
            Label {
                text: root.parsedJson && root.parsedJson.meta ? (root.parsedJson.meta.fecha_pago || "-") : "-"
                color: Theme.textColor; font.pixelSize: 13
            }

            Label { text: "Categoría:"; color: Theme.subtextColor; font.pixelSize: 12 }
            Label {
                text: {
                    if (root.parsedJson && root.parsedJson.empleado && root.parsedJson.empleado.categoria_nombre) {
                        var vh = root.parsedJson.empleado.valor_hora || 0
                        return root.parsedJson.empleado.categoria_nombre + (vh > 0 ? (" ($ " + vh + "/hs)") : "")
                    }
                    return "N/A"
                }
                color: Theme.textColor; font.pixelSize: 13
            }

            Label { text: "Neto a Cobrar:"; color: Theme.subtextColor; font.pixelSize: 12 }
            Label {
                text: root.parsedJson && root.parsedJson.totales ? ("$ " + Number(root.parsedJson.totales.neto_a_cobrar).toLocaleString(Qt.locale("es_AR"), 'f', 2)) : "-"
                color: Theme.successColor; font.bold: true; font.pixelSize: 14
            }
        }
    }

        // JSON payload preview
        Label {
            text: "Datos Almacenados (Payload JSON)"
            visible: root.receiptDetails !== null
            font.pixelSize: 14
            font.bold: true
            color: Theme.accentColor
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.receiptDetails !== null
            color: Theme.inputBg
            radius: 6
            border.color: Theme.borderColor

            ScrollView {
                anchors.fill: parent
                anchors.margins: 10
                clip: true

                TextArea {
                    text: root.receiptDetails ? (root.receiptDetails["datos_json_formatted"] || root.receiptDetails["datos_json"]) : ""
                    color: Theme.successColor
                    font.family: "Monospace"
                    font.pixelSize: 12
                    readOnly: true
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
