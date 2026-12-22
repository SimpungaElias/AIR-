#include "Movements.h"
#include "../db/DatabaseManager.h"
#include "../modules/ModuleSpec.h"
#include <QDate>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <algorithm>

namespace Movements {

namespace {

constexpr double kTolerance = 0.0005;   // g: rounding of the entered weights
constexpr double kNaturalU235 = 0.711;  // wt% U-235 in natural uranium

struct Line {
    int id = 0;            // 0: the line being checked
    QString date, mba, code, element;
    double inc = 0, dec = 0, iso = 0;
};

QString mbaKey(const QString &mba) {
    return DatabaseManager::isExternalMba(mba) ? QString() : mba.trimmed().toUpper();
}

QString grams(double g) { return QString::number(g, 'f', 2) + " g"; }

QList<Line> batchLines(const QString &batch, int excludeId) {
    QList<Line> out;
    QSqlQuery q(QSqlDatabase::database());
    q.prepare("SELECT h.id, h.record_date, COALESCE(NULLIF(h.mba, ''), b.mba), h.change_type, "
              "COALESCE(NULLIF(h.element_code, ''), substr(b.element, 1, 1)), h.increase_u, h.decrease_u, "
              "COALESCE(h.weight_iso, 0) FROM history h JOIN batches b ON b.id = h.batch_id "
              "WHERE b.batch_number = ? AND COALESCE(h.origin, '') = '' AND h.id <> ?");
    q.addBindValue(batch.trimmed());
    q.addBindValue(excludeId);
    q.exec();
    while (q.next()) {
        Line l;
        l.id = q.value(0).toInt();
        l.date = q.value(1).toString();
        l.mba = mbaKey(q.value(2).toString());
        l.code = q.value(3).toString().left(2).toUpper();
        l.element = q.value(4).toString().left(1).toUpper();
        l.inc = q.value(5).toDouble();
        l.dec = q.value(6).toDouble();
        l.iso = q.value(7).toDouble();
        out << l;
    }
    return out;
}

// Runs the stock of the batch through its lines in date order (increases
// before decreases on the same day). Returns the first decrease that takes
// an MBA below zero, as a message, or an empty string.
QString balanceProblem(QList<Line> lines, const QString &batch) {
    // Lines without an MBA are counted together with the others.
    const bool perMba = std::all_of(lines.cbegin(), lines.cend(), [](const Line &l) { return !l.mba.isEmpty(); });
    std::stable_sort(lines.begin(), lines.end(), [](const Line &a, const Line &b) {
        if (a.date != b.date) return a.date < b.date;
        const bool ai = a.inc > 0, bi = b.inc > 0;
        if (ai != bi) return ai;
        return a.id != 0 && (b.id == 0 || a.id < b.id);
    });
    QMap<QString, double> stock;
    for (const Line &l : lines) {
        const QString key = perMba ? l.mba : QString();
        const double before = stock.value(key);
        stock[key] = before + l.inc - l.dec;
        if (stock[key] >= -kTolerance) continue;
        const QString where = key.isEmpty() ? QString() : QString(" in MBA %1").arg(key);
        QStringList elsewhere;
        for (auto it = stock.cbegin(); it != stock.cend(); ++it)
            if (it.key() != key && it.value() > kTolerance)
                elsewhere << QString("%1 in MBA %2").arg(grams(it.value()), it.key());
        QString msg = QString("Batch %1 holds %2%3 on %4, so the %5 of %6 on that date would leave %7.")
                          .arg(batch, grams(qMax(0.0, before)), where, l.date, l.code, grams(l.dec),
                               grams(stock[key]));
        if (l.id != 0) msg += QString(" That %1 is an existing ICD line: correct it first, or keep enough of the batch.").arg(l.code);
        if (!elsewhere.isEmpty()) msg += " The batch is held as " + elsewhere.join(", ") + ": check the MBA.";
        return msg;
    }
    return QString();
}

bool registeredMba(const QString &mba) {
    const QString key = mbaKey(mba);
    if (key.isEmpty()) return false;
    for (const QString &m : DatabaseManager::instance().registeredMBAs())
        if (m.trimmed().toUpper() == key) return true;
    return false;
}

} // namespace

double enrichment(double elementGrams, double isotopeGrams) {
    return (elementGrams > 0 && isotopeGrams > 0) ? 100.0 * isotopeGrams / elementGrams : 0.0;
}

QMap<QString, Stock> batchStock(const QString &batch) {
    QMap<QString, Stock> out;
    const QList<Line> lines = batchLines(batch, 0);
    const bool perMba = std::all_of(lines.cbegin(), lines.cend(), [](const Line &l) { return !l.mba.isEmpty(); });
    for (const Line &l : lines) {
        Stock &s = out[perMba ? l.mba : QString()];
        s.element += l.inc - l.dec;
        s.fissile += (l.inc > 0 ? 1.0 : -1.0) * l.iso;
    }
    return out;
}

Result checkIcd(const QMap<QString, QVariant> &data, int excludeId) {
    Result r;
    const QString batch = data.value("batch_number").toString().trimmed();
    const QString code = data.value("change_code").toString().left(2).toUpper();
    const QString element = data.value("element").toString().left(1).toUpper();
    const double weight = data.value("weight_u").toDouble();
    const double iso = data.value("weight_u235").toDouble();
    const QDate date = QDate::fromString(data.value("date").toString(), "yyyy-MM-dd");
    const QString from = data.value("from_mba").toString().trimmed();
    const QString to = data.value("to_mba").toString().trimmed();
    const bool decrease = DatabaseManager::isDecreaseCode(code);
    const bool increase = DatabaseManager::isIncreaseCode(code);

    // ── Errors ───────────────────────────────────────────────────────────
    if (batch.isEmpty()) r.errors << "The batch identity is missing.";
    if (weight <= 0) r.errors << "The element weight must be greater than 0.";
    if (iso > weight + kTolerance) r.errors << "The isotope / fissile weight cannot exceed the element weight.";
    if (!date.isValid()) r.errors << "The date of the inventory change is missing.";
    else if (date > QDate::currentDate())
        r.errors << QString("The date %1 is in the future: an inventory change is recorded when it has taken place.")
                        .arg(date.toString("yyyy-MM-dd"));
    if (!decrease && !increase) r.errors << QString("%1 is not an inventory change code AIR knows.").arg(code);
    if (!mbaKey(from).isEmpty() && mbaKey(from) == mbaKey(to))
        r.errors << QString("The shipper and the receiver are the same MBA (%1).").arg(from);

    QList<Line> lines = batchLines(batch, excludeId);
    if (!batch.isEmpty() && r.errors.isEmpty()) {
        Line l;
        l.date = date.toString("yyyy-MM-dd");
        l.mba = mbaKey(DatabaseManager::instance().resolveIcdMba(data));
        l.code = code;
        l.element = element;
        l.inc = decrease ? 0.0 : weight;
        l.dec = decrease ? weight : 0.0;
        l.iso = iso;
        const bool anyIncrease = std::any_of(lines.cbegin(), lines.cend(), [](const Line &x) { return x.inc > 0; });
        if (decrease && !anyIncrease) {
            r.errors << QString("Batch %1 has no receipt or other increase in the ICD. Record first how it came "
                                "into the MBA (e.g. RD, RF, RS or NP).").arg(batch);
        } else {
            QList<Line> all = lines;
            all << l;
            const QString problem = balanceProblem(all, batch);
            if (!problem.isEmpty()) r.errors << problem;
        }
    }

    // ── Warnings ─────────────────────────────────────────────────────────
    const double enr = enrichment(weight, iso);
    if (element == "E") {
        if (iso <= 0)
            r.warnings << "Enriched uranium is reported with its U-235 weight: enter the isotope weight.";
        else if (enr <= kNaturalU235)
            r.warnings << QString("Enriched uranium must contain more than %1% U-235; this line has %2%. "
                                  "Use N (natural) or D (depleted), or check the weights.")
                              .arg(kNaturalU235).arg(enr, 0, 'f', 3);
    } else if (element == "D" && iso > 0 && enr >= kNaturalU235) {
        r.warnings << QString("Depleted uranium contains less than %1% U-235; this line has %2%. "
                              "Use N or E, or check the weights.").arg(kNaturalU235).arg(enr, 0, 'f', 3);
    } else if (element == "N" && iso > 0 && qAbs(enr - kNaturalU235) > 0.02) {
        r.warnings << QString("Natural uranium contains %1% U-235; this line has %2%. Use E or D, or check the weights.")
                          .arg(kNaturalU235).arg(enr, 0, 'f', 3);
    }
    for (const Line &x : lines)
        if (!x.element.isEmpty() && !element.isEmpty() && x.element != element) {
            r.warnings << QString("Batch %1 was recorded before with element %2, this line has %3. "
                                  "A batch keeps one element: check the batch identity.").arg(batch, x.element, element);
            break;
        }

    if (code == "RF" && registeredMba(from))
        r.warnings << QString("RF is a receipt from abroad, but the shipper %1 is an MBA of this State: use RD.").arg(from);
    if (code == "SF" && registeredMba(to))
        r.warnings << QString("SF is a shipment abroad, but the receiver %1 is an MBA of this State: use SD.").arg(to);
    if (code == "RD" && mbaKey(from).isEmpty())
        r.warnings << "RD is a receipt from another MBA in the State: enter the shipping MBA. For an import use RF.";
    if (code == "SD" && mbaKey(to).isEmpty())
        r.warnings << "SD is a shipment to another MBA in the State: enter the receiving MBA. For an export use SF.";

    if ((code == "RF" || code == "SF") && date.isValid()) {
        const double ekg = ModuleCatalog::effectiveKilograms(element, weight, enr);
        if (ekg > 1.0) {
            const QString direction = code == "SF" ? "Export" : "Import";
            bool notified = false;
            for (const SafeguardsRecord &t : DatabaseManager::instance().getRecords("csa_transfer")) {
                if (t.payload.value("direction").toString() != direction
                    || t.payload.value("status").toString() == "Cancelled") continue;
                const QDate d = QDate::fromString(t.payload.value("ship_date").toString(), "yyyy-MM-dd");
                if (d.isValid() && qAbs(d.daysTo(date)) <= 31) { notified = true; break; }
            }
            if (!notified)
                r.warnings << QString("This %1 is %2 effective kg. Transfers above one effective kilogram are "
                                      "notified to the IAEA in advance (INFCIRC/153 paras. 92-95), but there is no "
                                      "%3 notification in 2.8 within a month of %4.")
                                  .arg(direction.toLower()).arg(ekg, 0, 'f', 3).arg(direction.toLower(),
                                                                                    date.toString("yyyy-MM-dd"));
        }
    }
    return r;
}

int matchingReceipt(int shipmentId) {
    QSqlQuery q(QSqlDatabase::database());
    q.prepare("SELECT r.id FROM history s JOIN history r ON r.batch_id = s.batch_id "
              "WHERE s.id = ? AND s.change_type = 'SD' AND r.change_type = 'RD' AND r.record_date = s.record_date "
              "AND UPPER(TRIM(COALESCE(r.mba, ''))) = UPPER(TRIM(COALESCE(s.to_mba, ''))) "
              "AND ABS(r.increase_u - s.decrease_u) < 0.001 AND COALESCE(r.origin, '') = '' ORDER BY r.id LIMIT 1");
    q.addBindValue(shipmentId);
    return (q.exec() && q.next()) ? q.value(0).toInt() : 0;
}

Result checkIcdDeletion(int id) {
    Result r;
    QSqlQuery q(QSqlDatabase::database());
    q.prepare("SELECT b.batch_number FROM history h JOIN batches b ON b.id = h.batch_id WHERE h.id = ?");
    q.addBindValue(id);
    if (!q.exec() || !q.next()) return r;
    const QString batch = q.value(0).toString();
    const QList<Line> rest = batchLines(batch, id);
    const bool anyIncrease = std::any_of(rest.cbegin(), rest.cend(), [](const Line &x) { return x.inc > 0; });
    const bool anyDecrease = std::any_of(rest.cbegin(), rest.cend(), [](const Line &x) { return x.dec > 0; });
    if (anyDecrease && !anyIncrease) {
        r.errors << QString("This is the only increase of batch %1, and later lines ship or lose the batch. "
                            "Delete or correct those lines first.").arg(batch);
        return r;
    }
    const QString problem = balanceProblem(rest, batch);
    if (!problem.isEmpty()) r.errors << "Without this line: " + problem;
    return r;
}

} // namespace Movements
