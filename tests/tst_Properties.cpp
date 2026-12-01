/**
 * @file tst_Properties.cpp
 * @brief Property-based tests: instead of one hand-picked scenario, each test
 * generates many random scenarios from fixed seeds and checks invariants that
 * must hold in all of them.
 *
 *  - The period closing workflow is checked as a state machine: random sequences
 *    of close / reopen / edit / manual save / delete are run against a tiny
 *    reference model, and after every step the application must agree with it.
 *  - History only ever contains periods before the one being calculated.
 *  - Export -> import into an empty database preserves every liquidation.
 *
 * On failure the message carries the seed and the step trace, which reproduce
 * the case exactly. All data is synthetic.
 */

#include <algorithm>
#include <cmath>

#include <QDate>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>

#include "controllers/AppController.h"
#include "database/DatabaseManager.h"
#include "engine/LiquidationEngine.h"
#include "models/EmployeeVarsModel.h"
#include "models/ReceiptHistoryModel.h"
#include "services/ExportService.h"

namespace {

const int kYear = 2026;

struct Emp {
    int id = 0;
    bool jornal = false;
    QStringList quincenas;   // jornal: its quincenas; mensual: {"M"}
};

struct World {
    QList<Emp> emps;
    int fBasico = 0, fExtra = 0, fHoras = 0, fPremio = 0;
};

QString num(QRandomGenerator &rng, int lo, int hi)
{
    return QString::number(rng.bounded(lo, hi + 1));
}

// Random but always-valid payroll set-up: both liquidation types, formulas using
// fields, categories, a percentage concept, quincena aggregation and history.
World buildWorld(DatabaseManager &db, QRandomGenerator &rng)
{
    World w;
    int catA = db.saveCategory(0, "Cat A", rng.bounded(500, 3000));
    int catB = db.saveCategory(0, "Cat B", rng.bounded(500, 3000));
    db.saveGlobalVariable(0, "plus", num(rng, 0, 500), "");

    w.fBasico = db.addSchemaField("MENSUAL", "basico", "Básico", "number", "0", 1);
    w.fExtra = db.addSchemaField("MENSUAL", "extra", "Extra", "number", "0", 2);
    db.saveCell(0, "RECIBO", "sueldo", "Sueldo", "", "", "", "basico + plus", 10, "MENSUAL", "formula", 0, "", 0, true);
    db.saveCell(0, "RECIBO", "adicional", "Adicional", "extra > 0", "", "", "extra * 2", 20, "MENSUAL", "formula", 0, "", 0, true);
    db.saveCell(0, "RECIBO", "total_remunerativo", "Total", "", "", "", "sueldo + adicional", 30, "MENSUAL", "formula", 0, "", 0, true);
    db.saveCell(0, "RECIBO", "aporte", "Aporte", "", "", "", "", 40, "MENSUAL", "porcentaje", 11.0, "total_remunerativo", 0, true);
    db.saveCell(0, "RECIBO", "neto", "Neto", "", "", "", "total_remunerativo - aporte", 50, "MENSUAL", "formula", 0, "", 0, true);
    db.saveCell(0, "RECIBO", "hist", "Historial", "", "", "", "sumar_historial('neto', 100)", 60, "MENSUAL", "formula", 0, "", 0, false);

    w.fHoras = db.addSchemaField("JORNAL", "horas", "Horas", "number", "0", 1);
    w.fPremio = db.addSchemaField("JORNAL", "premio", "Premio", "number", "0", 2);
    db.saveCell(0, "RECIBO", "basico_q", "Básico", "", "horas", "jornal", "horas * jornal", 10, "JORNAL", "formula", 0, "", 0, true);
    db.saveCell(0, "RECIBO", "total_remunerativo", "Total", "", "", "", "basico_q + premio", 20, "JORNAL", "formula", 0, "", 0, true);
    db.saveCell(0, "RECIBO", "neto", "Neto", "", "", "", "total_remunerativo", 30, "JORNAL", "formula", 0, "", 0, true);
    db.saveCell(0, "RECIBO", "mes_total", "Total Mes", "", "", "", "sumar_q('total_remunerativo')", 40, "JORNAL", "formula", 0, "", 0, false);
    db.saveCell(0, "RECIBO", "hist", "Historial", "", "", "", "sumar_historial('neto', 100)", 50, "JORNAL", "formula", 0, "", 0, false);

    const int nM = rng.bounded(1, 4), nJ = rng.bounded(1, 4);
    for (int i = 0; i < nM; ++i) {
        Emp e;
        e.id = db.saveEmployee(0, QString("M%1").arg(i), QString("Emp M%1").arg(i), "mensual", "MENSUAL", 0, "2020-03-10", "");
        e.quincenas = {"M"};
        db.setEmployeeFieldValue(e.id, w.fBasico, "Q1", num(rng, 1000, 900000));
        db.setEmployeeFieldValue(e.id, w.fExtra, "Q1", num(rng, 0, 5000));
        w.emps.append(e);
    }
    for (int i = 0; i < nJ; ++i) {
        Emp e;
        e.jornal = true;
        e.id = db.saveEmployee(0, QString("J%1").arg(i), QString("Emp J%1").arg(i), "jornal", "JORNAL",
                               rng.bounded(2) ? catA : catB, "2019-07-01", "");
        e.quincenas = {"Q1"};
        // The first jornal always has Q2 so the month has two quincenas to close
        if (i == 0 || rng.bounded(2)) {
            db.addQuincena(e.id, "Q2");
            e.quincenas.append("Q2");
        }
        for (const QString &q : e.quincenas) {
            db.setEmployeeFieldValue(e.id, w.fHoras, q, num(rng, 0, 100));
            db.setEmployeeFieldValue(e.id, w.fPremio, q, num(rng, 0, 9000));
        }
        w.emps.append(e);
    }
    return w;
}

QString lastDay(int mes) { return QDate(kYear, mes, QDate(kYear, mes, 1).daysInMonth()).toString("yyyy-MM-dd"); }
QString fechaCierreOf(int mes, const QString &target)
{
    return target == "Q1" ? QDate(kYear, mes, 15).toString("yyyy-MM-dd") : lastDay(mes);
}
QString tipoOf(const QString &target) { return target == "M" ? "mensual" : "jornal"; }
QString labelOf(int mes, const QString &target)
{
    return target == "M" ? QString("Mes %1/%2").arg(mes).arg(kYear)
                         : QString("Mes %1/%2 (%3)").arg(mes).arg(kYear).arg(target);
}
double netoOfJson(const QString &json)
{
    return QJsonDocument::fromJson(json.toUtf8()).object().value("totales").toObject().value("neto_a_cobrar").toDouble();
}

} // namespace

class TestProperties : public QObject
{
    Q_OBJECT

private slots:
    void closingWorkflowIsAStateMachine_data();
    void closingWorkflowIsAStateMachine();
    void historyOnlyContainsEarlierPeriods_data();
    void historyOnlyContainsEarlierPeriods();
    void calculationIsDeterministicAndFinite_data();
    void calculationIsDeterministicAndFinite();
    void xlsxRoundTripPreservesEveryLiquidation_data();
    void xlsxRoundTripPreservesEveryLiquidation();

private:
    static void seeds(int count, quint32 base)
    {
        QTest::addColumn<quint32>("seed");
        for (int i = 0; i < count; ++i)
            QTest::newRow(qPrintable(QString("seed-%1").arg(base + i))) << quint32(base + i);
    }
};

// ════════════════════════════════════════════════════════════════════
// Closing workflow as a state machine
// ════════════════════════════════════════════════════════════════════

void TestProperties::closingWorkflowIsAStateMachine_data() { seeds(8, 1000); }

void TestProperties::closingWorkflowIsAStateMachine()
{
    QFETCH(quint32, seed);
    QRandomGenerator rng(seed);

    DatabaseManager db(":memory:");
    World w = buildWorld(db, rng);
    LiquidationEngine engine(&db);
    AppController app(&db);
    app.setSelectedYear(kYear);

    const QList<int> months = {3, 4};
    const QStringList targets = {"Q1", "Q2", "M"};

    // ── Reference model ──────────────────────────────────────────
    QSet<QString> closed;                       // "mes|target"
    QMap<QString, QString> official;            // "mes|target|empId" -> receipt JSON as closed
    auto key = [](int mes, const QString &t) { return QString("%1|%2").arg(mes).arg(t); };
    auto modelCanClose = [&](int mes, const QString &t) {
        if (closed.contains(key(mes, t))) return false;
        return t != "Q2" || closed.contains(key(mes, "Q1"));
    };
    auto modelCanReopen = [&](int mes, const QString &t) {
        if (!closed.contains(key(mes, t))) return false;
        return t != "Q1" || !closed.contains(key(mes, "Q2"));
    };

    QStringList trace;
    auto fail = [&](const QString &what) {
        return QString("seed %1: %2\n  trace: %3").arg(seed).arg(what, trace.join(" ; "));
    };

    // ── Invariants checked after every step ──────────────────────
    auto checkInvariants = [&]() -> QString {
        for (int mes : months) {
            app.setSelectedMonth(mes);
            bool all = true;
            for (const QString &t : targets) {
                const bool isClosed = closed.contains(key(mes, t));
                all = all && isClosed;
                if (app.isCierreClosed(t, tipoOf(t)) != isClosed)
                    return fail(QString("closed state of %1 differs from model").arg(key(mes, t)));
                if (app.canCloseTarget(t, tipoOf(t)) != modelCanClose(mes, t))
                    return fail(QString("canClose of %1 differs from model").arg(key(mes, t)));
                if (app.canReopenTarget(t, tipoOf(t)) != modelCanReopen(mes, t))
                    return fail(QString("canReopen of %1 differs from model").arg(key(mes, t)));
            }
            if (app.isCurrentPeriodClosed() != all)
                return fail(QString("month %1 fully-closed flag is wrong").arg(mes));

            for (const Emp &e : w.emps) {
                for (const QString &t : e.quincenas) {
                    const QString okey = QString("%1|%2").arg(key(mes, t)).arg(e.id);
                    const QString q = e.jornal ? t : QString();
                    if (closed.contains(key(mes, t))) {
                        QVariantMap res = app.processLiquidation(e.id, q);
                        // Official receipts are immutable while the closing is in force...
                        const int cierreId = db.getCierre(kYear, mes, t, tipoOf(t)).value("id").toInt();
                        const QString stored = db.getReceiptOfCierre(e.id, cierreId).value("datos_json").toString();
                        if (stored != official.value(okey))
                            return fail(QString("official receipt %1 changed after closing").arg(okey));
                        // ...and the preview of a closed period shows exactly that receipt
                        if (!res.value("desde_cierre").toBool())
                            return fail(QString("preview of closed %1 was recalculated").arg(okey));
                        if (res.value("neto_a_cobrar").toDouble() != netoOfJson(stored))
                            return fail(QString("preview of closed %1 differs from the official receipt").arg(okey));
                        // The inputs shown for it are read-only
                        EmployeeVarsModel *vars = app.employeeVarsModel();
                        vars->setEmployeeId(e.id);
                        vars->setQuincena(e.jornal ? t : "Q1");
                        if (!vars->isReadOnly())
                            return fail(QString("inputs of closed %1 are editable").arg(okey));
                    } else if (!engine.closedPeriodResult(e.id, kYear, mes, q).isEmpty()) {
                        // (a real calculation of every open target on every step is
                        // too slow; open periods are calculated by the save/close steps)
                        return fail(QString("open %1 served from a closing").arg(okey));
                    }
                }
            }
        }
        return QString();
    };

    QString err = checkInvariants();
    QVERIFY2(err.isEmpty(), qPrintable(err));

    for (int step = 0; step < 30; ++step) {
        const int mes = months.at(rng.bounded(months.size()));
        const QString t = targets.at(rng.bounded(targets.size()));
        const Emp &e = w.emps.at(rng.bounded(w.emps.size()));
        const QString et = e.quincenas.at(rng.bounded(e.quincenas.size()));
        app.setSelectedMonth(mes);

        switch (rng.bounded(7)) {
        case 0:
        case 1: {   // close
            trace << QString("close %1").arg(key(mes, t));
            const bool expected = modelCanClose(mes, t);
            QVariantMap res = app.executeBatchClose(tipoOf(t), t, fechaCierreOf(mes, t), lastDay(mes), "");
            if (res.value("ok").toBool() != expected)
                QFAIL(qPrintable(fail(QString("close returned %1, model expected %2: %3")
                                          .arg(res.value("ok").toBool()).arg(expected).arg(res.value("mensaje").toString()))));
            if (expected) {
                closed.insert(key(mes, t));
                const int cierreId = res.value("cierre_id").toInt();
                for (const Emp &x : w.emps) {
                    const QString json = db.getReceiptOfCierre(x.id, cierreId).value("datos_json").toString();
                    const bool belongs = x.quincenas.contains(t);
                    if (belongs != !json.isEmpty())
                        QFAIL(qPrintable(fail(QString("closing %1 wrote the wrong set of receipts (emp %2)").arg(key(mes, t)).arg(x.id))));
                    if (belongs)
                        official[QString("%1|%2").arg(key(mes, t)).arg(x.id)] = json;
                }
            }
            break;
        }
        case 2: {   // reopen
            trace << QString("reopen %1").arg(key(mes, t));
            const bool expected = modelCanReopen(mes, t);
            if (app.reopenCierre(t, tipoOf(t)) != expected)
                QFAIL(qPrintable(fail("reopen result differs from model")));
            if (expected) {
                closed.remove(key(mes, t));
                for (const Emp &x : w.emps)
                    official.remove(QString("%1|%2").arg(key(mes, t)).arg(x.id));
            }
            break;
        }
        case 3: {   // edit an input value through the UI model
            trace << QString("edit emp%1 %2 @%3").arg(e.id).arg(et).arg(mes);
            EmployeeVarsModel *vars = app.employeeVarsModel();
            vars->setEmployeeId(e.id);
            vars->setQuincena(e.jornal ? et : "Q1");
            const bool expected = !closed.contains(key(mes, et));
            if (vars->rowCount() == 0)
                QFAIL(qPrintable(fail("no input rows for employee")));
            if (vars->setValue(rng.bounded(vars->rowCount()), num(rng, 0, 5000)) != expected)
                QFAIL(qPrintable(fail("edit accepted/rejected against the model")));
            break;
        }
        case 4: {   // manual "Guardar en Historial" from the preview
            trace << QString("save emp%1 %2 @%3").arg(e.id).arg(et).arg(mes);
            QVariantMap res = app.processLiquidation(e.id, e.jornal ? et : QString());
            const bool expected = !closed.contains(key(mes, et));
            if (res.value("desde_cierre").toBool() == expected || (expected && res.value("tiene_errores_bloqueantes").toBool()))
                QFAIL(qPrintable(fail("preview source (live vs. closing) differs from the model")));
            const int rid = app.persistLiquidation(res, mes, kYear, labelOf(mes, et));
            if ((rid > 0) != expected)
                QFAIL(qPrintable(fail("manual save accepted/rejected against the model")));
            break;
        }
        case 5: {   // delete some receipt from the history view
            QVariantList recs = db.listReceiptsByEmployee(e.id);
            if (recs.isEmpty()) break;
            const QVariantMap rec = recs.at(rng.bounded(recs.size())).toMap();
            trace << QString("delete emp%1 '%2'").arg(e.id).arg(rec.value("periodo").toString());
            bool isOfficial = false;
            for (const QString &q : e.quincenas)
                if (rec.value("periodo").toString() == labelOf(rec.value("mes").toInt(), q)
                    && closed.contains(key(rec.value("mes").toInt(), q)))
                    isOfficial = true;
            if (app.receiptHistoryModel()->removeReceipt(rec.value("id").toInt()) == isOfficial)
                QFAIL(qPrintable(fail("receipt deletion accepted/rejected against the model")));
            break;
        }
        default: {  // change shared master data: must never reach closed receipts
            trace << "change globals/categories";
            const QVariantMap g = db.listGlobalVariables().first().toMap();
            db.saveGlobalVariable(g.value("id").toInt(), "plus", num(rng, 0, 500), "");
            const QVariantMap c = db.listCategories().first().toMap();
            db.saveCategory(c.value("id").toInt(), c.value("nombre").toString(), rng.bounded(500, 3000));
            break;
        }
        }

        err = checkInvariants();
        QVERIFY2(err.isEmpty(), qPrintable(err));
    }
}

// ════════════════════════════════════════════════════════════════════
// History never contains the period being calculated, nor later ones
// ════════════════════════════════════════════════════════════════════

void TestProperties::historyOnlyContainsEarlierPeriods_data() { seeds(5, 2000); }

void TestProperties::historyOnlyContainsEarlierPeriods()
{
    QFETCH(quint32, seed);
    QRandomGenerator rng(seed);

    DatabaseManager db(":memory:");
    World w = buildWorld(db, rng);
    LiquidationEngine engine(&db);

    // Period order: (month, Q1) < (month, Q2); monthly employees have one per month
    auto order = [](int mes, const QString &t) { return mes * 10 + (t == "Q2" ? 2 : 1); };
    QMap<int, QMap<int, double>> netoByEmp;     // empId -> period order -> official neto

    QList<int> months = {1, 2, 3, 4, 5, 6, 7, 8};
    std::shuffle(months.begin(), months.end(), rng);    // closed out of calendar order on purpose
    months = months.mid(0, 4);

    for (int mes : months) {
        for (const QString &t : QStringList{"M", "Q1", "Q2"}) {
            // new inputs every period, so every receipt has a different amount
            for (const Emp &e : w.emps) {
                if (!e.quincenas.contains(t)) continue;
                if (e.jornal) db.setEmployeeFieldValue(e.id, w.fHoras, t, num(rng, 1, 100));
                else db.setEmployeeFieldValue(e.id, w.fBasico, "Q1", num(rng, 1000, 900000));
            }
            QVariantMap res = engine.executeBatchClose(mes, kYear, tipoOf(t), t, fechaCierreOf(mes, t), lastDay(mes), "");
            QVERIFY2(res.value("ok").toBool(), qPrintable(QString("seed %1: %2").arg(seed).arg(res.value("mensaje").toString())));

            for (const Emp &e : w.emps) {
                if (!e.quincenas.contains(t)) continue;
                const QString json = db.getReceiptOfCierre(e.id, res.value("cierre_id").toInt()).value("datos_json").toString();
                const QJsonObject root = QJsonDocument::fromJson(json.toUtf8()).object();

                // The history the closing saw = official netos of strictly earlier periods
                double expected = 0.0;
                const auto &known = netoByEmp[e.id];
                for (auto it = known.begin(); it != known.end(); ++it)
                    if (it.key() < order(mes, t)) expected += it.value();
                QVERIFY2(qFuzzyCompare(1.0 + root.value("hist").toDouble(), 1.0 + expected),
                         qPrintable(QString("seed %1: emp %2 period %3/%4 hist=%5 expected=%6")
                                        .arg(seed).arg(e.id).arg(mes).arg(t).arg(root.value("hist").toDouble(), 0, 'f', 2).arg(expected, 0, 'f', 2)));
                netoByEmp[e.id][order(mes, t)] = netoOfJson(json);
            }
        }
    }

    // Recalculating any period afterwards (open or closed, with every later period
    // already in the database) still sees only what came before it.
    for (int mes = 1; mes <= 9; mes += 2) {
        for (const Emp &e : w.emps) {
            for (const QString &t : e.quincenas) {
                QVariantMap res = engine.processLiquidation(e.id, e.jornal ? t : QString(), fechaCierreOf(mes, t),
                                                            fechaCierreOf(mes, t), lastDay(mes), kYear, mes);
                double expected = 0.0;
                const auto &known = netoByEmp[e.id];
                for (auto it = known.begin(); it != known.end(); ++it)
                    if (it.key() < order(mes, t)) expected += it.value();
                const double hist = res.value("contexto_final").toMap().value("hist").toDouble();
                QVERIFY2(qFuzzyCompare(1.0 + hist, 1.0 + expected),
                         qPrintable(QString("seed %1: recalculation emp %2 period %3/%4 hist=%5 expected=%6")
                                        .arg(seed).arg(e.id).arg(mes).arg(t).arg(hist, 0, 'f', 2).arg(expected, 0, 'f', 2)));
            }
        }
    }
}

// ════════════════════════════════════════════════════════════════════
// Calculation: deterministic, finite, and internally consistent
// ════════════════════════════════════════════════════════════════════

void TestProperties::calculationIsDeterministicAndFinite_data() { seeds(8, 3000); }

void TestProperties::calculationIsDeterministicAndFinite()
{
    QFETCH(quint32, seed);
    QRandomGenerator rng(seed);

    DatabaseManager db(":memory:");
    World w = buildWorld(db, rng);
    LiquidationEngine engine(&db);

    for (const Emp &e : w.emps) {
        double sumOfQuincenas = 0.0;
        for (const QString &t : e.quincenas) {
            const QString q = e.jornal ? t : QString();
            const QVariantMap a = engine.processLiquidation(e.id, q, "2026-05-31");
            const QVariantMap b = engine.processLiquidation(e.id, q, "2026-05-31");
            const QString where = QString("seed %1 emp %2 %3").arg(seed).arg(e.id).arg(t);

            QVERIFY2(!a.value("tiene_errores_bloqueantes").toBool(), qPrintable(where));
            QVERIFY2(a.value("conceptos") == b.value("conceptos"), qPrintable(where + ": same inputs gave different results"));

            const QVariantMap ctx = a.value("contexto_final").toMap();
            for (const QVariant &cv : a.value("conceptos").toList()) {
                const QVariantMap c = cv.toMap();
                const double monto = c.value("monto").toDouble();
                QVERIFY2(std::isfinite(monto), qPrintable(where + ": non-finite amount in " + c.value("codigo").toString()));
                // What a concept shows is what later formulas and the snapshot see
                QVERIFY2(ctx.value(c.value("codigo").toString()).toDouble() == monto,
                         qPrintable(where + ": context and concept disagree on " + c.value("codigo").toString()));
            }
            // neto = total - aporte for monthly; the percentage is rounded to cents
            if (!e.jornal) {
                const double total = ctx.value("total_remunerativo").toDouble();
                const double aporte = ctx.value("aporte").toDouble();
                QVERIFY2(qAbs(aporte - total * 0.11) <= 0.005 + 1e-9, qPrintable(where + ": percentage concept off"));
                QVERIFY2(qFuzzyCompare(1.0 + ctx.value("neto").toDouble(), 1.0 + total - aporte), qPrintable(where));
                QVERIFY2(a.value("neto_a_cobrar").toDouble() == ctx.value("neto").toDouble(), qPrintable(where));
            } else {
                sumOfQuincenas += ctx.value("total_remunerativo").toDouble();
            }
        }
        // The month aggregate equals the sum of the employee's real quincenas, whichever
        // quincena is selected (no invented quincena in the sum).
        if (e.jornal) {
            for (const QString &t : e.quincenas) {
                const QVariantMap ctx = engine.processLiquidation(e.id, t, "2026-05-31").value("contexto_final").toMap();
                QVERIFY2(qFuzzyCompare(1.0 + ctx.value("mes_total").toDouble(), 1.0 + sumOfQuincenas),
                         qPrintable(QString("seed %1 emp %2 %3: mes_total=%4 expected=%5").arg(seed).arg(e.id).arg(t)
                                        .arg(ctx.value("mes_total").toDouble(), 0, 'f', 2).arg(sumOfQuincenas, 0, 'f', 2)));
            }
        }
    }
}

// ════════════════════════════════════════════════════════════════════
// Export -> import preserves every liquidation
// ════════════════════════════════════════════════════════════════════

void TestProperties::xlsxRoundTripPreservesEveryLiquidation_data() { seeds(4, 4000); }

void TestProperties::xlsxRoundTripPreservesEveryLiquidation()
{
    QFETCH(quint32, seed);
    QRandomGenerator rng(seed);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString xlsx = dir.filePath("datos.xlsx");

    QMap<QString, QVariant> before;     // "legajo|quincena" -> conceptos
    {
        DatabaseManager src(":memory:");
        // Burn some category ids first so ids in the file do not match a fresh database
        for (int i = 0, n = rng.bounded(0, 4); i < n; ++i)
            src.deleteCategory(src.saveCategory(0, QString("Tmp %1").arg(i), 1.0));
        World w = buildWorld(src, rng);
        LiquidationEngine engine(&src);
        for (const Emp &e : w.emps)
            for (const QString &t : e.quincenas)
                before[src.getEmployee(e.id).value("legajo").toString() + "|" + t] =
                    engine.processLiquidation(e.id, e.jornal ? t : QString(), "2026-05-31").value("conceptos");
        QCOMPARE(ExportService(&src).exportDataXlsx(xlsx), xlsx);
    }

    DatabaseManager dst(":memory:");
    QVERIFY(ExportService(&dst).importDataXlsx(xlsx));
    LiquidationEngine engine(&dst);

    int compared = 0;
    for (const QVariant &ev : dst.listEmployees()) {
        const QVariantMap emp = ev.toMap();
        const bool jornal = emp.value("tipo_liquidacion").toString() == "jornal";
        const QStringList qs = jornal ? dst.listEmployeeQuincenas(emp.value("id").toInt()) : QStringList{"M"};
        for (const QString &t : qs) {
            const QString k = emp.value("legajo").toString() + "|" + t;
            QVERIFY2(before.contains(k), qPrintable(QString("seed %1: unexpected %2 after import").arg(seed).arg(k)));
            // cell ids differ between databases; amounts per concept code must not
            auto amounts = [](const QVariant &conceptos) {
                QMap<QString, double> m;
                for (const QVariant &c : conceptos.toList())
                    m[c.toMap().value("codigo").toString()] = c.toMap().value("monto").toDouble();
                return m;
            };
            const QVariant after = engine.processLiquidation(emp.value("id").toInt(), jornal ? t : QString(), "2026-05-31").value("conceptos");
            auto show = [](const QMap<QString, double> &m) {
                QStringList parts;
                for (auto it = m.begin(); it != m.end(); ++it)
                    parts << QString("%1=%2").arg(it.key()).arg(it.value(), 0, 'f', 2);
                return parts.join(", ");
            };
            QVERIFY2(amounts(after) == amounts(before.value(k)),
                     qPrintable(QString("seed %1: %2 changed in the round trip\n  before: %3\n  after:  %4")
                                    .arg(seed).arg(k, show(amounts(before.value(k))), show(amounts(after)))));
            ++compared;
        }
    }
    QCOMPARE(compared, int(before.size()));
}

QObject *createTestProperties()
{
    return new TestProperties();
}

#include "tst_Properties.moc"
