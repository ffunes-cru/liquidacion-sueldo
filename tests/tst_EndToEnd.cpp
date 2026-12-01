/**
 * @file tst_EndToEnd.cpp
 * @brief End-to-end stability tests on a real (temporary) database file:
 * backup, Excel round trip, batch close with PDF export, schema rename,
 * nested transactions and failure reporting of save operations.
 *
 * All data here is synthetic.
 */

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QTemporaryDir>
#include <QTest>

#include "database/DatabaseManager.h"
#include "engine/LiquidationEngine.h"
#include "services/ExportService.h"

class TestEndToEnd : public QObject
{
    Q_OBJECT

private slots:
    void testBackupOnFileDatabase();
    void testBackupToChosenPathOverwrites();
    void testNestedTransactionRollsBackEverything();
    void testSaveOperationsReportFailure();
    void testFailedCellSaveKeepsChartTotal();
    void testRenameSchemaCascades();
    void testDeleteSchemaAndCategoryWithSoftDeletedEmployee();
    void testSeededFunctionsDoNotReappear();
    void testPercentageBaseVariableIsCaseTolerant();
    void testXlsxRoundTripRemapsCategories();
    void testXlsxReimportUpdatesExistingRows();
    void testBatchCloseExportsOnePdfPerEmployee();
    void testLongReceiptSpansSeveralPages();

private:
    static int countPdfPages(const QString &path);
};

int TestEndToEnd::countPdfPages(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return -1;
    const QByteArray data = f.readAll();
    int pages = 0;
    int pos = 0;
    while ((pos = data.indexOf("/Type /Page", pos)) >= 0) {
        pos += 11;
        // "/Type /Pages" is the page tree node, not a page
        if (pos >= data.size() || data.at(pos) != 's') pages++;
    }
    return pages;
}

void TestEndToEnd::testBackupOnFileDatabase()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath("e2e.db");

    DatabaseManager db(dbPath);
    QVERIFY(db.isOpen());
    QVERIFY(db.saveCategory(0, "Cat Backup", 1234.5) > 0);

    const QString backup = db.createBackup();
    QVERIFY(!backup.isEmpty());
    QVERIFY(QFile::exists(backup));

    // A second backup within the same second must not collide with the first
    const QString backup2 = db.createBackup();
    QVERIFY(!backup2.isEmpty());
    QVERIFY(backup != backup2);
    QVERIFY(QFile::exists(backup2));

    // The live connection keeps working after the backup
    QVERIFY(db.saveCategory(0, "Cat After Backup", 1.0) > 0);
    QCOMPARE(db.listCategories().size(), 2);

    // The backup is a complete, openable database holding the data at backup time
    DatabaseManager restored(backup);
    QVERIFY(restored.isOpen());
    QCOMPARE(restored.listCategories().size(), 1);
    QCOMPARE(restored.listCategories().first().toMap()["nombre"].toString(), QString("Cat Backup"));
}

void TestEndToEnd::testBackupToChosenPathOverwrites()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DatabaseManager db(dir.filePath("e2e.db"));
    QVERIFY(db.isOpen());

    const QString dest = dir.filePath("mi backup.db");
    QCOMPARE(db.createBackup(dest), dest);
    QVERIFY(QFile::exists(dest));

    // Saving again over the same file (confirmed by the user in the dialog) works
    QCOMPARE(db.createBackup(dest), dest);

    // A destination that cannot be written reports failure instead of a fake path
    QVERIFY(db.createBackup(dir.filePath("no_existe/sub/backup.db")).isEmpty());

    // Never overwrite the live database with its own backup
    QVERIFY(db.createBackup(db.databasePath()).isEmpty());
    QVERIFY(db.isOpen());
    QVERIFY(!db.listSchemas().isEmpty());
}

void TestEndToEnd::testNestedTransactionRollsBackEverything()
{
    DatabaseManager db(":memory:");
    int empId = db.saveEmployee(0, "N1", "Emp Nested", "jornal", "JORNAL", 0, "2020-01-01", "");
    QVERIFY(empId > 0);

    QVERIFY(db.transaction());
    QVERIFY(db.addQuincena(empId, "Q2"));              // opens/commits a nested transaction
    QVERIFY(db.saveCategory(0, "Cat Nested", 10.0) > 0);
    QVERIFY(db.rollback());

    // The inner commit must not have ended the outer transaction early
    QCOMPARE(db.listEmployeeQuincenas(empId), QStringList{"Q1"});
    QVERIFY(db.listCategories().isEmpty());

    // And a committed outer transaction keeps everything
    QVERIFY(db.transaction());
    QVERIFY(db.addQuincena(empId, "Q2"));
    QVERIFY(db.commit());
    QCOMPARE(db.listEmployeeQuincenas(empId).size(), 2);
}

void TestEndToEnd::testSaveOperationsReportFailure()
{
    DatabaseManager db(":memory:");

    int c1 = db.saveCell(0, "RECIBO", "uno", "Uno", "", "", "", "1", 10, "MENSUAL", "formula", 0, "", 0, true);
    int c2 = db.saveCell(0, "RECIBO", "dos", "Dos", "", "", "", "2", 20, "MENSUAL", "formula", 0, "", 0, true);
    QVERIFY(c1 > 0 && c2 > 0);
    // Duplicated code in the same schema: insert and update must both fail loudly
    QVERIFY(db.saveCell(0, "RECIBO", "uno", "Otro", "", "", "", "3", 30, "MENSUAL", "formula", 0, "", 0, true) <= 0);
    QVERIFY(db.saveCell(c2, "RECIBO", "uno", "Dos", "", "", "", "2", 20, "MENSUAL", "formula", 0, "", 0, true) <= 0);
    QCOMPARE(db.listCellsBySchema("MENSUAL").size(), 2);

    int g1 = db.saveGlobalVariable(0, "tope", "1", "");
    int g2 = db.saveGlobalVariable(0, "piso", "2", "");
    QVERIFY(g1 > 0 && g2 > 0);
    QVERIFY(db.saveGlobalVariable(0, "tope", "9", "") <= 0);
    QVERIFY(db.saveGlobalVariable(g2, "tope", "9", "") <= 0);

    int k1 = db.saveCategory(0, "A", 1.0);
    int k2 = db.saveCategory(0, "B", 2.0);
    QVERIFY(k1 > 0 && k2 > 0);
    QVERIFY(db.saveCategory(0, "A", 3.0) <= 0);
    QVERIFY(db.saveCategory(k2, "A", 3.0) <= 0);

    int g = db.saveChartCell(0, "Neto", "1", 10, "MENSUAL");
    QVERIFY(g > 0);
    QVERIFY(db.saveChartCell(0, "Neto", "2", 20, "MENSUAL") <= 0);
}

void TestEndToEnd::testFailedCellSaveKeepsChartTotal()
{
    DatabaseManager db(":memory:");
    int total = db.saveCell(0, "RECIBO", "total", "Total", "", "", "", "1", 10, "MENSUAL", "formula", 0, "", 0, true, "", false, true);
    int other = db.saveCell(0, "RECIBO", "otro", "Otro", "", "", "", "2", 20, "MENSUAL", "formula", 0, "", 0, true);
    QVERIFY(total > 0 && other > 0);

    // Failing save that asks to become the chart total must not clear the existing one
    QVERIFY(db.saveCell(other, "RECIBO", "total", "Otro", "", "", "", "2", 20, "MENSUAL", "formula", 0, "", 0, true, "", false, true) <= 0);
    int totals = 0;
    for (const QVariant &c : db.listCellsBySchema("MENSUAL"))
        if (c.toMap()["es_grafico_total"].toInt() == 1) totals++;
    QCOMPARE(totals, 1);

    // A successful one moves the flag
    QVERIFY(db.saveCell(other, "RECIBO", "otro", "Otro", "", "", "", "2", 20, "MENSUAL", "formula", 0, "", 0, true, "", false, true) > 0);
    for (const QVariant &c : db.listCellsBySchema("MENSUAL")) {
        QVariantMap m = c.toMap();
        QCOMPARE(m["es_grafico_total"].toInt(), m["id"].toInt() == other ? 1 : 0);
    }
}

void TestEndToEnd::testRenameSchemaCascades()
{
    DatabaseManager db(":memory:");
    QVERIFY(db.saveSchema("", "VIEJO", "Esquema", "mensual"));
    int fId = db.addSchemaField("VIEJO", "basico", "Básico", "number", "0", 1);
    QVERIFY(fId > 0);
    QVERIFY(db.saveCell(0, "RECIBO", "sueldo", "Sueldo", "", "", "", "basico", 10, "VIEJO", "formula", 0, "", 0, true) > 0);
    QVERIFY(db.saveChartCell(0, "Neto", "sueldo", 10, "VIEJO") > 0);
    int empId = db.saveEmployee(0, "R1", "Emp Rename", "mensual", "VIEJO", 0, "2020-01-01", "");
    QVERIFY(empId > 0);
    QVERIFY(db.setEmployeeFieldValue(empId, fId, "Q1", "5000"));

    QVERIFY(db.saveSchema("VIEJO", "NUEVO", "Esquema Renombrado", "mensual"));

    QVERIFY(db.getSchema("VIEJO").isEmpty());
    QCOMPARE(db.getSchema("NUEVO")["nombre"].toString(), QString("Esquema Renombrado"));
    QCOMPARE(db.getEmployee(empId)["esquema_codigo"].toString(), QString("NUEVO"));
    QCOMPARE(db.listSchemaFields("NUEVO").size(), 1);
    QCOMPARE(db.listCellsBySchema("NUEVO").size(), 1);
    QCOMPARE(db.listChartCellsBySchema("NUEVO").size(), 1);

    LiquidationEngine engine(&db);
    QVariantMap res = engine.processLiquidation(empId, "", "2026-08-31");
    QCOMPARE(res["contexto_final"].toMap()["sueldo"].toDouble(), 5000.0);

    // Renaming onto an existing code is rejected and changes nothing
    QVERIFY(!db.saveSchema("NUEVO", "MENSUAL", "X", "mensual"));
    QCOMPARE(db.getEmployee(empId)["esquema_codigo"].toString(), QString("NUEVO"));
    QCOMPARE(db.listCellsBySchema("NUEVO").size(), 1);
}

void TestEndToEnd::testDeleteSchemaAndCategoryWithSoftDeletedEmployee()
{
    DatabaseManager db(":memory:");
    QVERIFY(db.saveSchema("", "BAJA", "Esquema Baja", "mensual"));
    QVERIFY(db.saveCell(0, "RECIBO", "sueldo", "Sueldo", "", "", "", "100", 10, "BAJA", "formula", 0, "", 0, true) > 0);
    int catId = db.saveCategory(0, "Cat Baja", 10.0);
    int empId = db.saveEmployee(0, "B1", "Emp Baja", "mensual", "BAJA", catId, "2020-01-01", "");
    QVERIFY(empId > 0);

    LiquidationEngine engine(&db);
    QVERIFY(engine.executeBatchClose(1, 2026, "mensual", "M", "2026-01-31", "2026-02-05", "").value("ok").toBool());

    // Employee has receipts -> soft delete; it must not block later clean-up forever
    QVERIFY(db.deleteEmployee(empId));
    QVERIFY(db.listEmployees().isEmpty());
    QVERIFY(db.deleteCategory(catId));
    QVERIFY(db.deleteSchema("BAJA"));
    QVERIFY(db.getSchema("BAJA").isEmpty());
    // The historical receipt survives
    QCOMPARE(db.listReceiptsByEmployee(empId).size(), 1);
}

void TestEndToEnd::testSeededFunctionsDoNotReappear()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath("seed.db");
    {
        DatabaseManager db(dbPath);
        QVariantList funcs = db.listCustomFunctions();
        QCOMPARE(funcs.size(), 3);
        QVERIFY(db.deleteCustomFunction(funcs.first().toMap()["id"].toInt()));
    }
    DatabaseManager reopened(dbPath);
    QCOMPARE(reopened.listCustomFunctions().size(), 2);
}

void TestEndToEnd::testPercentageBaseVariableIsCaseTolerant()
{
    DatabaseManager db(":memory:");
    QVERIFY(db.saveSchema("", "PCT", "Pct", "jornal"));
    int fId = db.addSchemaField("PCT", "BASICO", "Básico", "number", "0", 1);
    int empId = db.saveEmployee(0, "P1", "Emp Pct", "jornal", "PCT", 0, "2020-01-01", "");
    QVERIFY(db.addQuincena(empId, "Q2"));
    QVERIFY(db.setEmployeeFieldValue(empId, fId, "Q1", "1000"));
    QVERIFY(db.setEmployeeFieldValue(empId, fId, "Q2", "3000"));
    QVERIFY(db.saveCell(0, "RECIBO", "aporte", "Aporte", "", "", "", "", 10, "PCT", "porcentaje", 10.0, "BASICO", 0, true) > 0);
    QVERIFY(db.saveCell(0, "RECIBO", "aporte_mes", "Aporte Mes", "", "", "", "sumar_q('aporte')", 20, "PCT", "formula", 0, "", 0, true) > 0);

    LiquidationEngine engine(&db);
    QVariantMap res = engine.processLiquidation(empId, "Q1", "2026-08-15");
    QVERIFY(!res["tiene_advertencias"].toBool());
    QVariantMap ctx = res["contexto_final"].toMap();
    // The selected quincena and the per-quincena aggregation must agree on the base
    QCOMPARE(ctx["aporte"].toDouble(), 100.0);
    QCOMPARE(ctx["aporte_mes"].toDouble(), 400.0);
}

void TestEndToEnd::testXlsxRoundTripRemapsCategories()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString xlsxPath = dir.filePath("datos.xlsx");

    {
        DatabaseManager src(":memory:");
        // Ids are assigned in creation order (Zeta=1, Alfa=2) but exported sorted by
        // name, and id 1 is then deleted to leave a gap: the worst case for id-based import.
        int borrada = src.saveCategory(0, "Borrada", 1.0);
        int zeta = src.saveCategory(0, "Zeta", 900.0);
        int alfa = src.saveCategory(0, "Alfa", 100.0);
        QVERIFY(src.deleteCategory(borrada));
        QVERIFY(src.saveEmployee(0, "X1", "Emp Zeta", "jornal", "JORNAL", zeta, "2020-01-01", "") > 0);
        QVERIFY(src.saveEmployee(0, "X2", "Emp Alfa", "jornal", "JORNAL", alfa, "2021-01-01", "") > 0);
        QVERIFY(src.addSchemaField("JORNAL", "horas", "Horas", "number", "0", 1) > 0);
        QVERIFY(src.setEmployeeFieldValues(1, "Q1", {{"horas", "88"}}));
        QVERIFY(src.saveCell(0, "RECIBO", "basico", "Básico", "", "", "", "horas * jornal", 10, "JORNAL", "formula", 0, "", 0, true) > 0);
        QVERIFY(src.saveGlobalVariable(0, "tope", "5000", "Tope") > 0);
        QVERIFY(src.saveCustomFunction(0, "doble", "x", "return x * 2;", "Doble") > 0);

        ExportService exporter(&src);
        QCOMPARE(exporter.exportDataXlsx(xlsxPath), xlsxPath);
    }

    DatabaseManager dst(":memory:");
    ExportService importer(&dst);
    QVERIFY(importer.importDataXlsx(xlsxPath));

    QMap<QString, QVariantMap> byLegajo;
    for (const QVariant &e : dst.listEmployees())
        byLegajo[e.toMap()["legajo"].toString()] = e.toMap();
    QCOMPARE(byLegajo.size(), 2);
    QCOMPARE(byLegajo["X1"]["categoria_nombre"].toString(), QString("Zeta"));
    QCOMPARE(byLegajo["X2"]["categoria_nombre"].toString(), QString("Alfa"));

    bool hasDoble = false;
    for (const QVariant &f : dst.listCustomFunctions())
        if (f.toMap()["name"].toString() == "doble") hasDoble = true;
    QVERIFY(hasDoble);

    LiquidationEngine engine(&dst);
    QVariantMap res = engine.processLiquidation(byLegajo["X1"]["id"].toInt(), "Q1", "2026-08-15");
    QCOMPARE(res["contexto_final"].toMap()["basico"].toDouble(), 88.0 * 900.0);
}

void TestEndToEnd::testXlsxReimportUpdatesExistingRows()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString xlsxPath = dir.filePath("datos.xlsx");

    DatabaseManager db(":memory:");
    int catId = db.saveCategory(0, "Oficial", 100.0);
    int cellId = db.saveCell(0, "RECIBO", "basico", "Básico", "", "", "", "1", 10, "MENSUAL", "formula", 0, "", 0, true);
    int gId = db.saveGlobalVariable(0, "tope", "5000", "Tope");
    QVERIFY(catId > 0 && cellId > 0 && gId > 0);

    ExportService service(&db);
    QCOMPARE(service.exportDataXlsx(xlsxPath), xlsxPath);

    // Local edits made after the export...
    QVERIFY(db.saveCategory(catId, "Oficial", 999.0) > 0);
    QVERIFY(db.saveGlobalVariable(gId, "tope", "1", "Tope") > 0);
    QVERIFY(db.saveCell(cellId, "RECIBO", "basico", "Básico", "", "", "", "2", 10, "MENSUAL", "formula", 0, "", 0, true) > 0);

    // ...are replaced by the file's values, without duplicating or failing rows
    QVERIFY(service.importDataXlsx(xlsxPath));
    QCOMPARE(db.listCategories().size(), 1);
    QCOMPARE(db.getCategory(catId)["valor_hora"].toDouble(), 100.0);
    QCOMPARE(db.listGlobalVariables().size(), 1);
    QCOMPARE(db.listGlobalVariables().first().toMap()["valor"].toString(), QString("5000"));
    QCOMPARE(db.listCellsBySchema("MENSUAL").size(), 1);
    QCOMPARE(db.listCellsBySchema("MENSUAL").first().toMap()["formula_monto"].toString(), QString("1"));
    QCOMPARE(db.listCustomFunctions().size(), 3);

    // A file that cannot be read is reported as an error
    QVERIFY(!service.importDataXlsx(dir.filePath("no_existe.xlsx")));
}

void TestEndToEnd::testBatchCloseExportsOnePdfPerEmployee()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString outDir = dir.filePath("recibos");
    QVERIFY(QDir().mkpath(outDir));

    DatabaseManager db(dir.filePath("cierre.db"));
    QVERIFY(db.isOpen());
    QVERIFY(db.saveCell(0, "RECIBO", "sueldo", "Sueldo", "", "", "", "100000", 10, "MENSUAL", "formula", 0, "", 0, true) > 0);
    // Empty, repeated and path-hostile legajos must not collide or escape the folder
    QVERIFY(db.saveEmployee(0, "", "Emp Sin Legajo A", "mensual", "MENSUAL", 0, "2020-01-01", "") > 0);
    QVERIFY(db.saveEmployee(0, "", "Emp Sin Legajo B", "mensual", "MENSUAL", 0, "2020-01-01", "") > 0);
    QVERIFY(db.saveEmployee(0, "A/1", "Emp Barra", "mensual", "MENSUAL", 0, "2020-01-01", "") > 0);
    QVERIFY(db.saveEmployee(0, "DUP", "Emp Dup A", "mensual", "MENSUAL", 0, "2020-01-01", "") > 0);
    QVERIFY(db.saveEmployee(0, "dup", "Emp Dup B", "mensual", "MENSUAL", 0, "2020-01-01", "") > 0);

    LiquidationEngine engine(&db);
    QVariantMap res = engine.executeBatchClose(8, 2026, "mensual", "M", "2026-08-31", "2026-09-05", outDir);
    QVERIFY2(res.value("ok").toBool(), qPrintable(res.value("mensaje").toString()));
    QCOMPARE(res.value("empleados_procesados").toInt(), 5);
    QCOMPARE(res.value("pdfs_exportados").toInt(), 5);
    QCOMPARE(res.value("pdfs_fallidos").toInt(), 0);
    QCOMPARE(QDir(outDir).entryList({"*.pdf"}, QDir::Files).size(), 5);

    // The pre-close backup really exists
    QVERIFY(QFile::exists(res.value("backup_path").toString()));
    QVERIFY(db.isCierreClosed(2026, 8, "M", "mensual"));

    // Closing twice is rejected and leaves a single set of receipts
    QVERIFY(!engine.executeBatchClose(8, 2026, "mensual", "M", "2026-08-31", "2026-09-05", outDir).value("ok").toBool());
    QCOMPARE(db.listReceiptsByEmployee(1).size(), 1);

    // An export folder that does not exist is reported, but the close itself is kept
    QVariantMap res2 = engine.executeBatchClose(9, 2026, "mensual", "M", "2026-09-30", "2026-10-05", dir.filePath("no/existe"));
    QVERIFY(res2.value("ok").toBool());
    QCOMPARE(res2.value("pdfs_exportados").toInt(), 0);
    QCOMPARE(res2.value("pdfs_fallidos").toInt(), 5);
    QVERIFY(res2.value("mensaje").toString().contains("no se pudo exportar"));
}

void TestEndToEnd::testLongReceiptSpansSeveralPages()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    DatabaseManager db(":memory:");
    int empId = db.saveEmployee(0, "L1", "Emp Largo", "mensual", "MENSUAL", 0, "2020-01-01", "");
    QVERIFY(empId > 0);
    QVERIFY(db.saveCell(0, "RECIBO", "c_corto", "Concepto", "", "", "", "1", 1, "MENSUAL", "formula", 0, "", 0, true) > 0);

    LiquidationEngine engine(&db);
    ExportService service(&db);

    const QString shortPdf = dir.filePath("corto.pdf");
    QCOMPARE(service.exportReceiptPdf(engine.processLiquidation(empId, "", "2026-08-31"), db.getCompany(), db.getEmployee(empId), shortPdf), shortPdf);
    QCOMPARE(countPdfPages(shortPdf), 1);

    for (int i = 0; i < 150; ++i) {
        QVERIFY(db.saveCell(0, "RECIBO", QString("c_%1").arg(i), QString("Concepto %1").arg(i), "", "", "",
                            QString::number(i + 1), 10 + i, "MENSUAL", "formula", 0, "", 0, true, "", i < 12) > 0);
    }
    const QString longPdf = dir.filePath("largo.pdf");
    QCOMPARE(service.exportReceiptPdf(engine.processLiquidation(empId, "", "2026-08-31"), db.getCompany(), db.getEmployee(empId), longPdf), longPdf);
    QVERIFY2(countPdfPages(longPdf) >= 2, qPrintable(QString("páginas: %1").arg(countPdfPages(longPdf))));
}

QObject *createTestEndToEnd()
{
    return new TestEndToEnd();
}

#include "tst_EndToEnd.moc"
