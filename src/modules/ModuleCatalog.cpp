#include "ModuleSpec.h"
#include "../db/DatabaseManager.h"
#include "../core/RadioSources.h"
#include "../core/Submissions.h"
#include <QDate>
#include <QMap>
#include <QRegularExpression>
#include <QSettings>
#include <QtMath>

// =============================================================================
// Catalogue of the register-type operations behind the SQP, CSA and AP menus.
// Legal references: INFCIRC/153 (Corr.) — Comprehensive Safeguards Agreement;
// GOV/INF/276/Mod.1 — modified Small Quantities Protocol; INFCIRC/540 (Corr.)
// — Model Additional Protocol; Model Subsidiary Arrangements (General Part).
// Formats and time limits follow IAEA Services Series 21 (Guidance for States
// Implementing Comprehensive Safeguards Agreements and Additional Protocols)
// and Services Series 22 (Safeguards Implementation Practices Guide for States
// with Small Quantities Protocols).
// =============================================================================

namespace {

FieldSpec F(const QString &key, const QString &label, FieldType type = FieldType::Text,
            bool required = false, bool inTable = true, const QStringList &options = {},
            const QString &placeholder = QString(), int decimals = 3) {
    FieldSpec f;
    f.key = key; f.label = label; f.type = type; f.required = required;
    f.inTable = inTable; f.options = options; f.placeholder = placeholder; f.decimals = decimals;
    return f;
}

FieldSpec T(FieldSpec f, const QString &tooltip) { f.tooltip = tooltip; return f; }

QDate dateOf(const QVariantMap &p, const QString &key) {
    return QDate::fromString(p.value(key).toString(), "yyyy-MM-dd");
}

QString elementCode(const QVariantMap &p, const QString &key = "element") {
    return p.value(key).toString().left(1).toUpper();
}

double num(const QVariantMap &p, const QString &key) {
    return p.value(key).toDouble();
}

QString fmt(double v, int decimals = 3) {
    return QString::number(v, 'f', decimals);
}

QString str(const QVariantMap &p, const QString &key) {
    return p.value(key).toString().trimmed();
}

QString iso(const QDate &d) { return d.isValid() ? d.toString("yyyy-MM-dd") : QString("—"); }

bool overdue(const QDate &due) { return due.isValid() && QDate::currentDate() > due; }

const QStringList kStatusDeclaration = {"Draft", "Declared", "Updated", "Withdrawn"};
const QStringList kWeightUnits = {"kg", "g"};

// Fills the element weight from a compound weight when only the compound is
// known (SVS-22 §5.4: report the weight of the element, not the compound).
void completeElementWeight(QVariantMap &p, const QString &weightKey, const QString &compoundKey,
                           const QString &compoundWeightKey) {
    const double cw = num(p, compoundWeightKey);
    const double f = ModuleCatalog::compoundFactor(str(p, compoundKey));
    if (cw > 0 && f > 0 && num(p, weightKey) <= 0)
        p.insert(weightKey, qRound64(cw * f * 1000.0) / 1000.0);
}

// The element named by a compound ("U", "Th", "Pu") must agree with the element code.
QString compoundElementMismatch(const QVariantMap &p, const QString &compoundKey) {
    const QString c = str(p, compoundKey);
    if (c.isEmpty()) return QString();
    const QString e = elementCode(p);
    const bool th = c.contains("% Th"), pu = c.contains("% Pu"), u = c.contains("% U");
    if ((th && e != "T") || (pu && e != "P") || (u && !QString("NEDU").contains(e)))
        return QString("The compound '%1' does not contain the element selected (%2).").arg(c, str(p, "element"));
    return QString();
}

// INFCIRC/153 para. 37 quantity limit test for one quantity (used for AP 2.a.(vii)(b)).
bool exceedsPara37(const QString &code, double kg, double enrichmentPercent) {
    const double e = enrichmentPercent / 100.0;
    if (code == "P") return kg > 1.0;
    if (code == "E") {
        const double ef = e > 0 ? e : 1.0;
        return (ef >= 0.2 ? kg * ef : kg * 5.0 * ef * ef) > 1.0;
    }
    if (code == "T") return kg > 20000.0;
    if (code == "D" && e > 0 && e <= 0.5) return kg > 20000.0;
    return kg > 10000.0;   // natural U, depleted U above 0.5%
}

QString sqpAnnualDueText(int year) {
    QSettings s;
    QDate d = QDate::fromString(QString("%1-%2").arg(year).arg(s.value("Org/sqpAnnualDue", "01-31").toString()),
                                "yyyy-MM-dd");
    if (!d.isValid()) d = QDate(year, 1, 31);
    return d.toString("yyyy-MM-dd");
}

// ── IAEA communications (SVS-22 Tables 3 and 4; SVS-21 §8, §11) ─────────────
struct CommType { QString label; int days; bool asap; bool noResponse; };

QList<CommType> commTypes(const QString &agreement) {
    if (agreement == "AP") return {
        {"Art. 2.c letter — amplification or clarification of a declaration", -1, true, false},
        {"Art. 4.d letter — question or inconsistency to clarify", -1, true, false},
        {"Complementary access notice — Art. 4.b.(i), at least 24 hours", 1, false, false},
        {"Complementary access notice — Art. 4.b.(ii), at least 2 hours", 0, false, false},
        {"Art. 2.a.(v) request — production of an individual mine or plant (60 days)", 60, false, false},
        {"Art. 2.a.(ix)(b) request — confirm an Annex II import (60 days)", 60, false, false},
        {"Art. 2.b.(ii) request — activities functionally related to a site", -1, true, false},
        {"Art. 12 — multiple-entry visa for inspectors (30 days)", 30, false, false},
        {"Art. 11 — inspector designation (objection within 90 days)", 90, false, false},
        {"Reminder letter — overdue AP declaration", -1, true, false},
        {"Art. 10.a/10.b/10.c letter — results and conclusions", -1, false, true},
        {"Other — enter the due date", -1, false, false},
    };
    return {
        {"Request for amplification or clarification of a report (30 days)", 30, false, false},
        {"Amplification or clarification of a special report (immediately)", 0, false, false},
        {"Proposal to designate inspectors (accept within 30 days)", 30, false, false},
        {"Visa request for designated inspectors", -1, true, false},
        {"Reminder letter — overdue report or obligation", -1, true, false},
        {"Request for action (correct a report, receive equipment, nominate a trainee)", -1, true, false},
        {"Notification of an export or import reported by the other State", -1, true, false},
        {"Book inventory statement (respond only if it differs)", -1, true, false},
        {"Notification of an inspection (acknowledge and arrange access)", -1, true, false},
        {"Para. 90(a) statement — results of an inspection", -1, false, true},
        {"Para. 90(b) statement — conclusions drawn by the IAEA", -1, false, true},
        {"Other — enter the due date", -1, false, false},
    };
}

ModuleSpec correspondenceSpec(const QString &key, const QString &agreement, const QString &code) {
    ModuleSpec s;
    s.key = key; s.agreement = agreement; s.code = code;
    s.title = "IAEA Communications and Responses";
    s.legalRef = agreement == "AP"
        ? "INFCIRC/540 Arts. 2.c, 4, 10–12; IAEA Services Series 21 §9–11"
        : "INFCIRC/153 paras. 69, 85, 90; SA Codes 3.4.3, 3.5.3; IAEA Services Series 22 Tables 3–4";
    s.description = "Letters and requests received from the IAEA, the response each one needs and when. "
                    "Items the agreement asks to be answered \"as soon as possible\" are flagged after 14 days.";
    QStringList types;
    for (const CommType &t : commTypes(agreement)) types << t.label;
    s.fields = {
        F("received", "Received on", FieldType::Date, true),
        F("type", "Communication", FieldType::EditableChoice, true, true, types),
        F("iaea_ref", "IAEA reference", FieldType::Text),
        F("subject", "Subject / location concerned", FieldType::Text, true),
        T(F("due", "Due date (if stated)", FieldType::Date, false, false),
          "Leave empty to use the time limit of the communication type."),
        F("responded", "Responded on", FieldType::Date),
        F("our_ref", "Our reference", FieldType::Text),
        F("status", "Status", FieldType::Choice, true, true, {"Open", "Responded", "No response required", "Closed"}),
        F("notes", "Action taken / remarks", FieldType::MultiLine, false, false),
    };
    s.computed = {
        {"Response due", [](const QVariantMap &p) {
             QString note;
             const QDate d = ModuleCatalog::responseDue(p, &note);
             return d.isValid() ? d.toString("yyyy-MM-dd") : note; },
         [](const QVariantMap &p) {
             if (!str(p, "responded").isEmpty() || str(p, "status") != "Open") return false;
             QString note;
             const QDate d = ModuleCatalog::responseDue(p, &note);
             if (d.isValid()) return overdue(d);
             const QDate r = dateOf(p, "received");
             return note.startsWith("As soon") && r.isValid() && r.daysTo(QDate::currentDate()) > 14; }},
    };
    s.check = [](const QVariantMap &p) {
        QStringList w;
        if (str(p, "status") == "Responded" && str(p, "responded").isEmpty())
            w << "Status is 'Responded' but no response date is entered.";
        if (str(p, "type").startsWith("Other") && str(p, "due").isEmpty())
            w << "Enter the due date stated in the IAEA communication.";
        return w;
    };
    return s;
}

// ── Radioactive sources ─────────────────────────────────────────────────────
const QString kRsLegal = QStringLiteral("National regulations on radiation protection and the safety and security of "
                                        "radioactive sources; IAEA GSR Part 3; Code of Conduct on the Safety and "
                                        "Security of Radioactive Sources");

QStringList rsPractices() {
    return {"Industrial radiography", "Fixed industrial gauges", "Portable gauges (moisture / density)", "Well logging",
            "Teletherapy", "Brachytherapy", "Nuclear medicine", "Blood / research irradiator",
            "Industrial irradiator (sterilization)", "Calibration / check sources", "Research and education", "Other"};
}

QStringList rsSourceStatus() {
    return {"In use", "In storage", "Disused", "Returned to supplier", "Exported", "Transferred", "Disposed",
            "Lost or stolen"};
}

QStringList rsMovementTypes() {
    return {"Receipt from a supplier in the State", "Import", "Transfer to another licensee", "Export",
            "Return to the supplier abroad", "Move between sites of the licensee", "Declared disused",
            "Sent to central storage", "Disposal"};
}

// Activity in Bq on the reference date (or on the record date).
double rsActivity(const QVariantMap &p) {
    return RadioSources::toBq(num(p, "activity"), str(p, "unit"));
}

double rsActivityToday(const QVariantMap &p) {
    return RadioSources::decayed(rsActivity(p), str(p, "nuclide"), dateOf(p, "ref_date"), QDate::currentDate());
}

// Category of the source of a record: decayed to today when 'today' (source
// register), else at the activity entered (movements, shipments).
int rsCategory(const QVariantMap &p, bool today = true) {
    const double bq = today ? rsActivityToday(p) : rsActivity(p);
    if (bq <= 0) return 0;
    return RadioSources::category(RadioSources::aOverD(bq, str(p, "nuclide")));
}

QString rsImportExportCompliance(const QVariantMap &p) {
    const int c = rsCategory(p, false);
    if (c == 0) return QStringLiteral("Unknown category: check by hand");
    if (c > 2) return QStringLiteral("OK (national authorization only)");
    const QDate ship = dateOf(p, "shipment"), notified = dateOf(p, "notified");
    const bool exp = str(p, "direction") == "Export";
    if (c == 1 && exp && str(p, "consent_received").isEmpty()) return QStringLiteral("Consent of the importing State missing");
    if (!notified.isValid()) return QStringLiteral("Notification missing (at least 7 days before shipment)");
    if (ship.isValid() && notified.daysTo(ship) < 7) return QStringLiteral("Notified less than 7 days before shipment");
    return QStringLiteral("OK");
}

// A source no longer held in the State (or by anyone).
bool rsGone(const QString &status) {
    return status == "Transferred" || status == "Disposed" || status == "Returned to supplier"
           || status == "Exported" || status == "Lost or stolen";
}

// Sources the register (4.2) shows as held by a licensee.
int rsHeldBy(const QString &licensee) {
    int n = 0;
    for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("rs_source")) {
        if (str(r.payload, "licensee").compare(licensee, Qt::CaseInsensitive) != 0) continue;
        const QString st = str(r.payload, "status");
        if (rsGone(st) && st != "Lost or stolen") continue;
        ++n;
    }
    return n;
}

// The register entry (4.2) of a source serial; id 0 when it is not registered.
SafeguardsRecord rsFindSource(const QString &serial) {
    const QString s = serial.trimmed();
    if (!s.isEmpty())
        for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("rs_source"))
            if (str(r.payload, "source_id").compare(s, Qt::CaseInsensitive) == 0) return r;
    return SafeguardsRecord();
}

QString rsNuclideKey(const QString &n) { return n.trimmed().toUpper().remove('-').remove(' '); }

bool rsIncoming(const QString &type) { return type.startsWith("Import") || type.startsWith("Receipt"); }
bool rsCrossBorder(const QString &type) {
    return type.startsWith("Import") || type.startsWith("Export") || type.startsWith("Return");
}

// The import / export record (4.4) that covers a cross-border movement (4.3):
// same direction, other State and radionuclide, shipment within 14 days.
// Returns its compliance ("OK ..." or the problem), or an empty string.
QString rsNotificationFor(const QVariantMap &p) {
    const QString direction = str(p, "type").startsWith("Import") ? "Import" : "Export";
    const QDate date = dateOf(p, "date");
    for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("rs_import_export")) {
        const QVariantMap &n = r.payload;
        if (str(n, "direction") != direction || str(n, "status") == "Cancelled") continue;
        if (!str(p, "country").isEmpty() && !str(n, "country").isEmpty()
            && str(p, "country").left(2) != str(n, "country").left(2)) continue;
        if (rsNuclideKey(str(n, "nuclide")) != rsNuclideKey(str(p, "nuclide"))) continue;
        const QDate ship = dateOf(n, "shipment");
        if (date.isValid() && ship.isValid() && qAbs(ship.daysTo(date)) > 14) continue;
        return rsImportExportCompliance(n);
    }
    return QString();
}

// What a cross-border movement of a category 1 or 2 source still lacks; empty when covered.
QString rsCrossBorderProblem(const QVariantMap &p) {
    if (!rsCrossBorder(str(p, "type"))) return QString();
    const int c = rsCategory(p, false);
    if (c != 1 && c != 2) return QString();
    const QString link = rsNotificationFor(p);
    if (link.isEmpty())
        return QString("Category %1 source: no %2 record in 4.4 for this shipment (same State and radionuclide, "
                       "shipment within 14 days). Record the notification%3 there.")
            .arg(c).arg(str(p, "type").startsWith("Import") ? "import" : "export",
                        c == 1 ? " and the importing State's consent" : "");
    if (!link.startsWith("OK")) return QString("Category %1 source, 4.4: %2.").arg(c).arg(link);
    return QString();
}

} // namespace

namespace ModuleCatalog {

QStringList elementOptions() {
    return {"N — Natural uranium", "E — Enriched uranium", "D — Depleted uranium",
            "P — Plutonium", "T — Thorium"};
}

QStringList inventoryChangeCodes() {
    return {"RD — Receipt, domestic", "RF — Receipt, foreign", "RS — Receipt at starting point",
            "NP — Nuclear production", "DU — De-exemption (use)", "DQ — De-exemption (quantity)",
            "GA — Accidental gain", "SD — Shipment, domestic", "SF — Shipment, foreign",
            "LN — Nuclear loss", "LD — Measured discard", "LA — Accidental loss",
            "EU — Exemption (use)", "EQ — Exemption (quantity)", "TU — Termination (use)",
            "TW — Termination (waste)"};
}

QStringList fuelCycleActivities() {
    return {"Conversion", "Enrichment", "Fuel fabrication", "Reactors", "Critical facilities",
            "Reprocessing", "Processing of intermediate/high-level waste (Pu, HEU, U-233)",
            "Other fuel-cycle related"};
}

QStringList compoundOptions() {
    // Element fractions from the molar masses (SVS-22 Fig. 5 and App. 2).
    return {"Metal (100% U)", "UO2 (88.1% U)", "U3O8 (84.8% U)", "UO3 (83.2% U)", "UO4 (78.8% U)",
            "ADU (NH4)2U2O7 (76.3% U)", "UF4 (75.8% U)", "UF6 (67.6% U)",
            "Uranyl nitrate UO2(NO3)2 (60.4% U)", "Uranyl nitrate hexahydrate (47.4% U)",
            "Uranyl acetate dihydrate (56.1% U)",
            "Thorium metal (100% Th)", "ThO2 (87.9% Th)", "Thorium nitrate Th(NO3)4 (48.3% Th)",
            "Thorium nitrate pentahydrate (40.7% Th)",
            "Plutonium metal (100% Pu)", "PuO2 (88.2% Pu)"};
}

double compoundFactor(const QString &compound) {
    static const QRegularExpression re("\\(([0-9]+(?:\\.[0-9]+)?)\\s*%");
    const QRegularExpressionMatch m = re.match(compound);
    if (!m.hasMatch()) return 0.0;
    const double pct = m.captured(1).toDouble();
    return (pct > 0 && pct <= 100) ? pct / 100.0 : 0.0;
}

double gramsOf(const QVariantMap &p, const QString &weightKey, const QString &unitKey) {
    const double w = p.value(weightKey).toDouble();
    return p.value(unitKey).toString().trimmed().compare("kg", Qt::CaseInsensitive) == 0 ? w * 1000.0 : w;
}

bool isNuclearWeaponState(const QString &country) {
    const QString c = country.left(2).toUpper();
    return c == "US" || c == "RU" || c == "GB" || c == "FR" || c == "CN";
}

QDate responseDue(const QVariantMap &p, QString *note) {
    const QDate explicitDue = dateOf(p, "due");
    if (explicitDue.isValid()) return explicitDue;
    const QDate received = dateOf(p, "received");
    const QString type = str(p, "type");
    for (const QString &agr : {QString("SQP"), QString("AP")}) {
        for (const CommType &t : commTypes(agr)) {
            if (t.label != type) continue;
            if (t.noResponse) { if (note) *note = "No response required"; return QDate(); }
            if (t.asap) { if (note) *note = "As soon as possible"; return QDate(); }
            if (t.days < 0 || !received.isValid()) { if (note) *note = "Enter the due date"; return QDate(); }
            // With an AP in force, inspector designations are accepted unless rejected within 90 days.
            if (type.startsWith("Proposal to designate") && QSettings().value("Org/apInForce", true).toBool()) {
                if (note) *note = "Accepted unless rejected";
                return received.addDays(90);
            }
            return received.addDays(t.days);
        }
    }
    if (note) *note = "Enter the due date";
    return QDate();
}

double effectiveKilograms(const QString &elementCode, double grams, double enrichmentPercent) {
    const double kg = grams / 1000.0;
    const double e = enrichmentPercent / 100.0;
    const QString c = elementCode.left(1).toUpper();
    if (c == "P") return kg;                       // para. 104(a)
    if (c == "T") return kg * 0.00005;             // para. 104(d)
    if (c == "D") return kg * 0.00005;             // para. 104(d)
    if (e >= 0.01) return kg * e * e;              // para. 104(b)
    if (e > 0.005) return kg * 0.0001;             // para. 104(c)
    if (c == "N") return kg * 0.0001;              // natural uranium, para. 104(c)
    return kg * 0.00005;
}

QStringList keys() {
    return {"sqp_initial_report", "sqp_annual_report", "sqp_transfer_report", "sqp_facility_notice",
            "sqp_exempted", "sqp_lof", "sqp_special_report", "sqp_correspondence",
            "csa_facility", "csa_mba", "csa_kmp", "csa_diq", "csa_special_report", "csa_srd",
            "csa_transfer", "csa_correspondence",
            "ap_rd", "ap_site", "ap_manufacturing", "ap_mines", "ap_source_material",
            "ap_exempted", "ap_waste", "ap_annex2_exports", "ap_plans", "ap_complementary_access",
            "ap_correspondence", "ap_checklist", "ap_functional",
            "rs_authorization", "rs_source", "rs_movement", "rs_import_export", "rs_incident",
            "rs_inventory", "rs_correspondence"};
}

ModuleSpec spec(const QString &key) {
    ModuleSpec s;
    s.key = key;

    // ─────────────────────────────── SQP ───────────────────────────────────
    if (key == "sqp_initial_report") {
        s.agreement = "SQP"; s.code = "1.2"; s.title = "Report on Nuclear Material (Initial Report and Updates)";
        s.legalRef = "INFCIRC/153 paras. 33, 34(c), 62; GOV/INF/276/Mod.1; IAEA Services Series 22 App. 2";
        s.description = "Part 2 of the IAEA form: one line per entry at each location, with the weight of the "
                        "element (kg for T, D and N; g for P and E — use g for small amounts so no line reads 0). "
                        "Keep the register current: for the annual update mark a line Added, Changed or Deleted "
                        "and explain the change in Comments. Material in mining or ore processing is not reported.";
        s.formExport = "IAEA Form (PDF)";
        s.fields = {
            F("as_of_date", "Inventory as of", FieldType::Date, true),
            T(F("location", "Name of location", FieldType::Text, true, true, {}, "e.g. University of X — Chemistry Dept."),
              "A unique name for each location; one Part 2 page is produced per location."),
            T(F("entry_no", "Entry no.", FieldType::Integer, true), "Line number on the location's page (1, 2, 3 …)."),
            F("coordinates", "Coordinates (lat, long)", FieldType::Text, false, false, {}, "e.g. -1.9441, 30.0619"),
            F("owner", "Owner / operator", FieldType::Text, false, false),
            F("material", "General description and use", FieldType::Text, true, true, {}, "e.g. DU shielding of Co-60 teletherapy head"),
            F("items", "Number of items", FieldType::Integer),
            T(F("form", "Type of material", FieldType::EditableChoice, false, true,
              {"Metal", "Alloy", "Oxide powder", "Pellets", "Solution", "Chemical reagent", "Sealed source",
               "Shielding / container", "Counterweight", "Reference / calibration standard", "Other"}),
              "Physical or chemical form; say if it is a sealed source."),
            T(F("compound", "Compound", FieldType::EditableChoice, false, false, compoundOptions()),
              "If only the compound weight is known, select the compound: AIR calculates the element weight."),
            T(F("compound_weight", "Compound weight", FieldType::Decimal, false, false), "In the unit selected below."),
            F("element", "Element", FieldType::Element, true),
            F("weight", "Weight of element", FieldType::Decimal, true),
            F("unit", "Unit", FieldType::Choice, true, true, kWeightUnits),
            F("enrichment", "Enrichment (%)", FieldType::Decimal, false, true, {}, QString(), 4),
            F("isotope", "Isotope", FieldType::Choice, false, true, {"U-235", "U-233"}),
            T(F("line_status", "Line status", FieldType::Choice, true, true,
                {"Initial report", "Unchanged", "Added", "Changed", "Deleted"}),
              "Updates use the same form: deleted lines are struck through, changed lines shaded."),
            F("change_date", "Date of change", FieldType::Date),
            T(F("comments", "Comments", FieldType::MultiLine), "Explain each change, e.g. \"70 g consumed in process\"."),
        };
        s.computed = {
            {"Effective kg", [](const QVariantMap &p) {
                 if (str(p, "line_status") == "Deleted") return QString("— (deleted)");
                 return fmt(effectiveKilograms(elementCode(p), gramsOf(p), num(p, "enrichment")), 5); },
             nullptr},
            {"Change explained", [](const QVariantMap &p) {
                 const QString st = str(p, "line_status");
                 if (st != "Added" && st != "Changed" && st != "Deleted") return QString("—");
                 return str(p, "comments").isEmpty() ? QString("Comment missing") : QString("Yes"); },
             [](const QVariantMap &p) {
                 const QString st = str(p, "line_status");
                 return (st == "Added" || st == "Changed" || st == "Deleted") && str(p, "comments").isEmpty(); }},
        };
        s.complete = [](QVariantMap &p) { completeElementWeight(p, "weight", "compound", "compound_weight"); };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            const QString e = elementCode(p), unit = str(p, "unit");
            if (num(p, "weight") <= 0) w << "The weight of the element is zero. Enter the element weight, or the compound and its weight.";
            if (QString("TDN").contains(e) && unit == "g" && num(p, "weight") >= 1000)
                w << "Thorium, depleted and natural uranium are normally reported in kg.";
            if (QString("PE").contains(e) && unit == "kg")
                w << "Plutonium and enriched uranium are reported in g.";
            if (unit == "kg" && num(p, "weight") > 0 && num(p, "weight") < 0.001)
                w << "Below 1 g in kg would be shown as 0 — report the line in g.";
            if (e == "E" && num(p, "enrichment") <= 0) w << "Enriched uranium needs the enrichment (%).";
            if (e != "E" && num(p, "enrichment") > 0 && e != "D" && e != "N")
                w << "Enrichment applies to uranium only.";
            if (!str(p, "isotope").isEmpty() && e != "E") w << "The isotope (U-235 / U-233) is given for enriched uranium only.";
            const QString st = str(p, "line_status");
            if ((st == "Added" || st == "Changed" || st == "Deleted") && str(p, "comments").isEmpty())
                w << "Explain the change in Comments (e.g. \"70 g consumed in process\", \"discarded in radwaste\").";
            if ((st == "Added" || st == "Changed" || st == "Deleted") && str(p, "change_date").isEmpty())
                w << "Enter the date of the change.";
            const QString mm = compoundElementMismatch(p, "compound");
            if (!mm.isEmpty()) w << mm;
            return w;
        };
    }
    else if (key == "sqp_annual_report") {
        s.agreement = "SQP"; s.code = "1.3"; s.title = "Inventory Changes and Annual Update";
        s.legalRef = "GOV/INF/276/Mod.1; INFCIRC/153 paras. 62–65; IAEA Services Series 22 §5";
        s.description = "Log of every change to the nuclear material inventory during the year (receipts, "
                        "consumption, discards, transfers, discoveries) used to prepare the annual update of the "
                        "report on nuclear material, or a statement that no change occurred.";
        s.fields = {
            F("year", "Reporting year", FieldType::Integer, true),
            F("report_type", "Entry type", FieldType::Choice, true, true, {"Inventory change", "No change statement"}),
            F("change_date", "Date of change", FieldType::Date),
            F("location", "Location", FieldType::Text),
            F("entry_ref", "Report entry no.", FieldType::Text),
            F("change_code", "Change", FieldType::EditableChoice, false, true,
              {"RD — Received from a domestic supplier", "RF — Imported", "GA — Discovered / previously unreported",
               "SD — Shipped to another location in the State", "SF — Exported",
               "LN — Consumed in a process", "LD — Discarded as radioactive waste", "LA — Accidental loss",
               "EU/EQ — Exempted", "DU/DQ — De-exempted", "TU/TW — Safeguards terminated",
               "Moved between locations (no change in State total)"}),
            F("element", "Element", FieldType::Element),
            F("weight", "Element weight", FieldType::Decimal),
            F("unit", "Unit", FieldType::Choice, false, true, kWeightUnits),
            F("enrichment", "Enrichment (%)", FieldType::Decimal, false, true, {}, QString(), 4),
            F("counterpart", "Shipper / receiver", FieldType::Text),
            F("reference", "Document reference", FieldType::Text),
            F("submitted", "Reported to IAEA on", FieldType::Date),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Effective kg", [](const QVariantMap &p) {
                 if (str(p, "report_type") != "Inventory change") return QString("—");
                 return fmt(effectiveKilograms(elementCode(p), gramsOf(p), num(p, "enrichment")), 5); }, nullptr},
            {"Update due", [](const QVariantMap &p) {
                 return sqpAnnualDueText(p.value("year").toInt() + 1); },
             [](const QVariantMap &p) {
                 return str(p, "submitted").isEmpty()
                        && overdue(QDate::fromString(sqpAnnualDueText(p.value("year").toInt() + 1), "yyyy-MM-dd")); }},
        };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            if (str(p, "report_type") == "Inventory change") {
                if (str(p, "change_code").isEmpty()) w << "Select the kind of change.";
                if (num(p, "weight") <= 0) w << "Enter the element weight of the change.";
                if (str(p, "change_code").startsWith("RF") || str(p, "change_code").startsWith("SF"))
                    w << "Imports and exports are also reported on 1.4 Export and Import Reports.";
            }
            return w;
        };
    }
    else if (key == "sqp_transfer_report") {
        s.agreement = "SQP"; s.code = "1.4"; s.title = "Export and Import Reports";
        s.legalRef = "INFCIRC/153 paras. 34(a)–(c), 91–95; GOV/INF/276/Mod.1; IAEA Services Series 22 App. 3";
        s.description = "Exports and imports of nuclear material in the IAEA format. 34(c) material is always "
                        "reported; pre-34(c) material (e.g. ore concentrate) is reported unless it is for a "
                        "specifically non-nuclear purpose; exports to a nuclear-weapon State are reported "
                        "voluntarily. Report at least annually — the IAEA prefers within 30 days.";
        s.formExport = "IAEA Form (PDF)";
        s.fields = {
            F("direction", "Direction", FieldType::Choice, true, true, {"Export", "Import"}),
            T(F("date", "Shipping date (export) / receipt date (import)", FieldType::Date, true),
              "Export: date of shipment. Import: date of receipt in the State."),
            F("country", "Final destination (export) / origin (import)", FieldType::Country, true),
            F("transit", "Intermediate destinations / transit States", FieldType::Text),
            F("other_date", "Est. arrival (export) / shipment from origin (import)", FieldType::Date),
            F("stage", "Material", FieldType::Choice, true, true,
              {"34(c) — nuclear material", "Pre-34(c) — ore concentrate or other source material"}),
            F("purpose", "Purpose", FieldType::Choice, true, true, {"Nuclear", "Specifically non-nuclear"}),
            F("composition", "Chemical composition", FieldType::EditableChoice, false, true, compoundOptions()),
            F("compound_weight", "Compound weight (kg)", FieldType::Decimal, false, false),
            F("element", "Category (element)", FieldType::Element, true),
            F("weight", "Contained element (kg)", FieldType::Decimal, true),
            F("enrichment", "Enrichment (%)", FieldType::Decimal, false, true, {}, QString(), 4),
            F("lot", "Identification / batch-lot", FieldType::Text),
            F("containers", "Shipping containers (no., net / gross kg)", FieldType::Text, false, false),
            T(F("notified", "Advance notification sent on", FieldType::Date, false, false),
              "Required for transfers above one effective kilogram (paras. 92 and 95)."),
            F("reported", "Reported to IAEA on", FieldType::Date),
            F("reference", "Reference", FieldType::Text),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        auto requirement = [](const QVariantMap &p) -> QString {
            const bool exp = str(p, "direction") == "Export";
            if (str(p, "stage").startsWith("34(c)")) return "Report";
            if (str(p, "purpose") != "Nuclear")
                return exp ? "Not under para. 34(a) — AP 2.a.(vi)(b) if > 10 t U / 20 t Th"
                           : "Not under para. 34(b) — AP 2.a.(vi)(c) if > 10 t U / 20 t Th";
            if (exp && ModuleCatalog::isNuclearWeaponState(str(p, "country"))) return "Voluntary (export to an NWS)";
            return exp ? "Report (para. 34(a))" : "Report (para. 34(b))";
        };
        // Successive shipments to/from the same State within three months count together.
        auto aggregateEkg = [](const QVariantMap &p) {
            const QDate d = dateOf(p, "date");
            double total = 0;
            for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("sqp_transfer_report")) {
                const QVariantMap &o = r.payload;
                if (str(o, "direction") != str(p, "direction") || str(o, "country") != str(p, "country")
                    || !str(o, "stage").startsWith("34(c)")) continue;
                const QDate od = dateOf(o, "date");
                if (d.isValid() && od.isValid() && qAbs(od.daysTo(d)) > 92) continue;
                total += effectiveKilograms(elementCode(o), num(o, "weight") * 1000.0, num(o, "enrichment"));
            }
            return total;
        };
        s.computed = {
            {"Effective kg", [](const QVariantMap &p) {
                 return fmt(effectiveKilograms(elementCode(p), num(p, "weight") * 1000.0, num(p, "enrichment")), 5); },
             nullptr},
            {"Reporting", [requirement](const QVariantMap &p) { return requirement(p); }, nullptr},
            {"Report by", [requirement](const QVariantMap &p) {
                 const QDate d = dateOf(p, "date");
                 if (!requirement(p).startsWith("Report") && !requirement(p).startsWith("Voluntary")) return QString("—");
                 if (!str(p, "reported").isEmpty()) return QString("Reported");
                 return d.isValid() ? QString("%1 (preferred); %2 at latest")
                                          .arg(iso(d.addDays(30)), sqpAnnualDueText(d.year() + 1))
                                    : QString("—"); },
             [requirement](const QVariantMap &p) {
                 const QDate d = dateOf(p, "date");
                 return requirement(p).startsWith("Report") && str(p, "reported").isEmpty() && d.isValid()
                        && overdue(QDate::fromString(sqpAnnualDueText(d.year() + 1), "yyyy-MM-dd")); }},
            {"Advance notice", [aggregateEkg](const QVariantMap &p) {
                 if (!str(p, "stage").startsWith("34(c)")) return QString("Not required");
                 const double ekg = aggregateEkg(p);
                 if (ekg <= 1.0) return QString("Not required (%1 ekg)").arg(fmt(ekg, 4));
                 const QString when = str(p, "direction") == "Export"
                     ? "≥ 2 weeks before preparation for shipping (para. 92)"
                     : "before the State assumes responsibility (para. 95)";
                 if (!str(p, "notified").isEmpty()) return QString("Sent %1").arg(str(p, "notified"));
                 return QString("Required — %1 ekg in 3 months; %2").arg(fmt(ekg, 3), when); },
             [aggregateEkg](const QVariantMap &p) {
                 return str(p, "stage").startsWith("34(c)") && str(p, "notified").isEmpty() && aggregateEkg(p) > 1.0; }},
        };
        s.complete = [](QVariantMap &p) { completeElementWeight(p, "weight", "composition", "compound_weight"); };
        s.check = [aggregateEkg](const QVariantMap &p) {
            QStringList w;
            if (num(p, "weight") <= 0) w << "Enter the quantity of contained element (kg), or the composition and compound weight.";
            if (elementCode(p) == "E" && num(p, "enrichment") <= 0) w << "Enriched uranium needs the enrichment (%).";
            if (str(p, "stage").startsWith("Pre-34(c)") && QString("EP").contains(elementCode(p)))
                w << "Enriched uranium and plutonium are always 34(c) nuclear material.";
            const QString mm = compoundElementMismatch(p, "composition");
            if (!mm.isEmpty()) w << mm;
            if (str(p, "direction") == "Import" && str(p, "stage").startsWith("34(c)") && aggregateEkg(p) > 1.0)
                w << "Imports above one effective kilogram need advance notification (para. 95). Check on "
                     "1.1 Eligibility Monitor that the SQP quantity limits are still met.";
            return w;
        };
    }
    else if (key == "sqp_facility_notice") {
        s.agreement = "SQP"; s.code = "1.5"; s.title = "Facility Decisions and Design Information";
        s.legalRef = "GOV/INF/276/Mod.1 Annex B I.(3)(b); INFCIRC/153 paras. 42–45; SA Codes 3.1.2–3.1.5";
        s.description = "Modified SQP: notify the IAEA as soon as the decision to construct or to authorise "
                        "construction of a facility is taken. Original SQP: design information is due at least "
                        "180 days before nuclear material is introduced into a facility. The SQP ceases to apply "
                        "once nuclear material is in a facility.";
        s.fields = {
            F("notice_type", "Notification", FieldType::Choice, true, true,
              {"Decision to construct / authorise construction (modified SQP)",
               "Preliminary design information (SA 3.1.2–3.1.3)",
               "DIQ on preliminary construction plans (≥ 180 days before construction)",
               "DIQ on as-built design (≥ 180 days before first receipt of material)",
               "Design information before material is introduced (original SQP, ≥ 180 days)"}),
            F("decision_date", "Decision date", FieldType::Date, true),
            F("facility_name", "Facility name", FieldType::Text, true),
            F("facility_type", "Facility type", FieldType::EditableChoice, true, true,
              {"Research reactor", "Power reactor", "Critical assembly", "Conversion plant",
               "Fuel fabrication plant", "Enrichment plant", "Reprocessing plant", "Storage facility", "Other"}),
            F("location", "Location", FieldType::Text),
            F("authority", "Deciding / authorising body", FieldType::Text, false, false),
            F("construction", "Planned start of construction", FieldType::Date),
            F("first_material", "Planned first receipt of nuclear material", FieldType::Date),
            F("operation", "Planned start of operation", FieldType::Date, false, false),
            F("notified", "Sent to IAEA on", FieldType::Date),
            F("status", "Status", FieldType::Choice, true, true, {"Draft", "Notified", "Acknowledged"}),
            F("description", "Description (e.g. \"two light water reactors, about 700 MW each\")", FieldType::MultiLine, false, false),
        };
        auto due = [](const QVariantMap &p) -> QDate {
            const QString t = str(p, "notice_type");
            if (t.startsWith("DIQ on preliminary")) return dateOf(p, "construction").addDays(-180);
            if (t.startsWith("DIQ on as-built") || t.startsWith("Design information before"))
                return dateOf(p, "first_material").addDays(-180);
            return dateOf(p, "decision_date");   // as soon as possible after the decision
        };
        s.computed = {
            {"Due by", [due](const QVariantMap &p) {
                 const QDate d = due(p);
                 if (!d.isValid()) return QString("Enter the planned date");
                 return str(p, "notice_type").startsWith("Decision") || str(p, "notice_type").startsWith("Preliminary")
                        ? QString("As soon as possible after %1").arg(iso(d)) : iso(d); },
             [due](const QVariantMap &p) {
                 if (!str(p, "notified").isEmpty()) return false;
                 const QDate d = due(p);
                 if (str(p, "notice_type").startsWith("Decision")) return d.isValid() && d.daysTo(QDate::currentDate()) > 14;
                 return overdue(d); }},
            {"Timeliness", [due](const QVariantMap &p) {
                 const QDate n = dateOf(p, "notified"), d = due(p);
                 if (!n.isValid()) return QString("Not yet sent");
                 if (!d.isValid()) return QString("Sent %1").arg(iso(n));
                 const qint64 k = d.daysTo(n);
                 if (str(p, "notice_type").startsWith("Decision") || str(p, "notice_type").startsWith("Preliminary"))
                     return QString("%1 days after decision").arg(k);
                 return k <= 0 ? QString("On time (%1 days early)").arg(-k) : QString("%1 days late").arg(k); },
             [due](const QVariantMap &p) {
                 const QDate n = dateOf(p, "notified"), d = due(p);
                 return n.isValid() && d.isValid() && !str(p, "notice_type").startsWith("Decision")
                        && !str(p, "notice_type").startsWith("Preliminary") && n > d; }},
        };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            const QString t = str(p, "notice_type");
            if (t.startsWith("DIQ on preliminary") && str(p, "construction").isEmpty())
                w << "Enter the planned start of construction to calculate the due date.";
            if ((t.startsWith("DIQ on as-built") || t.startsWith("Design information before")) && str(p, "first_material").isEmpty())
                w << "Enter the planned first receipt of nuclear material to calculate the due date.";
            return w;
        };
    }
    else if (key == "sqp_exempted") {
        s.agreement = "SQP"; s.code = "1.6"; s.title = "Exemption Requests and Exempted Material";
        s.legalRef = "INFCIRC/153 paras. 36–38; INFCIRC/540 Art. 2.a.(vii); IAEA Services Series 22 §5.6";
        s.description = "Exemption is requested by letter that refers to the items in the report on nuclear "
                        "material (para. 36(b) non-nuclear use, or para. 37 quantity). Before exempted material is "
                        "exported, or processed or stored with safeguarded material, request de-exemption.";
        s.fields = {
            F("request_date", "Request sent to IAEA", FieldType::Date),
            F("date", "Exemption granted on", FieldType::Date),
            F("basis", "Exemption basis", FieldType::Choice, true, true,
              {"Para. 36(a) — gram quantities as sensing component",
               "Para. 36(b) — non-nuclear activities (recoverable)",
               "Para. 36(c) — plutonium with > 80% Pu-238",
               "Para. 37 — quantity limits"}),
            F("report_entry", "Report entries (location / entry no.)", FieldType::Text),
            F("element", "Element", FieldType::Element, true),
            F("material", "Material description", FieldType::Text, true),
            F("weight", "Element weight", FieldType::Decimal, true),
            F("unit", "Unit", FieldType::Choice, false, true, {"g", "kg"}),
            F("enrichment", "Enrichment (%)", FieldType::Decimal, false, true, {}, QString(), 4),
            F("location", "Location", FieldType::Text, true),
            F("use", "Use", FieldType::Text),
            F("end_use", "In non-nuclear end-use form", FieldType::Choice, false, true,
              {"No — not yet in end-use form", "Yes — in end-use form"}),
            F("status", "Status", FieldType::Choice, true, true,
              {"Requested", "Exempted", "De-exemption requested", "De-exempted", "Terminated"}),
            F("status_date", "Status date", FieldType::Date),
            F("deexempt_reason", "Reason for de-exemption", FieldType::EditableChoice, false, false,
              {"Export (change of ownership)", "Processing with non-exempted material",
               "Storage with safeguarded material", "Return to nuclear use"}),
            F("reference", "IAEA reference", FieldType::Text),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Effective kg", [](const QVariantMap &p) {
                 return fmt(effectiveKilograms(elementCode(p), gramsOf(p), num(p, "enrichment")), 5); }, nullptr},
            {"AP 2.a.(vii)", [](const QVariantMap &p) {
                 const QString st = str(p, "status");
                 if (st != "Exempted" && st != "De-exemption requested") return QString("—");
                 if (str(p, "basis").startsWith("Para. 37")) return QString("Declare — (a)");
                 if (str(p, "basis").startsWith("Para. 36(b)")) {
                     if (str(p, "end_use").startsWith("Yes")) return QString("Not required (end-use form)");
                     return exceedsPara37(elementCode(p), gramsOf(p) / 1000.0, num(p, "enrichment"))
                            ? QString("Declare — (b)") : QString("Not required (below para. 37)");
                 }
                 return QString("Not required"); }, nullptr},
        };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            if (str(p, "status").startsWith("De-exempt") && str(p, "deexempt_reason").isEmpty())
                w << "Enter the reason for de-exemption.";
            if (str(p, "basis").startsWith("Para. 36(c)") && elementCode(p) != "P")
                w << "Para. 36(c) applies to plutonium only.";
            return w;
        };
    }
    else if (key == "sqp_lof") {
        s.agreement = "SQP"; s.code = "1.7"; s.title = "Location Information (LOFs)";
        s.legalRef = "INFCIRC/153 para. 49; SA Codes 3.1.9–3.1.11; IAEA Services Series 22 Table 1";
        s.description = "Information on every location where nuclear material is customarily used: geographic "
                        "location, user, use, and accountancy and control procedures. Update it at least "
                        "annually and within 30 days of a change; a new location is notified at least 180 days "
                        "before it receives nuclear material.";
        s.fields = {
            F("name", "Name of location", FieldType::Text, true),
            F("coordinates", "Geographical coordinates", FieldType::Text, true, true, {}, "lat, long"),
            F("visit_address", "Visiting address", FieldType::Text),
            F("mail_address", "Mailing address", FieldType::Text, false, false),
            F("owner", "Owner / operator", FieldType::Text, true),
            F("responsible", "Person responsible for accountancy", FieldType::Text),
            F("use", "Use of nuclear material", FieldType::EditableChoice, true, true,
              {"Research / university laboratory", "Hospital / medical", "Industrial gauges or radiography",
               "Shielding (DU containers, collimators)", "Counterweights", "Storage of disused material",
               "Chemical reagents", "Other"}),
            F("status", "Operational status", FieldType::Choice, true, true,
              {"Operating", "Planned", "Closed — no nuclear material", "Decommissioned"}),
            F("first_receipt", "Planned first receipt (new location)", FieldType::Date, false, false),
            F("change_date", "Date of last change", FieldType::Date, false, false),
            F("last_update", "Information last sent to IAEA", FieldType::Date),
            F("procedures", "Accountancy and control procedures", FieldType::MultiLine, true),
        };
        auto nextDue = [](const QVariantMap &p, QString *why) -> QDate {
            const QDate last = dateOf(p, "last_update"), change = dateOf(p, "change_date"),
                        first = dateOf(p, "first_receipt");
            if (str(p, "status") == "Planned" && first.isValid() && !last.isValid()) {
                *why = "new location"; return first.addDays(-180);
            }
            if (change.isValid() && (!last.isValid() || last < change)) { *why = "change"; return change.addDays(30); }
            if (!last.isValid()) { *why = "not yet sent"; return QDate(); }
            *why = "annual"; return last.addYears(1);
        };
        s.computed = {
            {"Next update due", [nextDue](const QVariantMap &p) {
                 QString why;
                 const QDate d = nextDue(p, &why);
                 return d.isValid() ? QString("%1 (%2)").arg(iso(d), why) : QString("Not yet sent"); },
             [nextDue](const QVariantMap &p) {
                 QString why;
                 const QDate d = nextDue(p, &why);
                 return d.isValid() ? overdue(d) : str(p, "status") == "Operating"; }},
        };
    }
    else if (key == "sqp_special_report") {
        s.agreement = "SQP"; s.code = "1.8"; s.title = "Special Reports (Loss or Seizure)";
        s.legalRef = "INFCIRC/153 paras. 68, 97; SA Code 3.5.1; IAEA Services Series 22 §5.7";
        s.description = "Report to the IAEA within 72 hours any loss of nuclear material, seizure of material "
                        "out of regulatory control, unexpected change in containment, or loss or significant "
                        "delay during an international transfer. Give the ITDB reference where one exists.";
        s.fields = {
            F("incident_date", "Date of event / discovery", FieldType::Date, true),
            F("report_type", "Report type", FieldType::Choice, true, true,
              {"Loss of nuclear material (para. 68(a))", "Seizure / material out of regulatory control",
               "Unexpected change in containment (para. 68(b))",
               "Loss or significant delay during international transfer (para. 97)"}),
            F("location", "Location", FieldType::Text, true),
            F("element", "Element", FieldType::Element),
            F("weight", "Quantity involved", FieldType::Decimal),
            F("unit", "Unit", FieldType::Choice, false, true, {"g", "kg"}),
            F("itdb", "ITDB / police reference", FieldType::Text),
            F("report_date", "Reported to IAEA on", FieldType::Date),
            F("status", "Status", FieldType::Choice, true, true, {"Draft", "Submitted", "Closed"}),
            F("reference", "Reference", FieldType::Text),
            F("description", "Description of the event", FieldType::MultiLine, true, false),
            F("actions", "Actions taken (recovery, investigation)", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"72-hour check", [](const QVariantMap &p) {
                 const QDate i = dateOf(p, "incident_date"), r = dateOf(p, "report_date");
                 if (!r.isValid()) return QString("Not reported — due %1").arg(iso(i.addDays(3)));
                 const qint64 d = i.isValid() ? i.daysTo(r) : 0;
                 return d <= 3 ? QString("Within 72 h") : QString("%1 days — late").arg(d); },
             [](const QVariantMap &p) {
                 const QDate i = dateOf(p, "incident_date"), r = dateOf(p, "report_date");
                 return r.isValid() ? (i.isValid() && i.daysTo(r) > 3) : overdue(i.addDays(3)); }},
        };
    }
    else if (key == "sqp_correspondence") {
        s = correspondenceSpec(key, "SQP", "1.9");
    }

    // ─────────────────────────────── CSA ───────────────────────────────────
    else if (key == "csa_facility") {
        s.agreement = "CSA"; s.code = "2.1"; s.title = "Facilities and Locations Outside Facilities";
        s.legalRef = "INFCIRC/153 paras. 42–49, 98, 106; SA Codes 3.1.1–3.1.11";
        s.description = "Register of facilities and locations outside facilities (LOFs). Existing ones are "
                        "reported within 60 days of entry into force; a new LOF at least 180 days before it "
                        "receives material; changes to LOF information within 30 days.";
        s.fields = {
            F("code", "Facility code", FieldType::Text, true, true, {}, "IAEA facility code"),
            F("name", "Name", FieldType::Text, true),
            F("category", "Category", FieldType::Choice, true, true, {"Facility", "Location outside facility (LOF)"}),
            F("facility_type", "Type", FieldType::EditableChoice, false, true,
              {"Research reactor", "Power reactor", "Critical assembly", "Conversion plant",
               "Fuel fabrication plant", "Enrichment plant", "Reprocessing plant", "Storage facility",
               "Hospital / university / industry (LOF)", "Other"}),
            F("location", "Location", FieldType::Text),
            F("coordinates", "Geographical coordinates", FieldType::Text, false, false, {}, "lat, long"),
            F("operator", "Operator / user", FieldType::Text),
            F("status", "Status", FieldType::Choice, true, true,
              {"Planned", "Under construction", "Operating", "Shut down", "Closed down", "Decommissioned"}),
            F("since", "Under safeguards since", FieldType::Date),
            F("construction_start", "Planned start of construction", FieldType::Date, false, false),
            F("first_receipt", "Planned first receipt of material", FieldType::Date, false, false),
            F("info_sent", "Design / LOF information sent", FieldType::Date),
            F("change_date", "Date of last change", FieldType::Date, false, false),
            F("change_reported", "Change reported on", FieldType::Date, false, false),
            F("procedures", "Accountancy and control procedures (LOF)", FieldType::MultiLine, false, false),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Information due", [](const QVariantMap &p) {
                 const bool lof = str(p, "category").startsWith("Location");
                 const QDate change = dateOf(p, "change_date");
                 if (change.isValid() && str(p, "change_reported").isEmpty())
                     return QString("Change: %1").arg(iso(lof ? change.addDays(30) : change));
                 if (!str(p, "info_sent").isEmpty()) return QString("Sent");
                 const QDate first = dateOf(p, "first_receipt"), build = dateOf(p, "construction_start");
                 if (!lof && build.isValid() && build > QDate::currentDate())
                     return QString("DIQ: %1").arg(iso(build.addDays(-180)));
                 if (first.isValid()) return QString("%1: %2").arg(lof ? "LOF information" : "As-built DIQ", iso(first.addDays(-180)));
                 const QDate eif = QDate::fromString(QSettings().value("Org/csaEntryIntoForce").toString(), "yyyy-MM-dd");
                 return eif.isValid() ? QString("Existing: %1").arg(iso(eif.addDays(60))) : QString("Not yet sent"); },
             [](const QVariantMap &p) {
                 const bool lof = str(p, "category").startsWith("Location");
                 const QDate change = dateOf(p, "change_date");
                 if (change.isValid() && str(p, "change_reported").isEmpty()) return lof && overdue(change.addDays(30));
                 if (!str(p, "info_sent").isEmpty()) return false;
                 const QDate first = dateOf(p, "first_receipt");
                 return first.isValid() && overdue(first.addDays(-180)); }},
        };
    }
    else if (key == "csa_mba") {
        s.agreement = "CSA"; s.code = "2.1"; s.title = "Material Balance Areas";
        s.legalRef = "INFCIRC/153 paras. 46(b), 110";
        s.description = "Material balance areas (MBAs) used across ICR, LII, NLI, MBR and General Ledger. LOFs "
                        "may be combined in one catch-all MBA when its total is below one effective kilogram.";
        s.fields = {
            F("code", "MBA code", FieldType::Text, true, true, {}, "e.g. XXA1"),
            F("facility", "Facility", FieldType::Facility, true),
            F("description", "Description", FieldType::Text, true),
            F("responsible", "Responsible officer", FieldType::Text),
            F("pit_frequency", "Physical inventory taking", FieldType::EditableChoice, false, true,
              {"Annual", "Every 6 months", "As agreed in the Facility Attachment"}),
            F("status", "Status", FieldType::Choice, true, true, {"Active", "Inactive"}),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
    }
    else if (key == "csa_kmp") {
        s.agreement = "CSA"; s.code = "2.1"; s.title = "Key Measurement Points";
        s.legalRef = "INFCIRC/153 paras. 46(c), 90, 108";
        s.description = "Flow and inventory key measurement points (KMPs) of each MBA.";
        s.fields = {
            F("code", "KMP code", FieldType::Text, true, true, {}, "e.g. 1, A, FFS"),
            F("mba", "MBA", FieldType::MBA, true),
            F("kind", "KMP type", FieldType::Choice, true, true, {"Flow KMP", "Inventory KMP"}),
            F("description", "Description", FieldType::Text, true),
            F("method", "Measurement method", FieldType::Text),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
    }
    else if (key == "csa_diq") {
        s.agreement = "CSA"; s.code = "2.2"; s.title = "Design Information (DIQ)";
        s.legalRef = "INFCIRC/153 paras. 8, 42–45; SA Code 3.1.1–3.1.8; GOV/2554/Att.2/Rev.2";
        s.description = "Design information for each facility by Subsidiary Arrangements code, with its due date, "
                        "and the design information verification (DIV) carried out by the IAEA.";
        const QStringList diqTypes = {
            "3.1.1 — Existing facility (within 60 days of entry into force)",
            "3.1.2 — Preliminary information on a new facility (decision to construct)",
            "3.1.3 — Further design information as the design develops",
            "3.1.4 — DIQ on preliminary construction plans (≥ 180 days before construction)",
            "3.1.5 — DIQ on as-built design (≥ 180 days before first receipt of material)",
            "3.1.6 — Proposed significant change (when the decision to modify is taken)",
            "3.1.7 — As-built significant change (as soon as possible after completion)",
            "3.1.8 — Other change (with the first ICR after the modification)"};
        s.fields = {
            F("facility", "Facility", FieldType::Facility, true),
            F("diq_type", "Design information", FieldType::EditableChoice, true, true, diqTypes),
            T(F("event_date", "Reference date", FieldType::Date),
              "3.1.1: entry into force; 3.1.2/3.1.6: decision date; 3.1.4: start of construction; "
              "3.1.5: first receipt of material; 3.1.7: completion of the change; 3.1.8: first ICR after the change."),
            F("version", "Version", FieldType::Text),
            F("submitted", "Submitted on", FieldType::Date),
            F("status", "Status", FieldType::Choice, true, true, {"Draft", "Submitted", "Verified (DIV)", "Superseded"}),
            F("div_date", "DIV date", FieldType::Date),
            F("max_inventory", "Maximum inventory", FieldType::Text, false, false),
            F("reference", "Reference", FieldType::Text),
            F("purpose", "Identification, purpose, nominal capacity and location (para. 43(a))", FieldType::MultiLine, true, false),
            F("material", "Arrangement, form, location and flow of nuclear material (para. 43(b))", FieldType::MultiLine, false, false),
            F("containment", "Accountancy, containment and surveillance features (para. 43(c))", FieldType::MultiLine, false, false),
            F("structure", "Accountancy and control procedures, MBAs, PIT (para. 43(d))", FieldType::MultiLine, false, false),
        };
        auto due = [](const QVariantMap &p) -> QDate {
            const QString t = str(p, "diq_type");
            const QDate e = dateOf(p, "event_date");
            if (!e.isValid()) return QDate();
            if (t.startsWith("3.1.1")) return e.addDays(60);
            if (t.startsWith("3.1.4") || t.startsWith("3.1.5")) return e.addDays(-180);
            return e;
        };
        s.computed = {
            {"Due by", [due](const QVariantMap &p) {
                 const QDate d = due(p);
                 if (!d.isValid()) return QString("—");
                 const QString t = str(p, "diq_type");
                 return (t.startsWith("3.1.2") || t.startsWith("3.1.6") || t.startsWith("3.1.7") || t.startsWith("3.1.3"))
                        ? QString("As soon as possible (%1)").arg(iso(d)) : iso(d); },
             [due](const QVariantMap &p) {
                 return str(p, "submitted").isEmpty() && overdue(due(p)); }},
        };
    }
    else if (key == "csa_special_report") {
        s.agreement = "CSA"; s.code = "2.6"; s.title = "Special Reports";
        s.legalRef = "INFCIRC/153 paras. 68, 97; SA Codes 3.5.1, 3.5.3";
        s.description = "Report within 72 hours any unusual incident or circumstance that leads to a loss of "
                        "nuclear material beyond specified limits, an unexpected change in containment that makes "
                        "unauthorised removal possible, or a loss or significant delay during an international transfer.";
        s.fields = {
            F("incident_date", "Incident date", FieldType::Date, true),
            F("report_date", "Reported to IAEA on", FieldType::Date),
            F("mba", "MBA", FieldType::MBA),
            F("report_type", "Report type", FieldType::Choice, true, true,
              {"Para. 68(a) — loss exceeding limits", "Para. 68(b) — unexpected change in containment",
               "Para. 97 — loss or significant delay during international transfer",
               "Seizure / material out of regulatory control",
               "Unusual incident or circumstance", "Other"}),
            F("element", "Element", FieldType::Element),
            F("weight", "Quantity involved (g)", FieldType::Decimal),
            F("itdb", "ITDB / police reference", FieldType::Text, false, false),
            F("status", "Status", FieldType::Choice, true, true, {"Draft", "Submitted", "Closed"}),
            F("reference", "Reference", FieldType::Text),
            F("description", "Description of the incident", FieldType::MultiLine, true, false),
            F("actions", "Corrective actions taken", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"72-hour check", [](const QVariantMap &p) {
                 const QDate i = dateOf(p, "incident_date"), r = dateOf(p, "report_date");
                 if (!r.isValid()) return QString("Not reported — due %1").arg(iso(i.addDays(3)));
                 const qint64 d = i.isValid() ? i.daysTo(r) : 0;
                 return d <= 3 ? QString("Within 72 h (%1 days)").arg(d) : QString("%1 days — late").arg(d); },
             [](const QVariantMap &p) {
                 const QDate i = dateOf(p, "incident_date"), r = dateOf(p, "report_date");
                 return r.isValid() ? (i.isValid() && i.daysTo(r) > 3) : overdue(i.addDays(3)); }},
        };
    }
    else if (key == "csa_srd") {
        s.agreement = "CSA"; s.code = "2.7"; s.title = "Shipper/Receiver Differences";
        s.legalRef = "INFCIRC/153 paras. 30, 58, 65, 67(d)";
        s.description = "Compare the shipper's declared value with the receiver's measurement. A "
                        "difference larger than three times the combined uncertainty is significant.";
        s.fields = {
            F("shipment_ref", "Shipment reference", FieldType::Text, true),
            F("batch", "Batch", FieldType::Text),
            F("date", "Receipt date", FieldType::Date, true),
            F("shipper", "Shipper (MBA / facility)", FieldType::Text),
            F("receiver", "Receiver MBA", FieldType::MBA),
            F("element", "Element", FieldType::Element, true),
            F("shipper_value", "Shipper value (g)", FieldType::Decimal, true),
            F("receiver_value", "Receiver value (g)", FieldType::Decimal, true),
            F("uncertainty", "Combined std. uncertainty (g)", FieldType::Decimal),
            F("status", "Status", FieldType::Choice, true, true, {"Open", "Under investigation", "Resolved", "Accepted"}),
            F("resolution", "Investigation and resolution", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Difference (g)", [](const QVariantMap &p) {
                 return fmt(num(p, "receiver_value") - num(p, "shipper_value")); }, nullptr},
            {"Difference (%)", [](const QVariantMap &p) {
                 const double sv = num(p, "shipper_value");
                 if (qFuzzyIsNull(sv)) return QString("—");
                 return fmt((num(p, "receiver_value") - sv) / sv * 100.0, 3); }, nullptr},
            {"Significance", [](const QVariantMap &p) {
                 const double u = num(p, "uncertainty");
                 if (u <= 0) return QString("No uncertainty given");
                 const double ratio = qAbs(num(p, "receiver_value") - num(p, "shipper_value")) / u;
                 return ratio > 3.0 ? QString("Significant (%1 σ)").arg(fmt(ratio, 1))
                                    : QString("Within uncertainty (%1 σ)").arg(fmt(ratio, 1)); },
             [](const QVariantMap &p) {
                 const double u = num(p, "uncertainty");
                 return u > 0 && qAbs(num(p, "receiver_value") - num(p, "shipper_value")) / u > 3.0
                        && p.value("status").toString() != "Resolved"
                        && p.value("status").toString() != "Accepted"; }},
        };
    }
    else if (key == "csa_transfer") {
        s.agreement = "CSA"; s.code = "2.8"; s.title = "International Transfer Notifications";
        s.legalRef = "INFCIRC/153 paras. 12, 91–97; SA Codes 3.6.1–3.6.5";
        s.description = "Advance notification of exports and imports above one effective kilogram — or "
                        "successive shipments to or from the same State within three months that together exceed "
                        "it. Exports: at least two weeks before the material is prepared for shipping. Imports: "
                        "before the State assumes responsibility. Exports to a State where the material is not "
                        "under safeguards need the recipient's confirmation within three months.";
        s.fields = {
            F("direction", "Direction", FieldType::Choice, true, true, {"Export", "Import"}),
            F("counterpart_state", "Counterpart State", FieldType::Country, true),
            F("counterpart_facility", "Counterpart facility", FieldType::Text),
            F("mba", "Local MBA", FieldType::MBA),
            F("prep_date", "Preparation for shipping (export)", FieldType::Date, false, false),
            F("prep_location", "Where prepared for shipping", FieldType::Text, false, false),
            F("ship_date", "Dispatch (export) / arrival (import)", FieldType::Date, true),
            F("responsibility_point", "Point of transfer of responsibility", FieldType::Text, false, false),
            F("responsibility_date", "Date responsibility transfers", FieldType::Date, false, false),
            F("unpack_date", "Planned unpacking (import)", FieldType::Date, false, false),
            F("notified", "Notified to IAEA on", FieldType::Date),
            F("element", "Element", FieldType::Element, true),
            F("weight", "Element weight (g)", FieldType::Decimal, true),
            F("fissile", "Fissile isotope weight (g)", FieldType::Decimal),
            F("enrichment", "Enrichment (wt% U-235)", FieldType::Decimal, false, true, {}, QString(), 4),
            F("form", "Chemical / physical form", FieldType::Text),
            F("items", "No. of items", FieldType::Integer),
            F("confirmation", "Recipient confirmation received", FieldType::Date, false, false),
            F("status", "Status", FieldType::Choice, true, true,
              {"Draft", "Notified", "Shipped / received", "Confirmed", "Cancelled"}),
            F("reference", "Reference", FieldType::Text),
            F("notes", "Packaging and remarks", FieldType::MultiLine, false, false),
        };
        auto aggregate = [](const QVariantMap &p) {
            const QDate d = dateOf(p, "ship_date");
            double total = 0;
            for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("csa_transfer")) {
                const QVariantMap &o = r.payload;
                if (str(o, "direction") != str(p, "direction") || str(o, "counterpart_state") != str(p, "counterpart_state")
                    || str(o, "status") == "Cancelled") continue;
                const QDate od = dateOf(o, "ship_date");
                if (d.isValid() && od.isValid() && qAbs(od.daysTo(d)) > 92) continue;
                total += effectiveKilograms(elementCode(o), num(o, "weight"), num(o, "enrichment"));
            }
            return qMax(total, effectiveKilograms(elementCode(p), num(p, "weight"), num(p, "enrichment")));
        };
        auto due = [](const QVariantMap &p) -> QDate {
            if (str(p, "direction") == "Export") {
                const QDate prep = dateOf(p, "prep_date");
                return (prep.isValid() ? prep : dateOf(p, "ship_date")).addDays(-14);
            }
            const QDate resp = dateOf(p, "responsibility_date");
            return resp.isValid() ? resp : dateOf(p, "ship_date");
        };
        s.computed = {
            {"Effective kg", [](const QVariantMap &p) {
                 return fmt(effectiveKilograms(elementCode(p), num(p, "weight"), num(p, "enrichment")), 5); },
             nullptr},
            {"Advance notice", [aggregate, due](const QVariantMap &p) {
                 const double ekg = aggregate(p);
                 const QDate n = dateOf(p, "notified"), d = due(p);
                 if (ekg <= 1.0) return QString("Not required (≤ 1 ekg)");
                 if (!n.isValid()) return QString("Required by %1 (%2 ekg in 3 months)").arg(iso(d), fmt(ekg, 3));
                 return n <= d ? QString("On time (%1 days before)").arg(n.daysTo(dateOf(p, "ship_date")))
                               : QString("Late (%1 days)").arg(d.daysTo(n)); },
             [aggregate, due](const QVariantMap &p) {
                 if (str(p, "status") == "Cancelled" || aggregate(p) <= 1.0) return false;
                 const QDate n = dateOf(p, "notified"), d = due(p);
                 return n.isValid() ? n > d : overdue(d); }},
            {"Recipient confirmation", [](const QVariantMap &p) {
                 if (str(p, "direction") != "Export" || !ModuleCatalog::isNuclearWeaponState(str(p, "counterpart_state")))
                     return QString("—");
                 if (!str(p, "confirmation").isEmpty()) return QString("Received");
                 const QDate base = dateOf(p, "responsibility_date").isValid() ? dateOf(p, "responsibility_date")
                                                                                : dateOf(p, "ship_date");
                 return QString("Due %1 (para. 94)").arg(iso(base.addMonths(3))); },
             [](const QVariantMap &p) {
                 if (str(p, "direction") != "Export" || !ModuleCatalog::isNuclearWeaponState(str(p, "counterpart_state"))
                     || !str(p, "confirmation").isEmpty() || str(p, "status") == "Cancelled") return false;
                 const QDate base = dateOf(p, "responsibility_date").isValid() ? dateOf(p, "responsibility_date")
                                                                                : dateOf(p, "ship_date");
                 return overdue(base.addMonths(3)); }},
        };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            if (elementCode(p) == "E" && num(p, "enrichment") <= 0) w << "Enriched uranium needs the enrichment.";
            if (str(p, "direction") == "Export" && str(p, "prep_date").isEmpty())
                w << "Para. 92(c) asks for the date and place the material is prepared for shipping.";
            if (str(p, "direction") == "Import" && str(p, "unpack_date").isEmpty())
                w << "Para. 95(c) asks for the date the material is to be unpacked.";
            return w;
        };
    }
    else if (key == "csa_correspondence") {
        s = correspondenceSpec(key, "CSA", "2.10");
    }

    // ─────────────────────────────── AP ────────────────────────────────────
    else if (key == "ap_rd") {
        s.agreement = "AP"; s.code = "3.1"; s.title = "Fuel-Cycle Research & Development";
        s.legalRef = "INFCIRC/540 Art. 2.a.(i), 2.a.(ii), 2.b.(i)";
        s.description = "Nuclear fuel-cycle-related R&D not involving nuclear material: a general description, "
                        "its objective, who carries it out and where. Make one entry per organisation and "
                        "location, including locations in other States. 2.a.(ii) information is declared only "
                        "when the IAEA has asked for it.";
        s.fields = {
            F("article", "Article", FieldType::Choice, true, true,
              {"2.a.(i) — funded, authorised or controlled by the State",
               "2.b.(i) — not funded, authorised or controlled by the State",
               "2.a.(ii) — operational activities at facilities / LOFs (as agreed)"}),
            F("location", "Location", FieldType::Text, true),
            F("country", "State where carried out (if abroad)", FieldType::Country, false, false),
            F("organisation", "Organisation", FieldType::Text, true),
            F("activity", "Fuel-cycle area", FieldType::EditableChoice, true, true, fuelCycleActivities()),
            F("funding", "Funding / authorising body", FieldType::Text),
            F("start", "Start date", FieldType::Date),
            F("end", "End date", FieldType::Date),
            F("year", "Declaration year", FieldType::Integer, true),
            F("status", "Status", FieldType::Choice, true, true, kStatusDeclaration),
            F("description", "General description and objective of the activity", FieldType::MultiLine, true, false),
        };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            if (str(p, "article").startsWith("2.b.(i)") && !str(p, "activity").contains("Enrichment")
                && !str(p, "activity").contains("Reprocessing") && !str(p, "activity").contains("waste"))
                w << "Art. 2.b.(i) covers enrichment, reprocessing and the processing of Pu/HEU/U-233 waste only.";
            return w;
        };
    }
    else if (key == "ap_site") {
        s.agreement = "AP"; s.code = "3.2"; s.title = "Site Declarations";
        s.legalRef = "INFCIRC/540 Arts. 2.a.(iii), 3.b, 18.b";
        s.description = "Every building on the site of each facility and of each LOF (except locations holding "
                        "only exempted material): its use and, if not apparent, its contents, with an annotated "
                        "site map. Declarations continue until the IAEA confirms decommissioning.";
        s.fields = {
            F("site", "Site", FieldType::Text, true),
            F("facility", "Facility / LOF", FieldType::Facility),
            F("building", "Building identifier (as on the map)", FieldType::Text, true),
            F("map_ref", "Site map reference", FieldType::Text),
            F("floors", "Number of floors", FieldType::Integer),
            F("size", "Floor area (m²)", FieldType::Decimal, false, true, {}, QString(), 0),
            F("change", "Change since last declaration", FieldType::Choice, false, true,
              {"New", "Changed", "No change", "Removed / demolished"}),
            F("year", "Declaration year", FieldType::Integer, true),
            F("status", "Status", FieldType::Choice, true, true,
              {"Draft", "Declared", "Updated", "Decommissioned", "Withdrawn"}),
            F("use", "Use and contents", FieldType::MultiLine, true, false),
            F("history", "Historical use of nuclear material (optional)", FieldType::MultiLine, false, false),
        };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            if (str(p, "map_ref").isEmpty()) w << "Every building should be identified on the site map (map reference).";
            return w;
        };
    }
    else if (key == "ap_manufacturing") {
        s.agreement = "AP"; s.code = "3.3"; s.title = "Annex I Manufacturing Activities";
        s.legalRef = "INFCIRC/540 Art. 2.a.(iv), Annex I";
        s.description = "Scale of operations for each location engaged in an Annex I activity. In the initial "
                        "declaration give the production of the previous 12 months, or the capacity and how far "
                        "it is used. When a location stops, submit a final declaration.";
        s.fields = {
            F("activity", "Annex I activity", FieldType::Choice, true, true,
              {"(i) Centrifuge rotor tubes or assembly of gas centrifuges",
               "(ii) Diffusion barriers",
               "(iii) Laser-based systems",
               "(iv) Electromagnetic isotope separators",
               "(v) Columns or extraction equipment",
               "(vi) Aerodynamic separation nozzles or vortex tubes",
               "(vii) Uranium plasma generation systems",
               "(viii) Zirconium tubes",
               "(ix) Heavy water or deuterium",
               "(x) Nuclear-grade graphite",
               "(xi) Flasks for irradiated fuel",
               "(xii) Reactor control rods",
               "(xiii) Criticality-safe tanks and vessels",
               "(xiv) Irradiated fuel element chopping machines",
               "(xv) Hot cells"}),
            F("location", "Location", FieldType::Text, true),
            F("site_code", "Facility / LOF code (if on a site)", FieldType::Facility, false, false),
            F("company", "Company / operator", FieldType::Text, true),
            F("scale_basis", "Scale given as", FieldType::Choice, false, true,
              {"Production in the previous 12 months", "Capacity and typical utilisation"}),
            F("scale", "Scale of operations", FieldType::Text, true, true, {}, "e.g. 200 units per year"),
            F("status", "Operational status", FieldType::Choice, true, true,
              {"Operating", "Planned", "Ceased — final declaration"}),
            F("year", "Declaration year", FieldType::Integer, true),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
    }
    else if (key == "ap_mines") {
        s.agreement = "AP"; s.code = "3.4"; s.title = "Uranium & Thorium Mines and Concentration Plants";
        s.legalRef = "INFCIRC/540 Art. 2.a.(v)";
        s.description = "Location, operational status and estimated annual production capacity of uranium mines "
                        "and uranium and thorium concentration plants (including by-product production); the "
                        "annual production of the State as a whole. Closed mines are declared with capacity zero. "
                        "The production of an individual mine is given within 60 days of an IAEA request.";
        s.fields = {
            F("name", "Mine / plant", FieldType::Text, true),
            F("plant_type", "Type", FieldType::Choice, true, true,
              {"Uranium mine", "Uranium concentration plant", "Thorium concentration plant",
               "By-product recovery (e.g. phosphate, copper, gold)"}),
            F("location", "Location", FieldType::Text, true),
            F("coordinates", "Geographical coordinates", FieldType::Text, false, false),
            F("site_code", "Facility / LOF code (if on a site)", FieldType::Facility, false, false),
            F("status", "Operational status", FieldType::Choice, true, true,
              {"Operating", "Under development", "Standby", "Closed", "Decommissioned"}),
            F("capacity", "Est. annual capacity (t)", FieldType::Decimal, false, true, {}, QString(), 2),
            F("production", "Current annual production (t)", FieldType::Decimal, false, true, {}, QString(), 2),
            F("request_date", "IAEA request for this mine's production", FieldType::Date, false, false),
            F("responded", "Production provided on", FieldType::Date, false, false),
            F("year", "Declaration year", FieldType::Integer, true),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Production request", [](const QVariantMap &p) {
                 const QDate r = dateOf(p, "request_date");
                 if (!r.isValid()) return QString("—");
                 if (!str(p, "responded").isEmpty()) return QString("Answered");
                 return QString("Answer by %1").arg(iso(r.addDays(60))); },
             [](const QVariantMap &p) {
                 return str(p, "responded").isEmpty() && overdue(dateOf(p, "request_date").addDays(60)); }},
        };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            if ((str(p, "status") == "Closed" || str(p, "status") == "Decommissioned") && num(p, "capacity") > 0)
                w << "Permanently closed mines are declared with a production capacity of zero.";
            return w;
        };
    }
    else if (key == "ap_source_material") {
        s.agreement = "AP"; s.code = "3.5"; s.title = "Pre-34(c) Source Material";
        s.legalRef = "INFCIRC/540 Art. 2.a.(vi)(a)–(c), Art. 3.a, 3.b, 3.c";
        s.description = "Source material that has not reached the composition and purity suitable for fuel "
                        "fabrication or enrichment. (a) Holdings above 10 t U or 20 t Th at a location — or above "
                        "1 t at a location when the State total exceeds those amounts. (b) Exports and (c) imports "
                        "for specifically non-nuclear purposes above 10 t U / 20 t Th, alone or in total for the "
                        "year. Estimates are acceptable; material in its non-nuclear end-use form is not declared.";
        s.fields = {
            F("category", "Declaration", FieldType::Choice, true, true,
              {"(a) Holdings at a location", "(b) Export for non-nuclear purposes", "(c) Import for non-nuclear purposes"}),
            F("location", "Location (holder or current location)", FieldType::Text, true),
            F("country", "Destination / origin State", FieldType::Country),
            F("element", "Element", FieldType::Choice, true, true, {"U — Uranium", "T — Thorium"}),
            F("composition", "Chemical composition", FieldType::EditableChoice, false, true, compoundOptions()),
            F("quantity", "Quantity of element (t)", FieldType::Decimal, true, true, {}, QString(), 3),
            F("use", "Use or intended use", FieldType::EditableChoice, false, true,
              {"Nuclear", "Non-nuclear — ceramics / glass", "Non-nuclear — catalysts / chemicals",
               "Non-nuclear — shielding / counterweights", "Non-nuclear — other"}),
            F("end_use", "In non-nuclear end-use form", FieldType::Choice, false, true, {"No", "Yes"}),
            F("date", "Transfer date", FieldType::Date),
            F("year", "Declaration year", FieldType::Integer, true),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Declarable", [](const QVariantMap &p) {
                 const bool th = elementCode(p) == "T";
                 const double limit = th ? 20.0 : 10.0;
                 const QString cat = str(p, "category").left(3);
                 if (str(p, "end_use") == "Yes") return QString("No — in end-use form");
                 const int year = p.value("year").toInt();
                 if (cat == "(a)") {
                     if (num(p, "quantity") > limit) return QString("Yes — above %1 t at the location").arg(limit);
                     if (num(p, "quantity") <= 1.0) return QString("No — 1 t or less");
                     double total = 0;
                     for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("ap_source_material")) {
                         const QVariantMap &o = r.payload;
                         if (str(o, "category").left(3) == "(a)" && elementCode(o) == elementCode(p)
                             && o.value("year").toInt() == year && str(o, "end_use") != "Yes" && num(o, "quantity") > 1.0)
                             total += num(o, "quantity");
                     }
                     return total > limit ? QString("Yes — State total %1 t").arg(fmt(total, 1))
                                          : QString("No — State total %1 t").arg(fmt(total, 1));
                 }
                 double total = 0;
                 for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("ap_source_material")) {
                     const QVariantMap &o = r.payload;
                     if (str(o, "category").left(3) != cat || elementCode(o) != elementCode(p)) continue;
                     const QDate od = dateOf(o, "date");
                     if ((od.isValid() ? od.year() : o.value("year").toInt()) != (dateOf(p, "date").isValid() ? dateOf(p, "date").year() : year))
                         continue;
                     if (cat == "(b)" && str(o, "country") != str(p, "country")) continue;
                     total += num(o, "quantity");
                 }
                 if (num(p, "quantity") > limit) return QString("Yes — above %1 t").arg(limit);
                 return total > limit ? QString("Yes — %1 t in the year").arg(fmt(total, 1))
                                      : QString("No — %1 t in the year").arg(fmt(total, 1)); },
             nullptr},
        };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            if (str(p, "category").left(3) != "(a)" && str(p, "country").isEmpty())
                w << "Enter the destination (export) or origin (import) State.";
            if (str(p, "category").left(3) != "(a)" && str(p, "use") == "Nuclear")
                w << "Exports and imports for nuclear purposes are reported under the CSA (para. 34), not Art. 2.a.(vi)(b)/(c).";
            return w;
        };
    }
    else if (key == "ap_exempted") {
        s.agreement = "AP"; s.code = "3.6"; s.title = "Exempted Material";
        s.legalRef = "INFCIRC/540 Art. 2.a.(vii), Art. 3.a, 3.b";
        s.description = "(a) All material exempted under INFCIRC/153 para. 37. (b) Material exempted under "
                        "para. 36(b) that is not yet in its non-nuclear end-use form and exceeds the para. 37 "
                        "quantities. Estimates are acceptable.";
        s.fields = {
            F("basis", "Basis", FieldType::Choice, true, true,
              {"(a) Exempted — para. 37", "(b) Exempted — para. 36(b), not yet in non-nuclear end-use form"}),
            F("location", "Location", FieldType::Text, true),
            F("element", "Element", FieldType::Element, true),
            F("weight", "Quantity (kg)", FieldType::Decimal, true),
            F("enrichment", "Enrichment (%)", FieldType::Decimal, false, true, {}, QString(), 4),
            F("use", "Use", FieldType::Text),
            F("year", "Declaration year", FieldType::Integer, true),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Declarable", [](const QVariantMap &p) {
                 if (str(p, "basis").startsWith("(a)")) return QString("Yes — para. 37");
                 return exceedsPara37(elementCode(p), num(p, "weight"), num(p, "enrichment"))
                        ? QString("Yes — exceeds para. 37 quantity") : QString("No — below para. 37 quantity"); },
             nullptr},
        };
    }
    else if (key == "ap_waste") {
        s.agreement = "AP"; s.code = "3.7"; s.title = "Intermediate and High-Level Waste";
        s.legalRef = "INFCIRC/540 Art. 2.a.(viii), Art. 3.e";
        s.description = "Location or further processing of intermediate or high-level waste containing "
                        "plutonium, HEU or U-233 on which safeguards have been terminated. Planned "
                        "processing must be declared 180 days in advance; changes of location by 15 May.";
        s.fields = {
            F("location", "Location", FieldType::Text, true),
            F("waste_type", "Waste type", FieldType::Choice, true, true, {"Intermediate-level waste", "High-level waste"}),
            F("contents", "Contains", FieldType::EditableChoice, true, true, {"Plutonium", "High enriched uranium", "U-233"}),
            F("quantity", "Estimated quantity", FieldType::Text),
            F("termination_ref", "Termination reference", FieldType::Text),
            F("processing_date", "Planned processing date", FieldType::Date),
            F("year", "Declaration year", FieldType::Integer, true),
            F("status", "Status", FieldType::Choice, true, true, kStatusDeclaration),
            F("processing", "Processing / change of location", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Declare processing by", [](const QVariantMap &p) {
                 const QDate d = dateOf(p, "processing_date");
                 return d.isValid() ? d.addDays(-180).toString("yyyy-MM-dd") : QString("—"); },
             [](const QVariantMap &p) {
                 const QDate d = dateOf(p, "processing_date");
                 return d.isValid() && QDate::currentDate() > d.addDays(-180)
                        && p.value("status").toString() == "Draft"; }},
        };
    }
    else if (key == "ap_annex2_exports") {
        s.agreement = "AP"; s.code = "3.8"; s.title = "Annex II Equipment and Material";
        s.legalRef = "INFCIRC/540 Art. 2.a.(ix), Art. 3.d, 3.g, Annex II";
        s.description = "(a) Each export of Annex II equipment and non-nuclear material: identity, quantity, "
                        "location of intended use in the receiving State and date — within 60 days of the end of "
                        "each quarter. (b) Confirmation of an import, within 60 days of an IAEA request.";
        s.fields = {
            F("category", "Declaration", FieldType::Choice, true, true,
              {"(a) Export", "(b) Import (on IAEA request)"}),
            F("item", "Annex II category", FieldType::EditableChoice, true, true,
              {"1. Reactors and equipment therefor", "2. Non-nuclear materials for reactors",
               "3. Reprocessing plants and equipment", "4. Fuel fabrication plants",
               "5. Uranium isotope separation plants and equipment",
               "6. Heavy water / deuterium production plants and equipment",
               "7. Uranium and plutonium conversion plants and equipment"}),
            F("description", "Item description", FieldType::Text, true),
            F("quantity", "Quantity", FieldType::Text),
            F("state", "Recipient / supplier State", FieldType::Country, true),
            F("end_user", "Location of intended use", FieldType::Text),
            F("date", "Export / import date (or expected)", FieldType::Date, true),
            F("request_date", "IAEA request date (imports)", FieldType::Date, false, false),
            F("licence", "Licence reference", FieldType::Text),
            F("status", "Status", FieldType::Choice, true, true, {"Draft", "Declared"}),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        auto due = [](const QVariantMap &p) -> QDate {
            if (str(p, "category").startsWith("(b)")) {
                const QDate r = dateOf(p, "request_date");
                return r.isValid() ? r.addDays(60) : QDate();
            }
            const QDate d = dateOf(p, "date");
            if (!d.isValid()) return QDate();
            const int q = (d.month() - 1) / 3;
            return QDate(d.year(), q * 3 + 3, 1).addMonths(1).addDays(-1).addDays(60);
        };
        s.computed = {
            {"Quarter", [](const QVariantMap &p) {
                 const QDate d = dateOf(p, "date");
                 return d.isValid() ? QString("%1-Q%2").arg(d.year()).arg((d.month() - 1) / 3 + 1) : QString("—"); },
             nullptr},
            {"Declare by", [due](const QVariantMap &p) {
                 const QDate d = due(p);
                 if (!d.isValid()) return str(p, "category").startsWith("(b)") ? QString("On request") : QString("—");
                 return d.toString("yyyy-MM-dd"); },
             [due](const QVariantMap &p) {
                 return p.value("status").toString() != "Declared" && overdue(due(p)); }},
        };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            if (str(p, "category").startsWith("(a)") && str(p, "end_user").isEmpty())
                w << "Art. 2.a.(ix)(a) asks for the location of intended use in the receiving State.";
            return w;
        };
    }
    else if (key == "ap_plans") {
        s.agreement = "AP"; s.code = "3.9"; s.title = "Ten-Year Fuel-Cycle Plans";
        s.legalRef = "INFCIRC/540 Art. 2.a.(x)";
        s.description = "General plans for the succeeding ten years relevant to the development of the nuclear "
                        "fuel cycle (including planned R&D), once approved by the appropriate authorities. One entry "
                        "may cover exploration in general; give individual entries from the feasibility study on, "
                        "and keep cancelled projects on record.";
        s.fields = {
            F("period", "Plan period", FieldType::Text, true, true, {}, "e.g. 2027–2036"),
            F("area", "Fuel-cycle area", FieldType::EditableChoice, true, true,
              QStringList{"Uranium / thorium exploration", "Mining and milling"} + fuelCycleActivities()),
            F("stage", "Stage", FieldType::Choice, false, true,
              {"Exploration (general)", "Feasibility study", "Approved project", "Under construction",
               "Operational", "Cancelled"}),
            F("approved_by", "Approved by", FieldType::Text),
            F("approval_date", "Approval date", FieldType::Date),
            F("year", "Declaration year", FieldType::Integer, true),
            F("status", "Status", FieldType::Choice, true, true, kStatusDeclaration),
            F("description", "Plan description", FieldType::MultiLine, true, false),
        };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            if (str(p, "stage") == "Operational")
                w << "An operational mine or plant is declared under 3.4 (Art. 2.a.(v)) or as a site; keep this entry "
                     "only for the record.";
            return w;
        };
    }
    else if (key == "ap_complementary_access") {
        s.agreement = "AP"; s.code = "3.10"; s.title = "Complementary Access Log";
        s.legalRef = "INFCIRC/540 Arts. 4–6, 10.a";
        s.description = "IAEA complementary access: purpose, notice given, activities carried out, findings and "
                        "follow-up. Notice is at least 24 hours (Art. 4.b.(i)), or at least 2 hours for a place on a "
                        "site during an inspection or DIV (Art. 4.b.(ii)).";
        s.fields = {
            F("date", "Access date", FieldType::Date, true),
            F("location", "Location / site", FieldType::Text, true),
            F("purpose", "Purpose", FieldType::Choice, true, true,
              {"Art. 4.a.(i) — absence of undeclared material and activities",
               "Art. 4.a.(ii) — resolve a question or inconsistency",
               "Art. 4.a.(iii) — confirm decommissioned status"}),
            F("notice_basis", "Notice", FieldType::Choice, false, true,
              {"Art. 4.b.(i) — at least 24 hours", "Art. 4.b.(ii) — at least 2 hours (site, with inspection / DIV)"}),
            F("notice_hours", "Advance notice given (hours)", FieldType::Integer),
            F("inspectors", "IAEA inspectors", FieldType::Text),
            F("escorts", "State / operator escorts", FieldType::Text),
            F("status", "Status", FieldType::Choice, true, true, {"Open", "Follow-up pending", "Closed"}),
            F("activities", "Activities performed (Art. 6)", FieldType::MultiLine, false, false),
            F("findings", "Findings (Art. 10.a letter)", FieldType::MultiLine, false, false),
            F("follow_up", "Follow-up actions", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Notice check", [](const QVariantMap &p) {
                 if (p.value("notice_hours").toString().isEmpty()) return QString("—");
                 const int minimum = str(p, "notice_basis").contains("4.b.(ii)") ? 2 : 24;
                 return p.value("notice_hours").toInt() < minimum ? QString("Less than %1 h").arg(minimum)
                                                                  : QString("OK"); },
             [](const QVariantMap &p) {
                 const int minimum = str(p, "notice_basis").contains("4.b.(ii)") ? 2 : 24;
                 return !p.value("notice_hours").toString().isEmpty() && p.value("notice_hours").toInt() < minimum; }},
        };
    }
    else if (key == "ap_correspondence") {
        s = correspondenceSpec(key, "AP", "3.11");
    }
    else if (key == "ap_checklist") {
        s.agreement = "AP"; s.code = "3.12"; s.title = "Declaration Checklist";
        s.legalRef = "INFCIRC/540 Arts. 2–3; IAEA Services Series 21 §6.6";
        s.description = "One line per article for each initial or annual declaration. Every article is answered: "
                        "updated information, \"no change\" or \"nothing to declare\". AIR counts the register "
                        "lines for the year and flags answers that do not match them.";
        s.fields = {
            F("year", "Declaration year", FieldType::Integer, true),
            F("declaration", "Declaration", FieldType::Choice, true, true,
              {"Initial declaration (180 days)", "Annual update (15 May)", "Quarterly — Annex II exports"}),
            F("article", "Article", FieldType::Choice, true, true,
              {"2.a.(i) — R&D funded or controlled by the State", "2.b.(i) — other enrichment / reprocessing R&D",
               "2.a.(ii) — operational activities (on IAEA request)", "2.a.(iii) — sites",
               "2.a.(iv) — Annex I activities", "2.a.(v) — mines and concentration plants",
               "2.a.(vi)(a) — pre-34(c) holdings", "2.a.(vi)(b) — pre-34(c) exports (non-nuclear)",
               "2.a.(vi)(c) — pre-34(c) imports (non-nuclear)", "2.a.(vii) — exempted material",
               "2.a.(viii) — Pu/HEU/U-233 waste", "2.a.(ix)(a) — Annex II exports",
               "2.a.(x) — ten-year plans", "2.b.(ii) — functionally related activities (on IAEA request)"}),
            F("answer", "Answer", FieldType::Choice, true, true,
              {"Updated information", "No change", "Nothing to declare", "Not applicable (no IAEA request)"}),
            F("submitted", "Submitted on", FieldType::Date),
            F("reference", "Reference", FieldType::Text),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        auto lines = [](const QVariantMap &p) -> int {
            const QString a = str(p, "article");
            const int year = p.value("year").toInt();
            QString module, match, field;
            if (a.startsWith("2.a.(i) "))        { module = "ap_rd"; field = "article"; match = "2.a.(i)"; }
            else if (a.startsWith("2.b.(i)"))    { module = "ap_rd"; field = "article"; match = "2.b.(i)"; }
            else if (a.startsWith("2.a.(ii)"))   { module = "ap_rd"; field = "article"; match = "2.a.(ii)"; }
            else if (a.startsWith("2.a.(iii)"))  module = "ap_site";
            else if (a.startsWith("2.a.(iv)"))   module = "ap_manufacturing";
            else if (a.startsWith("2.a.(v) "))   module = "ap_mines";
            else if (a.startsWith("2.a.(vi)(a)")) { module = "ap_source_material"; field = "category"; match = "(a)"; }
            else if (a.startsWith("2.a.(vi)(b)")) { module = "ap_source_material"; field = "category"; match = "(b)"; }
            else if (a.startsWith("2.a.(vi)(c)")) { module = "ap_source_material"; field = "category"; match = "(c)"; }
            else if (a.startsWith("2.a.(vii)"))  module = "ap_exempted";
            else if (a.startsWith("2.a.(viii)")) module = "ap_waste";
            else if (a.startsWith("2.a.(ix)"))   { module = "ap_annex2_exports"; field = "category"; match = "(a)"; }
            else if (a.startsWith("2.a.(x)"))    module = "ap_plans";
            else if (a.startsWith("2.b.(ii)"))   module = "ap_functional";
            if (module.isEmpty()) return -1;
            int n = 0;
            for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords(module)) {
                const QVariantMap &o = r.payload;
                if (!field.isEmpty() && !str(o, field).startsWith(match)) continue;
                const int y = module == "ap_annex2_exports" ? dateOf(o, "date").year() : o.value("year").toInt();
                if (y == year) ++n;
            }
            return n;
        };
        s.computed = {
            {"Register lines", [lines](const QVariantMap &p) {
                 const int n = lines(p);
                 return n < 0 ? QString("—") : QString::number(n); }, nullptr},
            {"Consistency", [lines](const QVariantMap &p) {
                 const int n = lines(p);
                 const QString a = str(p, "answer");
                 if (a == "Nothing to declare" && n > 0) return QString("Register has %1 line(s)").arg(n);
                 if (a == "Updated information" && n == 0) return QString("No register lines for the year");
                 return QString("OK"); },
             [lines](const QVariantMap &p) {
                 const int n = lines(p);
                 const QString a = str(p, "answer");
                 return (a == "Nothing to declare" && n > 0) || (a == "Updated information" && n == 0); }},
        };
    }
    else if (key == "ap_functional") {
        s.agreement = "AP"; s.code = "3.14"; s.title = "Activities Functionally Related to a Site";
        s.legalRef = "INFCIRC/540 Art. 2.b.(ii); IAEA Services Series 21 §6";
        s.description = "Only on a specific request of the IAEA: a general description of activities, and who carries "
                        "them out, at locations the IAEA has identified outside a site that it considers might be "
                        "functionally related to the activities of that site. The State makes every reasonable effort "
                        "to provide the information.";
        s.fields = {
            F("request_date", "IAEA request received on", FieldType::Date, true),
            F("request_ref", "IAEA request reference", FieldType::Text, true),
            F("site", "Site the activities may relate to", FieldType::Text, true),
            F("location", "Location identified by the IAEA", FieldType::Text, true),
            F("entity", "Person or entity carrying out the activities", FieldType::Text, true),
            F("year", "Declaration year", FieldType::Integer, true),
            F("provided", "Information provided on", FieldType::Date),
            F("status", "Status", FieldType::Choice, true, true, kStatusDeclaration),
            F("description", "General description of the activities", FieldType::MultiLine, true, false),
        };
        s.computed = {
            {"Open since", [](const QVariantMap &p) {
                 if (!str(p, "provided").isEmpty()) return QString("Provided");
                 const QDate r = dateOf(p, "request_date");
                 return r.isValid() ? QString("%1 days").arg(r.daysTo(QDate::currentDate())) : QString("—"); },
             [](const QVariantMap &p) {
                 const QDate r = dateOf(p, "request_date");
                 return str(p, "provided").isEmpty() && r.isValid() && r.daysTo(QDate::currentDate()) > 60; }},
        };
    }

    // ──────────────────────── Radioactive sources ──────────────────────────
    else if (key == "rs_authorization") {
        s.agreement = "RS"; s.code = "4.1"; s.title = "Licences and Authorizations";
        s.legalRef = kRsLegal;
        s.description = "Every licensee authorized by the regulatory body to possess or use radioactive sources: the "
                        "practice, the highest source category allowed, the sites and the validity of the licence. "
                        "Licences expiring within 60 days are flagged.";
        s.fields = {
            F("licensee", "Licensee", FieldType::Text, true),
            F("licence_no", "Licence / authorization no.", FieldType::Text, true),
            F("practice", "Practice", FieldType::EditableChoice, true, true, rsPractices()),
            F("max_category", "Highest category authorized", FieldType::Choice, true, true,
              {"Category 1", "Category 2", "Category 3", "Category 4", "Category 5"}),
            F("sites", "Authorized sites", FieldType::Text, true),
            F("rpo", "Radiation protection officer", FieldType::Text),
            F("issued", "Issued on", FieldType::Date, true),
            F("expiry", "Valid until", FieldType::Date, true),
            F("status", "Status", FieldType::Choice, true, true,
              {"Active", "Under renewal", "Suspended", "Expired", "Revoked"}),
            F("conditions", "Licence conditions / remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Validity", [](const QVariantMap &p) {
                 const QDate e = dateOf(p, "expiry");
                 if (!e.isValid()) return QString("—");
                 const qint64 d = QDate::currentDate().daysTo(e);
                 return d < 0 ? QString("Expired %1 days ago").arg(-d) : QString("%1 days left").arg(d); },
             [](const QVariantMap &p) {
                 const QDate e = dateOf(p, "expiry");
                 return str(p, "status") == "Active" && e.isValid() && QDate::currentDate().daysTo(e) <= 60; }},
        };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            if (dateOf(p, "expiry").isValid() && dateOf(p, "issued").isValid() && dateOf(p, "expiry") <= dateOf(p, "issued"))
                w << "The licence expires before it is issued.";
            if (str(p, "status") == "Active" && dateOf(p, "expiry").isValid() && dateOf(p, "expiry") < QDate::currentDate())
                w << "The licence is past its validity but marked Active.";
            return w;
        };
    }
    else if (key == "rs_source") {
        s.agreement = "RS"; s.code = "4.2"; s.title = "Sealed Source Register";
        s.legalRef = kRsLegal + QStringLiteral("; IAEA RS-G-1.9 (categorization); NSS 11 (security levels)");
        s.description = "One line per sealed source. AIR decays the activity to today, works out A/D and the IAEA "
                        "category from the radionuclide's D-value (IAEA EPR-D-VALUES 2006) and the security level. "
                        "Category 1 and 2 sources are flagged.";
        s.fields = {
            F("source_id", "Source serial / ID", FieldType::Text, true),
            T(F("nuclide", "Radionuclide", FieldType::EditableChoice, true, true, RadioSources::nuclideNames()),
              "Choose from the list so AIR can work out decay and the category."),
            F("activity", "Activity", FieldType::Decimal, true, true, {}, QString(), 4),
            F("unit", "Unit", FieldType::Choice, true, true, RadioSources::activityUnits()),
            F("ref_date", "Activity reference date", FieldType::Date, true),
            F("manufacturer", "Manufacturer", FieldType::Text),
            F("model", "Source model", FieldType::Text, false, false),
            F("device", "Device / container and serial", FieldType::Text),
            F("practice", "Practice", FieldType::EditableChoice, true, true, rsPractices()),
            F("licensee", "Licensee", FieldType::Text, true),
            F("licence_no", "Licence no.", FieldType::Text),
            F("location", "Site / storage location", FieldType::Text, true),
            F("received", "Received on", FieldType::Date),
            F("status", "Status", FieldType::Choice, true, true, rsSourceStatus()),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Activity today", [](const QVariantMap &p) { return RadioSources::formatBq(rsActivityToday(p)); }, nullptr},
            {"A/D", [](const QVariantMap &p) {
                 const double ad = RadioSources::aOverD(rsActivityToday(p), str(p, "nuclide"));
                 return ad < 0 ? QString("—") : QString::number(ad, 'g', 3); }, nullptr},
            {"Category", [](const QVariantMap &p) { return RadioSources::categoryText(rsCategory(p)); },
             [](const QVariantMap &p) { const int c = rsCategory(p); return c == 1 || c == 2; }},
            {"Security level", [](const QVariantMap &p) {
                 const int c = rsCategory(p);
                 return c == 1 ? QString("A") : c == 2 ? QString("B") : c == 3 ? QString("C")
                      : c > 3 ? QString("Prudent management") : QString("—"); }, nullptr},
        };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            if (!RadioSources::nuclide(str(p, "nuclide"), nullptr))
                w << "The radionuclide is not in AIR's list: decay and category cannot be worked out.";
            if (dateOf(p, "ref_date") > QDate::currentDate()) w << "The activity reference date is in the future.";
            if (num(p, "activity") <= 0) w << "Enter the activity of the source.";
            return w;
        };
    }
    else if (key == "rs_movement") {
        s.agreement = "RS"; s.code = "4.3"; s.title = "Source Movements";
        s.legalRef = kRsLegal + QStringLiteral("; Code of Conduct paras. 23-29");
        s.description = "Every receipt, transfer, import, export, move between sites, return to the supplier and "
                        "disposal of a source. Imports and exports of Category 1 and 2 sources also need the "
                        "notification or consent recorded in 4.4.";
        s.fields = {
            F("date", "Date", FieldType::Date, true),
            F("type", "Movement", FieldType::Choice, true, true, rsMovementTypes()),
            T(F("source_id", "Source serial / ID", FieldType::SourceId, true),
              "Choose a source of the register (4.2): AIR fills the radionuclide, the activity on the date and "
              "the holder, and updates the register when the movement is saved. A new source received or "
              "imported is added to the register."),
            F("nuclide", "Radionuclide", FieldType::EditableChoice, false, true, RadioSources::nuclideNames()),
            F("activity", "Activity on the date", FieldType::Decimal, true, true, {}, QString(), 4),
            F("unit", "Unit", FieldType::Choice, true, true, RadioSources::activityUnits()),
            F("from", "From (licensee / site)", FieldType::Text),
            F("to", "To (licensee / site)", FieldType::Text, true),
            F("country", "Country (import / export)", FieldType::Country),
            F("authorization", "Authorization / consent reference", FieldType::Text),
            F("transport", "Transport document", FieldType::Text, false, false),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Category", [](const QVariantMap &p) { return RadioSources::categoryText(rsCategory(p, false)); },
             [](const QVariantMap &p) { const int c = rsCategory(p, false); return c == 1 || c == 2; }},
            {"Requirement", [](const QVariantMap &p) {
                 const QString t = str(p, "type");
                 if (!rsCrossBorder(t)) return QString("Licensee records; regulatory body informed");
                 const QString problem = rsCrossBorderProblem(p);
                 if (!problem.isEmpty()) return problem;
                 const int c = rsCategory(p, false);
                 return (c == 1 || c == 2) ? QString("Covered by 4.4") : RadioSources::importExportRequirement(c); },
             [](const QVariantMap &p) { return !rsCrossBorderProblem(p).isEmpty(); }},
        };
        // Fills what the register knows about the source.
        s.complete = [](QVariantMap &p) {
            const SafeguardsRecord src = rsFindSource(str(p, "source_id"));
            if (src.id <= 0) return;
            const QVariantMap &r = src.payload;
            if (str(p, "nuclide").isEmpty()) p["nuclide"] = str(r, "nuclide");
            if (num(p, "activity") <= 0) {
                const QString unit = str(r, "unit");
                const double bq = RadioSources::decayed(rsActivity(r), str(r, "nuclide"), dateOf(r, "ref_date"),
                                                        dateOf(p, "date").isValid() ? dateOf(p, "date") : QDate::currentDate());
                const double perUnit = RadioSources::toBq(1.0, unit);
                if (bq > 0 && perUnit > 0) { p["activity"] = bq / perUnit; p["unit"] = unit; }
            }
            if (str(p, "from").isEmpty() && !rsIncoming(str(p, "type"))) p["from"] = str(r, "licensee");
        };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            const QString t = str(p, "type");
            const QString serial = str(p, "source_id");
            const SafeguardsRecord src = rsFindSource(serial);
            const QString status = src.id > 0 ? str(src.payload, "status") : QString();
            if (src.id <= 0 && !rsIncoming(t))
                w << QString("Source %1 is not in the Sealed Source Register (4.2): check the serial, or add the "
                             "source there first.").arg(serial);
            if (src.id > 0 && !rsIncoming(t) && rsGone(status))
                w << QString("Source %1 is recorded as \"%2\" in 4.2.").arg(serial, status);
            if (src.id > 0 && rsIncoming(t) && !rsGone(status))
                w << QString("Source %1 is already in the register, held by %2 (%3).")
                         .arg(serial, str(src.payload, "licensee"), status);
            if (src.id > 0 && !str(p, "nuclide").isEmpty()
                && rsNuclideKey(str(p, "nuclide")) != rsNuclideKey(str(src.payload, "nuclide")))
                w << QString("The register has %1 for source %2, this movement %3.")
                         .arg(str(src.payload, "nuclide"), serial, str(p, "nuclide"));
            if (src.id > 0 && !rsIncoming(t) && !str(p, "from").isEmpty() && !str(src.payload, "licensee").isEmpty()
                && !str(p, "from").contains(str(src.payload, "licensee"), Qt::CaseInsensitive)
                && !str(src.payload, "licensee").contains(str(p, "from"), Qt::CaseInsensitive))
                w << QString("The register shows source %1 held by %2, not %3.")
                         .arg(serial, str(src.payload, "licensee"), str(p, "from"));
            if (str(p, "nuclide").isEmpty()) w << "The radionuclide is missing.";
            if (num(p, "activity") <= 0) w << "The activity on the date is missing.";
            if (rsCrossBorder(t) && str(p, "country").isEmpty()) w << "An import or export needs the other country.";
            const QString problem = rsCrossBorderProblem(p);
            if (!problem.isEmpty()) w << problem;
            return w;
        };
        // Carries the movement into the source register (4.2).
        s.apply = [](const QVariantMap &p) -> QString {
            const QString t = str(p, "type");
            const QString serial = str(p, "source_id");
            const QString date = str(p, "date");
            const SafeguardsRecord src = rsFindSource(serial);
            auto &db = DatabaseManager::instance();
            if (src.id <= 0) {
                if (!rsIncoming(t)) return QString();
                QVariantMap n{{"source_id", serial}, {"nuclide", str(p, "nuclide")}, {"activity", num(p, "activity")},
                              {"unit", str(p, "unit")}, {"ref_date", date}, {"licensee", str(p, "to")},
                              {"location", str(p, "to")}, {"received", date}, {"status", "In use"},
                              {"notes", QString("Added from the movement of %1 (4.3).").arg(date)}};
                if (db.addRecord("rs_source", n) < 0)
                    return QString("Source %1 could not be added to the Sealed Source Register (4.2).").arg(serial);
                return QString("Source %1 was added to the Sealed Source Register (4.2), held by %2. "
                               "Complete its practice, device and site there.").arg(serial, str(p, "to"));
            }
            QVariantMap r = src.payload;
            const QVariantMap before = r;
            if (rsIncoming(t)) {
                r["licensee"] = str(p, "to"); r["location"] = str(p, "to"); r["received"] = date; r["status"] = "In use";
            } else if (t.startsWith("Transfer")) {
                r["licensee"] = str(p, "to"); r["location"] = str(p, "to"); r["received"] = date;
            } else if (t.startsWith("Export")) {
                r["status"] = "Exported";
            } else if (t.startsWith("Return")) {
                r["status"] = "Returned to supplier";
            } else if (t.startsWith("Move")) {
                r["location"] = str(p, "to");
            } else if (t.startsWith("Declared disused")) {
                r["status"] = "Disused";
            } else if (t.startsWith("Sent to central storage")) {
                r["licensee"] = str(p, "to"); r["location"] = str(p, "to"); r["status"] = "In storage";
            } else if (t.startsWith("Disposal")) {
                r["status"] = "Disposed";
            }
            if (r == before) return QString();
            if (Submissions::isLocked("rs_source", src.id))
                return QString("Source %1 is with the regulatory body for review in 4.2, so the register was not "
                               "updated. Change it there when the review is finished: %2.")
                    .arg(serial, t.toLower());
            if (!db.updateRecord(src.id, r))
                return QString("The Sealed Source Register (4.2) could not be updated for source %1.").arg(serial);
            return QString("Sealed Source Register (4.2) updated: source %1 is now %2, held by %3 at %4.")
                .arg(serial, str(r, "status").toLower(), str(r, "licensee"), str(r, "location"));
        };
    }
    else if (key == "rs_import_export") {
        s.agreement = "RS"; s.code = "4.4"; s.title = "Import and Export Notifications and Consents";
        s.legalRef = QStringLiteral("Code of Conduct on the Safety and Security of Radioactive Sources; "
                                    "Guidance on the Import and Export of Radioactive Sources");
        s.description = "Category 1: the exporting State asks the importing State for consent and notifies it at "
                        "least 7 days before each shipment. Category 2: notification at least 7 days before "
                        "shipment. AIR checks the dates against the category of the sources.";
        s.fields = {
            F("direction", "Direction", FieldType::Choice, true, true, {"Export", "Import"}),
            F("country", "Other State", FieldType::Country, true),
            F("counterpart", "Recipient / supplier", FieldType::Text, true),
            F("nuclide", "Radionuclide", FieldType::EditableChoice, true, true, RadioSources::nuclideNames()),
            F("activity", "Activity per source", FieldType::Decimal, true, true, {}, QString(), 4),
            F("unit", "Unit", FieldType::Choice, true, true, RadioSources::activityUnits()),
            F("sources", "Number of sources", FieldType::Integer, true),
            F("consent_requested", "Consent requested on", FieldType::Date),
            F("consent_received", "Consent received on", FieldType::Date),
            F("notified", "Notification sent / received on", FieldType::Date),
            F("shipment", "Shipment date", FieldType::Date, true),
            F("reference", "Reference", FieldType::Text),
            F("status", "Status", FieldType::Choice, true, true,
              {"Planned", "Consent requested", "Consent granted", "Notified", "Shipped", "Received", "Cancelled"}),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Category", [](const QVariantMap &p) { return RadioSources::categoryText(rsCategory(p, false)); }, nullptr},
            {"Compliance", [](const QVariantMap &p) { return rsImportExportCompliance(p); },
             [](const QVariantMap &p) { return !rsImportExportCompliance(p).startsWith("OK"); }},
        };
        s.check = [](const QVariantMap &p) {
            const QString c = rsImportExportCompliance(p);
            return c.startsWith("OK") ? QStringList() : QStringList{c};
        };
    }
    else if (key == "rs_incident") {
        s.agreement = "RS"; s.code = "4.5"; s.title = "Lost, Stolen, Found or Damaged Sources";
        s.legalRef = kRsLegal + QStringLiteral("; Code of Conduct paras. 13-14; IAEA ITDB / USIE where applicable");
        s.description = "Report a lost, stolen or damaged source, or an orphan source found, to the regulatory body at "
                        "once. Events with possible effects abroad are notified to the IAEA and the States concerned.";
        s.fields = {
            F("date", "Discovered on", FieldType::Date, true),
            F("type", "Event", FieldType::Choice, true, true,
              {"Lost", "Stolen", "Found (orphan source)", "Damaged / leaking", "Unauthorized possession or use", "Other"}),
            F("source_id", "Source serial / ID", FieldType::Text),
            F("nuclide", "Radionuclide", FieldType::EditableChoice, false, true, RadioSources::nuclideNames()),
            F("activity", "Activity (if known)", FieldType::Decimal, false, true, {}, QString(), 4),
            F("unit", "Unit", FieldType::Choice, false, true, RadioSources::activityUnits()),
            F("location", "Location", FieldType::Text, true),
            F("reported", "Reported to the regulatory body on", FieldType::Date),
            F("police", "Police / other authority reference", FieldType::Text),
            F("international", "International notification", FieldType::Choice, false, true,
              {"Not required", "IAEA (USIE) notified", "IAEA ITDB reported", "Neighbouring State informed"}),
            F("recovered", "Recovered / made safe on", FieldType::Date),
            F("status", "Status", FieldType::Choice, true, true, {"Open", "Recovered", "Closed"}),
            F("description", "What happened and the action taken", FieldType::MultiLine, true, false),
        };
        s.computed = {
            {"Category", [](const QVariantMap &p) { return RadioSources::categoryText(rsCategory(p, false)); }, nullptr},
            {"Reporting", [](const QVariantMap &p) {
                 const QDate d = dateOf(p, "date"), r = dateOf(p, "reported");
                 if (!r.isValid()) return QString("Not yet reported");
                 const qint64 days = d.isValid() ? d.daysTo(r) : 0;
                 return days <= 1 ? QString("Reported at once") : QString("Reported after %1 days").arg(days); },
             [](const QVariantMap &p) {
                 const QDate d = dateOf(p, "date"), r = dateOf(p, "reported");
                 return !r.isValid() || (d.isValid() && d.daysTo(r) > 1); }},
        };
        s.check = [](const QVariantMap &p) {
            QStringList w;
            if (str(p, "reported").isEmpty()) w << "The event must be reported to the regulatory body at once.";
            if (str(p, "status") == "Recovered" && str(p, "recovered").isEmpty()) w << "Enter the date it was recovered.";
            return w;
        };
    }
    else if (key == "rs_inventory") {
        s.agreement = "RS"; s.code = "4.6"; s.title = "Annual Source Inventory";
        s.legalRef = kRsLegal;
        s.description = "Each licensee's yearly physical check of its sources, declared to the regulatory body. AIR "
                        "compares the number found with the sources held by the licensee in the register (4.2).";
        s.fields = {
            F("year", "Year", FieldType::Integer, true),
            F("licensee", "Licensee", FieldType::Text, true),
            F("licence_no", "Licence no.", FieldType::Text),
            F("verified", "Physical check on", FieldType::Date, true),
            F("found", "Sources found", FieldType::Integer, true),
            F("submitted", "Declared to the regulatory body on", FieldType::Date),
            F("statement", "Statement / discrepancies", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"In register", [](const QVariantMap &p) { return QString::number(rsHeldBy(str(p, "licensee"))); }, nullptr},
            {"Check", [](const QVariantMap &p) {
                 const int n = rsHeldBy(str(p, "licensee"));
                 return n == p.value("found").toInt() ? QString("OK") : QString("Register has %1").arg(n); },
             [](const QVariantMap &p) { return rsHeldBy(str(p, "licensee")) != p.value("found").toInt(); }},
        };
    }
    else if (key == "rs_correspondence") {
        s.agreement = "RS"; s.code = "4.7"; s.title = "Regulatory Communications";
        s.legalRef = kRsLegal;
        s.description = "Letters, inspection findings, requests and notices between the licensees and the regulatory "
                        "body, with the response each one needs and when.";
        s.fields = {
            F("received", "Date", FieldType::Date, true),
            F("direction", "Direction", FieldType::Choice, true, true,
              {"From the regulatory body", "To the regulatory body"}),
            F("licensee", "Licensee", FieldType::Text, true),
            F("type", "Communication", FieldType::EditableChoice, true, true,
              {"Inspection finding", "Request for information", "Enforcement notice", "Application",
               "Notification", "Other"}),
            F("reference", "Reference", FieldType::Text),
            F("subject", "Subject", FieldType::Text, true),
            F("due", "Response due", FieldType::Date),
            F("responded", "Responded on", FieldType::Date),
            F("status", "Status", FieldType::Choice, true, true, {"Open", "Responded", "No response required", "Closed"}),
            F("notes", "Action taken / remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Response", [](const QVariantMap &p) {
                 if (!str(p, "responded").isEmpty()) return QString("Responded");
                 const QDate d = dateOf(p, "due");
                 return d.isValid() ? QString("Due %1").arg(iso(d)) : QString("—"); },
             [](const QVariantMap &p) {
                 return str(p, "status") == "Open" && str(p, "responded").isEmpty() && overdue(dateOf(p, "due")); }},
        };
    }
    return s;
}

} // namespace ModuleCatalog
