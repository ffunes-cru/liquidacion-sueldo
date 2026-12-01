#include "ReceiptHistoryModel.h"
#include "database/DatabaseManager.h"
#include <QJsonDocument>

ReceiptHistoryModel::ReceiptHistoryModel(DatabaseManager *db, QObject *parent)
    : QAbstractListModel(parent), m_db(db) {}

int ReceiptHistoryModel::rowCount(const QModelIndex &parent) const {
  Q_UNUSED(parent);
  return m_data.size();
}

QVariant ReceiptHistoryModel::data(const QModelIndex &index, int role) const {
  if (!index.isValid() || index.row() >= m_data.size())
    return {};
  const QVariantMap &r = m_data[index.row()].toMap();

  switch (role) {
  case IdRole:
    return r["id"];
  case EmpleadoIdRole:
    return r["empleado_id"];
  case EsquemaCodigoRole:
    return r["esquema_codigo"];
  case MesRole:
    return r["mes"];
  case AnioRole:
    return r["anio"];
  case PeriodoRole:
    return r["periodo"];
  case DatosJsonRole:
    return r["datos_json"];
  case FechaEmisionRole:
    return r["fecha_emision"];
  case NombreCompletoRole:
    return r["nombre_completo"];
  case LegajoRole:
    return r["legajo"];
  default:
    return {};
  }
}

QHash<int, QByteArray> ReceiptHistoryModel::roleNames() const {
  return {{IdRole, "receiptId"},
          {EmpleadoIdRole, "empleadoId"},
          {EsquemaCodigoRole, "esquemaCodigo"},
          {MesRole, "mes"},
          {AnioRole, "anio"},
          {PeriodoRole, "periodo"},
          {DatosJsonRole, "datosJson"},
          {FechaEmisionRole, "fechaEmision"},
          {NombreCompletoRole, "nombreCompleto"},
          {LegajoRole, "legajo"}};
}

int ReceiptHistoryModel::employeeId() const { return m_employeeId; }

void ReceiptHistoryModel::setEmployeeId(int empId) {
  if (m_employeeId == empId)
    return;
  m_employeeId = empId;
  emit employeeIdChanged();
  refresh();
}

int ReceiptHistoryModel::count() const { return m_data.size(); }

void ReceiptHistoryModel::refresh() {
  beginResetModel();
  if (m_employeeId > 0) {
    m_data = m_db->listReceiptsByEmployee(m_employeeId);
  } else {
    m_data.clear();
  }
  endResetModel();
  emit countChanged();
}

bool ReceiptHistoryModel::removeReceipt(int id) {
  // Official receipts of a closed period can only change by reopening the closing.
  if (m_db->isReceiptOfClosedPeriod(id))
    return false;
  bool ok = m_db->deleteReceipt(id);
  if (ok)
    refresh();
  return ok;
}

QVariantMap ReceiptHistoryModel::getReceipt(int id) const {
  QVariantMap rec = m_db->getReceipt(id);
  if (!rec.isEmpty()) {
    QString raw = rec.value("datos_json").toString();
    rec["datos_json_formatted"] = formatJson(raw);
  }
  return rec;
}

QString ReceiptHistoryModel::formatJson(const QString &rawJson) const {
  if (rawJson.trimmed().isEmpty())
    return QString();
  QJsonDocument doc = QJsonDocument::fromJson(rawJson.toUtf8());
  if (doc.isNull())
    return rawJson;
  return QString::fromUtf8(doc.toJson(QJsonDocument::Indented));
}
