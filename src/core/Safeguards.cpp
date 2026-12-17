#include "Safeguards.h"
#include "../db/DatabaseManager.h"
#include "../modules/ModuleSpec.h"
#include <QSettings>
#include <QSqlQuery>
#include <QMap>
#include <algorithm>

namespace Safeguards {

Regime regime() {
    const QString v = QSettings().value("Org/regime", "CSA").toString();
    if (v.contains("original")) return Regime::SqpOriginal;
    if (v.contains("SQP")) return Regime::SqpModified;   // includes the legacy value "CSA with SQP"
    return Regime::CSA;
}

bool sqpInForce() { return regime() != Regime::CSA; }

QString regimeSetting(Regime r) {
    switch (r) {
    case Regime::CSA:         return QStringLiteral("CSA");
    case Regime::SqpModified: return QStringLiteral("CSA with SQP (modified text)");
    case Regime::SqpOriginal: return QStringLiteral("CSA with SQP (original text)");
    }
    return QStringLiteral("CSA");
}

QString regimeText(Regime r) {
    switch (r) {
    case Regime::CSA:         return QStringLiteral("CSA in force (full reporting)");
    case Regime::SqpModified: return QStringLiteral("CSA with modified SQP (GOV/INF/276/Mod.1)");
    case Regime::SqpOriginal: return QStringLiteral("CSA with original SQP (1974 text)");
    }
    return QString();
}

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
        if (r.payload.value("line_status").toString() == "Deleted") continue;   // struck-through line
        const QString code = r.payload.value("element").toString().left(1).toUpper();
        const double w = ModuleCatalog::gramsOf(r.payload);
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
        res.warnings << (regime() == Regime::SqpOriginal
            ? QString("%1 facility notification(s) recorded. Under the original SQP, design information is due "
                      "180 days before nuclear material is introduced; the SQP then ceases to apply.").arg(decisions)
            : QString("%1 facility decision(s) recorded. Under the modified SQP a decision to construct or "
                      "authorise a facility makes the SQP non-operational: notify the IAEA and prepare to "
                      "rescind the SQP.").arg(decisions));

    // Imports above one effective kilogram (SVS-22: advance notification; check the limits)
    for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("sqp_transfer_report")) {
        const QVariantMap &p = r.payload;
        if (p.value("direction").toString() != "Import" || !p.value("stage").toString().startsWith("34(c)")) continue;
        const double ekg = ModuleCatalog::effectiveKilograms(p.value("element").toString(),
                                                             p.value("weight").toDouble() * 1000.0,
                                                             p.value("enrichment").toDouble());
        if (ekg > 1.0)
            res.warnings << QString("Import of %1 ekg on %2 exceeds one effective kilogram: advance notification "
                                    "to the IAEA is required (para. 95).")
                            .arg(QString::number(ekg, 'f', 3), p.value("date").toString());
    }

    for (const EligibilityLine &l : res.lines) {
        if (l.percent() > 100.0) res.state = EligibilityState::NotEligible;
        else if (l.percent() >= 80.0 && res.state == EligibilityState::Eligible) res.state = EligibilityState::Approaching;
    }
    if (res.state == EligibilityState::NotEligible && sqpInForce())
        res.warnings << "The SQP is no longer operational. Inform the IAEA, rescind the SQP by letter, and submit "
                        "the initial report within 30 days of the end of the month in which it is rescinded; "
                        "full CSA reporting then applies.";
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
    const Regime reg = regime();
    const bool sqp = reg != Regime::CSA;
    const bool ap = s.value("Org/apInForce", true).toBool();
    const QDate csaEif = QDate::fromString(s.value("Org/csaEntryIntoForce").toString(), "yyyy-MM-dd");
    QList<Obligation> list;
    auto add = [&](const Obligation &o) { if (o.due.isValid() && o.due.year() == year) list.append(o); };
    auto field = [](const SafeguardsRecord &r, const QString &k) { return r.payload.value(k).toString().trimmed(); };
    auto dateField = [](const SafeguardsRecord &r, const QString &k) {
        return QDate::fromString(r.payload.value(k).toString(), "yyyy-MM-dd");
    };
    auto markDone = [](Obligation &o, const QString &on, const QString &ref) {
        if (on.isEmpty()) return;
        o.submitted = true; o.submittedOn = on; o.reference = ref;
    };

    // ── Additional Protocol ────────────────────────────────────────────────
    if (ap) {
        const QDate eif = QDate::fromString(s.value("Org/apEntryIntoForce").toString(), "yyyy-MM-dd");
        if (eif.isValid())
            add({"AP-INITIAL", "AP", "Initial Article 2 declarations (incl. sites, pre-34(c) and exempted material)",
                 "INFCIRC/540 Art. 3.a — within 180 days of entry into force", eif.addDays(180), "Initial"});

        add({QString("AP-ANNUAL-%1").arg(year), "AP",
             "Annual update of Article 2 declarations (\"no change\" / \"nothing to declare\" where applicable)",
             "INFCIRC/540 Art. 3.b, 3.c, 3.e — by 15 May", QDate(year, 5, 15), QString("Calendar year %1").arg(year - 1)});

        // Quarterly Annex II export declarations due within this calendar year
        for (int k = 0; k < 4; ++k) {
            const int qYear = (k == 0) ? year - 1 : year;
            const int q = (k == 0) ? 4 : k;
            add({QString("AP-Q%1-%2").arg(q).arg(qYear), "AP",
                 QString("Annex II exports — Q%1 %2").arg(q).arg(qYear),
                 "INFCIRC/540 Art. 3.d — within 60 days of quarter end",
                 quarterEnd(qYear, q).addDays(60), QString("Q%1 %2").arg(q).arg(qYear)});
        }

        for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("ap_waste")) {
            const QDate p = dateField(r, "processing_date");
            if (!p.isValid()) continue;
            add({QString("AP-WASTE-%1").arg(r.id), "AP",
                 QString("Planned waste processing — %1").arg(field(r, "location")),
                 "INFCIRC/540 Art. 3.e — 180 days before processing", p.addDays(-180), p.toString("yyyy-MM-dd")});
        }
        for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("ap_mines")) {
            const QDate rq = dateField(r, "request_date");
            if (!rq.isValid()) continue;
            Obligation o{QString("AP-MINE-%1").arg(r.id), "AP",
                         QString("Production of %1 (IAEA request)").arg(field(r, "name")),
                         "INFCIRC/540 Art. 2.a.(v) — within 60 days of the request", rq.addDays(60), rq.toString("yyyy-MM-dd")};
            markDone(o, field(r, "responded"), QString());
            add(o);
        }
        for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("ap_annex2_exports")) {
            const QDate rq = dateField(r, "request_date");
            if (!rq.isValid() || !field(r, "category").startsWith("(b)")) continue;
            Obligation o{QString("AP-A2IMP-%1").arg(r.id), "AP",
                         QString("Confirm Annex II import — %1").arg(field(r, "description")),
                         "INFCIRC/540 Art. 3.g — within 60 days of the request", rq.addDays(60), rq.toString("yyyy-MM-dd")};
            if (field(r, "status") == "Declared") o.submitted = true;
            add(o);
        }
    }

    // ── Initial report and existing locations (CSA or modified SQP) ────────
    if (csaEif.isValid() && reg != Regime::SqpOriginal) {
        const QDate monthEnd = QDate(csaEif.year(), csaEif.month(), 1).addMonths(1).addDays(-1);
        add({sqp ? "SQP-INITIAL" : "CSA-INITIAL", sqp ? "SQP" : "CSA",
             sqp ? "Initial report on nuclear material (IAEA form, Part 1 and Part 2)"
                 : "Initial report on nuclear material (PIL format)",
             "INFCIRC/153 para. 62 — within 30 days of the end of the month of entry into force",
             monthEnd.addDays(30), QString("As of %1").arg(monthEnd.toString("yyyy-MM-dd"))});
        add({sqp ? "SQP-LOF-INITIAL" : "CSA-DESIGN-INITIAL", sqp ? "SQP" : "CSA",
             sqp ? "Information on existing locations outside facilities"
                 : "Design information (DIQ) of existing facilities and LOF information",
             "Subsidiary Arrangements Codes 3.1.1, 3.1.9 — within 60 days of entry into force",
             csaEif.addDays(60), "Initial"});
    }

    // ── Small Quantities Protocol ──────────────────────────────────────────
    if (sqp) {
        const QString md = s.value("Org/sqpAnnualDue", "01-31").toString();
        QDate due = QDate::fromString(QString("%1-%2").arg(year).arg(md), "yyyy-MM-dd");
        if (!due.isValid()) due = QDate(year, 1, 31);
        if (reg == Regime::SqpModified) {
            add({QString("SQP-ANNUAL-%1").arg(year - 1), "SQP",
                 QString("Annual update of the report on nuclear material %1").arg(year - 1),
                 "INFCIRC/153 para. 62; GOV/INF/276/Mod.1 — at least annually",
                 due, QString("Calendar year %1").arg(year - 1)});
            add({QString("SQP-LOF-%1").arg(year), "SQP", "Annual update of location (LOF) information",
                 "INFCIRC/153 para. 49; SVS-22 Table 1 — at least annually", due, QString::number(year)});
        }
        // Exports and imports of the previous year that must be reported (para. 34)
        int reportable = 0, reported = 0;
        for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("sqp_transfer_report")) {
            if (dateField(r, "date").year() != year - 1) continue;
            const bool c34 = field(r, "stage").startsWith("34(c)");
            const bool nuclear = field(r, "purpose") == "Nuclear";
            const bool toNws = field(r, "direction") == "Export"
                               && ModuleCatalog::isNuclearWeaponState(field(r, "country"));
            if (!c34 && (!nuclear || toNws)) continue;
            ++reportable;
            if (!field(r, "reported").isEmpty()) ++reported;
        }
        if (reportable > 0) {
            Obligation o{QString("SQP-TRANSFERS-%1").arg(year - 1), "SQP",
                         QString("Export and import report %1 (%2 transfer(s))").arg(year - 1).arg(reportable),
                         "INFCIRC/153 para. 34; SQP — at least annually (preferably within 30 days)",
                         due, QString("Calendar year %1").arg(year - 1)};
            if (reported == reportable) { o.submitted = true; o.submittedOn = "per transfer"; }
            add(o);
        }
        for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("sqp_facility_notice")) {
            const QString t = field(r, "notice_type");
            QDate d = dateField(r, "decision_date");
            if (t.startsWith("DIQ on preliminary")) d = dateField(r, "construction").addDays(-180);
            else if (t.startsWith("DIQ on as-built") || t.startsWith("Design information before"))
                d = dateField(r, "first_material").addDays(-180);
            Obligation o{QString("SQP-FAC-%1").arg(r.id), "SQP",
                         QString("%1 — %2").arg(t.section(" (", 0, 0), field(r, "facility_name")),
                         "GOV/INF/276/Mod.1; INFCIRC/153 para. 42; SA Code 3.1", d, field(r, "decision_date")};
            markDone(o, field(r, "notified"), QString());
            add(o);
        }
        for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("sqp_lof")) {
            const QDate first = dateField(r, "first_receipt");
            if (field(r, "status") != "Planned" || !first.isValid()) continue;
            Obligation o{QString("SQP-LOF-NEW-%1").arg(r.id), "SQP",
                         QString("Information on new location — %1").arg(field(r, "name")),
                         "SA Code 3.1.10 — at least 180 days before the first receipt of material",
                         first.addDays(-180), first.toString("yyyy-MM-dd")};
            markDone(o, field(r, "last_update"), QString());
            add(o);
        }
        for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("sqp_special_report")) {
            const QDate d = dateField(r, "incident_date");
            Obligation o{QString("SQP-SR-%1").arg(r.id), "SQP",
                         QString("Special report — %1").arg(field(r, "report_type")),
                         "INFCIRC/153 para. 68; SA Code 3.5.1 — within 72 hours", d.addDays(3), d.toString("yyyy-MM-dd")};
            markDone(o, field(r, "report_date"), field(r, "reference"));
            add(o);
        }
    }

    // ── Comprehensive Safeguards Agreement (full reporting) ────────────────
    if (!sqp) {
        QSqlQuery q(QSqlDatabase::database());
        q.exec("SELECT DISTINCT substr(record_date, 1, 7) FROM history WHERE record_date IS NOT NULL ORDER BY 1");
        while (q.next()) {
            const QDate m = QDate::fromString(q.value(0).toString() + "-01", "yyyy-MM-dd");
            if (!m.isValid()) continue;
            add({QString("CSA-ICR-%1").arg(m.toString("yyyy-MM")), "CSA",
                 QString("Inventory Change Report — %1").arg(m.toString("MMMM yyyy")),
                 "INFCIRC/153 para. 63(a); Code 10 — within 30 days after month end",
                 m.addMonths(1).addDays(-1).addDays(30), m.toString("yyyy-MM")});
        }
        // Material balance report with the PIL, after the physical inventory taking (MBR period end)
        const QDate pit = QDate::fromString(s.value("MBR/periodTo").toString(), "yyyy-MM-dd");
        if (pit.isValid())
            add({QString("CSA-MBR-%1").arg(pit.toString("yyyy-MM-dd")), "CSA",
                 QString("Material Balance Report and PIL — PIT %1").arg(pit.toString("yyyy-MM-dd")),
                 "INFCIRC/153 paras. 63(b), 67; SA Code 3.4.2 — within 30 days of the physical inventory",
                 pit.addDays(30), pit.toString("yyyy-MM-dd")});
        for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("csa_diq")) {
            const QString t = field(r, "diq_type");
            const QDate e = dateField(r, "event_date");
            if (!e.isValid()) continue;
            QDate d = e;
            if (t.startsWith("3.1.1")) d = e.addDays(60);
            else if (t.startsWith("3.1.4") || t.startsWith("3.1.5")) d = e.addDays(-180);
            Obligation o{QString("CSA-DIQ-%1").arg(r.id), "CSA",
                         QString("Design information %1 — %2").arg(t.section(" ", 0, 0), field(r, "facility")),
                         "INFCIRC/153 paras. 42–45; Subsidiary Arrangements Code 3.1", d, e.toString("yyyy-MM-dd")};
            markDone(o, field(r, "submitted"), field(r, "reference"));
            add(o);
        }
    }

    for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("csa_special_report")) {
        const QDate d = dateField(r, "incident_date");
        Obligation o{QString("CSA-SR-%1").arg(r.id), "CSA",
                     QString("Special report — %1").arg(field(r, "report_type")),
                     "INFCIRC/153 paras. 68, 97; SA Code 3.5.1 — within 72 hours", d.addDays(3), d.toString("yyyy-MM-dd")};
        markDone(o, field(r, "report_date"), field(r, "reference"));
        add(o);
    }

    for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("csa_transfer")) {
        const QDate d = dateField(r, "ship_date");
        if (!d.isValid() || field(r, "status") == "Cancelled") continue;
        const double ekg = ModuleCatalog::effectiveKilograms(field(r, "element"), r.payload.value("weight").toDouble(),
                                                             r.payload.value("enrichment").toDouble());
        if (ekg <= 1.0) continue;
        const bool exp = field(r, "direction") == "Export";
        QDate due = exp ? (dateField(r, "prep_date").isValid() ? dateField(r, "prep_date") : d).addDays(-14)
                        : (dateField(r, "responsibility_date").isValid() ? dateField(r, "responsibility_date") : d);
        Obligation o{QString("CSA-TR-%1").arg(r.id), "CSA",
                     QString("%1 notification — %2").arg(field(r, "direction"), field(r, "counterpart_state")),
                     exp ? "INFCIRC/153 para. 92 — at least two weeks before preparation for shipping"
                         : "INFCIRC/153 para. 95 — before the State assumes responsibility",
                     due, d.toString("yyyy-MM-dd")};
        markDone(o, field(r, "notified"), field(r, "reference"));
        add(o);
    }

    // ── IAEA communications awaiting a response (all agreements) ───────────
    for (const QString &module : {QString("sqp_correspondence"), QString("csa_correspondence"), QString("ap_correspondence")}) {
        const QString agr = module.left(module.indexOf('_')).toUpper();
        for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords(module)) {
            if (field(r, "status") == "No response required") continue;
            QString note;
            QDate due = ModuleCatalog::responseDue(r.payload, &note);
            if (note == "No response required") continue;
            if (!due.isValid()) due = dateField(r, "received").addDays(14);   // "as soon as possible"
            Obligation o{QString("%1-COR-%2").arg(agr).arg(r.id), agr,
                         QString("Reply to IAEA — %1").arg(field(r, "subject")),
                         field(r, "type") + (note.isEmpty() ? QString() : " — " + note), due, field(r, "received")};
            markDone(o, field(r, "responded"), field(r, "our_ref"));
            if (field(r, "status") == "Closed") o.submitted = true;
            add(o);
        }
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
