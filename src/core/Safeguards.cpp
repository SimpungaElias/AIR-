#include "Safeguards.h"
#include "../db/DatabaseManager.h"
#include "../modules/ModuleSpec.h"
#include <QSettings>
#include <QSqlQuery>
#include <QMap>
#include <algorithm>

namespace Safeguards {

// =============================================================================
// SQP ELIGIBILITY — INFCIRC/153 para. 37 quantity limits
// =============================================================================
namespace {

struct Holding {
    QString element;     // N, E, D, P, T
    double grams = 0;
    double enrichment = -1; // fraction; -1 when unknown
};

constexpr double kNaturalEnrichment = 0.0072;

QList<Holding> holdingsFromInventory(QStringList &warnings) {
    QList<Holding> out;
    int unknownEnrichment = 0;
    QSqlQuery q = DatabaseManager::instance().getLIIEntries();
    while (q.next()) {
        const double elem = q.value("weight_elem").toDouble();
        const double fissile = q.value("weight_fissile").toDouble();
        const double pu = q.value("weight_pu").toDouble();
        QString code = q.value("element").toString().left(1).toUpper();

        if (pu > 0) out.append({"P", pu, -1});
        if (elem <= 0) continue;

        if (code == "T") { out.append({"T", elem, -1}); continue; }
        if (code == "P") continue; // plutonium is taken from the Pu column

        double e = fissile > 0 ? fissile / elem : -1;
        if (code.isEmpty() || !QString("NED").contains(code)) {
            if (e < 0) code = "N";
            else code = e > kNaturalEnrichment + 0.0001 ? "E" : (e < kNaturalEnrichment - 0.0005 ? "D" : "N");
        }
        if (code == "E" && e < 0) ++unknownEnrichment;
        out.append({code, elem, e});
    }
    if (unknownEnrichment > 0)
        warnings << QString("%1 enriched uranium item(s) have no fissile weight; they are counted "
                            "conservatively as 100% enriched.").arg(unknownEnrichment);
    return out;
}

QList<Holding> holdingsFromInitialReport(QStringList &warnings) {
    QList<Holding> out;
    int unknownEnrichment = 0;
    for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("sqp_initial_report")) {
        const QString code = r.payload.value("element").toString().left(1).toUpper();
        const double w = r.payload.value("weight").toDouble();
        const double f = r.payload.value("fissile").toDouble();
        const double pct = r.payload.value("enrichment").toDouble();
        double e = pct > 0 ? pct / 100.0 : (f > 0 && w > 0 ? f / w : -1);
        if (code == "E" && e < 0) ++unknownEnrichment;
        out.append({code, w, e});
    }
    if (unknownEnrichment > 0)
        warnings << QString("%1 enriched uranium holding(s) have no enrichment; they are counted "
                            "conservatively as 100% enriched.").arg(unknownEnrichment);
    return out;
}

} // namespace

EligibilityResult evaluateSqpEligibility(HoldingsSource source) {
    EligibilityResult res;
    QList<Holding> holdings = source == HoldingsSource::PhysicalInventory
            ? holdingsFromInventory(res.warnings)
            : holdingsFromInitialReport(res.warnings);
    res.source = source == HoldingsSource::PhysicalInventory
            ? QStringLiteral("Physical inventory (List of Inventory Items)")
            : QStringLiteral("SQP Initial Report holdings");
    res.holdings = holdings.size();

    double sfmKg = 0, natDepAboveKg = 0, depBelowKg = 0, thKg = 0;
    for (const Holding &h : holdings) {
        const double kg = h.grams / 1000.0;
        if (h.element == "P") { sfmKg += kg; continue; }
        if (h.element == "T") { thKg += kg; continue; }
        double e = h.enrichment;
        if (h.element == "E") {
            if (e < 0) e = 1.0;                         // conservative
            if (e >= 0.2) sfmKg += kg * e;              // para. 37(a)(ii)
            else if (e > kNaturalEnrichment) sfmKg += kg * 5.0 * e * e;  // para. 37(a)(iii)
            else natDepAboveKg += kg;
        } else if (h.element == "D") {
            if (e >= 0 && e <= 0.005) depBelowKg += kg; // para. 37(c)
            else natDepAboveKg += kg;                   // para. 37(b) (conservative if unknown)
        } else {
            natDepAboveKg += kg;                        // natural uranium, para. 37(b)
        }
    }

    res.lines = {
        {"Para. 37(a) — special fissionable material",
         "Pu + U(≥20%) × enrichment + U(<20%) × 5 × enrichment²", sfmKg, 1.0, "kg"},
        {"Para. 37(b) — natural U and depleted U above 0.5%", "Element weight", natDepAboveKg / 1000.0, 10.0, "t"},
        {"Para. 37(c) — depleted U at or below 0.5%", "Element weight", depBelowKg / 1000.0, 20.0, "t"},
        {"Para. 37(d) — thorium", "Element weight", thKg / 1000.0, 20.0, "t"},
    };

    // Facility conditions (an SQP applies only while no material is in a facility)
    for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("csa_facility")) {
        const QString cat = r.payload.value("category").toString();
        const QString st = r.payload.value("status").toString();
        if (cat == "Facility" && (st == "Operating" || st == "Under construction" || st == "Shut down")) {
            res.warnings << QString("Facility %1 (%2) is registered with status '%3'. The SQP does not apply "
                                    "once nuclear material is in a facility.")
                            .arg(r.payload.value("code").toString(), r.payload.value("name").toString(), st);
            if (st == "Operating") res.state = EligibilityState::NotEligible;
        }
    }
    const int decisions = DatabaseManager::instance().getRecords("sqp_facility_notice").size();
    if (decisions > 0)
        res.warnings << QString("%1 facility decision(s) recorded. Under the modified SQP the IAEA must be "
                                "notified, and the protocol ceases to apply when material enters the facility.")
                        .arg(decisions);

    for (const EligibilityLine &l : res.lines) {
        if (l.percent() > 100.0) res.state = EligibilityState::NotEligible;
        else if (l.percent() >= 80.0 && res.state == EligibilityState::Eligible) res.state = EligibilityState::Approaching;
    }
    return res;
}

QString stateText(EligibilityState s) {
    switch (s) {
    case EligibilityState::Eligible:    return QStringLiteral("Within SQP limits");
    case EligibilityState::Approaching: return QStringLiteral("Approaching SQP limits");
    case EligibilityState::NotEligible: return QStringLiteral("SQP limits exceeded");
    }
    return QString();
}

QString resultText(const EligibilityResult &r) {
    if (r.state != EligibilityState::NotEligible) return stateText(r.state);
    bool overLimit = false;
    for (const EligibilityLine &l : r.lines) if (l.percent() > 100.0) overLimit = true;
    if (overLimit) return stateText(r.state);
    return QStringLiteral("SQP not applicable: nuclear material in a facility");
}

// =============================================================================
// REPORTING OBLIGATIONS
// =============================================================================
namespace {

QMap<QString, SafeguardsRecord> submissions() {
    QMap<QString, SafeguardsRecord> map;
    for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("calendar_submission"))
        map.insert(r.payload.value("obligation_id").toString(), r);
    return map;
}

QDate quarterEnd(int year, int quarter) {
    return QDate(year, quarter * 3, 1).addMonths(1).addDays(-1);
}

} // namespace

QList<Obligation> obligationsForYear(int year) {
    QSettings s;
    const bool sqp = s.value("Org/regime", "CSA").toString() == "CSA with SQP";
    const bool ap = s.value("Org/apInForce", true).toBool();
    QList<Obligation> list;

    // ── Additional Protocol ────────────────────────────────────────────────
    if (ap) {
        const QDate eif = QDate::fromString(s.value("Org/apEntryIntoForce").toString(), "yyyy-MM-dd");
        if (eif.isValid() && eif.addDays(180).year() == year)
            list.append({"AP-INITIAL", "AP", "Initial Article 2 declarations",
                         "INFCIRC/540 Art. 3.a — within 180 days of entry into force",
                         eif.addDays(180), "Initial"});

        list.append({QString("AP-ANNUAL-%1").arg(year), "AP", "Annual update of Article 2 declarations",
                     "INFCIRC/540 Art. 3.b, 3.c, 3.e — by 15 May",
                     QDate(year, 5, 15), QString("Calendar year %1").arg(year - 1)});

        // Quarterly Annex II export declarations due within this calendar year
        for (int k = 0; k < 4; ++k) {
            const int qYear = (k == 0) ? year - 1 : year;
            const int q = (k == 0) ? 4 : k;
            list.append({QString("AP-Q%1-%2").arg(q).arg(qYear), "AP",
                         QString("Annex II exports — Q%1 %2").arg(q).arg(qYear),
                         "INFCIRC/540 Art. 3.d — within 60 days of quarter end",
                         quarterEnd(qYear, q).addDays(60), QString("Q%1 %2").arg(q).arg(qYear)});
        }

        for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("ap_waste")) {
            const QDate p = QDate::fromString(r.payload.value("processing_date").toString(), "yyyy-MM-dd");
            if (!p.isValid() || p.addDays(-180).year() != year) continue;
            list.append({QString("AP-WASTE-%1").arg(r.id), "AP",
                         QString("Planned waste processing — %1").arg(r.payload.value("location").toString()),
                         "INFCIRC/540 Art. 3.e — 180 days before processing",
                         p.addDays(-180), p.toString("yyyy-MM-dd")});
        }
    }

    // ── Small Quantities Protocol ──────────────────────────────────────────
    if (sqp) {
        const QString md = s.value("Org/sqpAnnualDue", "01-31").toString();
        QDate due = QDate::fromString(QString("%1-%2").arg(year).arg(md), "yyyy-MM-dd");
        if (!due.isValid()) due = QDate(year, 1, 31);
        list.append({QString("SQP-ANNUAL-%1").arg(year - 1), "SQP",
                     QString("Annual inventory change report %1").arg(year - 1),
                     "GOV/INF/276/Mod.1 — date per Subsidiary Arrangements",
                     due, QString("Calendar year %1").arg(year - 1)});
    }

    // ── Comprehensive Safeguards Agreement (full reporting) ────────────────
    if (!sqp) {
        QSqlQuery q(QSqlDatabase::database());
        q.exec("SELECT DISTINCT substr(record_date, 1, 7) FROM history WHERE record_date IS NOT NULL ORDER BY 1");
        while (q.next()) {
            const QDate m = QDate::fromString(q.value(0).toString() + "-01", "yyyy-MM-dd");
            if (!m.isValid()) continue;
            const QDate due = m.addMonths(1).addDays(-1).addDays(30);
            if (due.year() != year) continue;
            list.append({QString("CSA-ICR-%1").arg(m.toString("yyyy-MM")), "CSA",
                         QString("Inventory Change Report — %1").arg(m.toString("MMMM yyyy")),
                         "INFCIRC/153 para. 63; Code 10 — within 30 days after month end",
                         due, m.toString("yyyy-MM")});
        }
    }

    for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("csa_special_report")) {
        const QDate d = QDate::fromString(r.payload.value("incident_date").toString(), "yyyy-MM-dd");
        if (!d.isValid() || d.year() != year) continue;
        Obligation o{QString("CSA-SR-%1").arg(r.id), "CSA",
                     QString("Special report — %1").arg(r.payload.value("report_type").toString()),
                     "INFCIRC/153 para. 68 — without delay", d, d.toString("yyyy-MM-dd")};
        const QString rd = r.payload.value("report_date").toString();
        if (!rd.isEmpty()) { o.submitted = true; o.submittedOn = rd; o.reference = r.payload.value("reference").toString(); }
        list.append(o);
    }

    for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("csa_transfer")) {
        const QDate d = QDate::fromString(r.payload.value("ship_date").toString(), "yyyy-MM-dd");
        if (!d.isValid() || d.year() != year) continue;
        const double ekg = ModuleCatalog::effectiveKilograms(r.payload.value("element").toString(),
                                                             r.payload.value("weight").toDouble(),
                                                             r.payload.value("enrichment").toDouble());
        if (ekg <= 1.0 || r.payload.value("status").toString() == "Cancelled") continue;
        Obligation o{QString("CSA-TR-%1").arg(r.id), "CSA",
                     QString("%1 notification — %2").arg(r.payload.value("direction").toString(),
                                                          r.payload.value("counterpart_state").toString()),
                     "INFCIRC/153 paras. 92–96 — before the transfer", d, d.toString("yyyy-MM-dd")};
        const QString nd = r.payload.value("notified").toString();
        if (!nd.isEmpty()) { o.submitted = true; o.submittedOn = nd; o.reference = r.payload.value("reference").toString(); }
        list.append(o);
    }

    // Apply recorded submissions
    const QMap<QString, SafeguardsRecord> subs = submissions();
    for (Obligation &o : list) {
        if (o.submitted || !subs.contains(o.id)) continue;
        o.submitted = true;
        o.submittedOn = subs[o.id].payload.value("submitted_on").toString();
        o.reference = subs[o.id].payload.value("reference").toString();
    }

    std::sort(list.begin(), list.end(), [](const Obligation &a, const Obligation &b) { return a.due < b.due; });
    return list;
}

QList<Obligation> upcomingObligations(const QDate &from, int count, const QString &agreement) {
    QList<Obligation> out;
    // Overdue items first (from the previous year as well), then upcoming ones.
    for (int y = from.year() - 1; y <= from.year() + 1 && out.size() < 50; ++y)
        for (const Obligation &o : obligationsForYear(y))
            if (!o.submitted && (agreement.isEmpty() || o.agreement == agreement)) out.append(o);
    std::sort(out.begin(), out.end(), [](const Obligation &a, const Obligation &b) { return a.due < b.due; });
    QList<Obligation> result;
    for (const Obligation &o : out) {
        if (o.due < from.addYears(-1)) continue;
        result.append(o);
        if (result.size() >= count) break;
    }
    return result;
}

ObligationStatus statusOf(const Obligation &o, const QDate &today) {
    if (o.submitted) return ObligationStatus::Submitted;
    if (o.due < today) return ObligationStatus::Overdue;
    if (today.daysTo(o.due) <= 30) return ObligationStatus::DueSoon;
    return ObligationStatus::Upcoming;
}

QString statusText(ObligationStatus s) {
    switch (s) {
    case ObligationStatus::Submitted: return QStringLiteral("Submitted");
    case ObligationStatus::Overdue:   return QStringLiteral("Overdue");
    case ObligationStatus::DueSoon:   return QStringLiteral("Due within 30 days");
    case ObligationStatus::Upcoming:  return QStringLiteral("Upcoming");
    }
    return QString();
}

} // namespace Safeguards
