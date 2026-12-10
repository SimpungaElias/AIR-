#include "ModuleSpec.h"
#include <QDate>
#include <QMap>
#include <QtMath>

// =============================================================================
// Catalogue of the register-type operations behind the SQP, CSA and AP menus.
// Legal references: INFCIRC/153 (Corr.) — Comprehensive Safeguards Agreement;
// GOV/INF/276/Mod.1 — modified Small Quantities Protocol; INFCIRC/540 (Corr.)
// — Model Additional Protocol.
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

const QStringList kStatusDeclaration = {"Draft", "Declared", "Updated", "Withdrawn"};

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
    return {"sqp_initial_report", "sqp_annual_report", "sqp_facility_notice", "sqp_exempted",
            "csa_facility", "csa_mba", "csa_kmp", "csa_diq", "csa_special_report", "csa_srd",
            "csa_transfer",
            "ap_rd", "ap_site", "ap_manufacturing", "ap_mines", "ap_source_material",
            "ap_exempted", "ap_waste", "ap_annex2_exports", "ap_plans", "ap_complementary_access"};
}

ModuleSpec spec(const QString &key) {
    ModuleSpec s;
    s.key = key;

    // ─────────────────────────────── SQP ───────────────────────────────────
    if (key == "sqp_initial_report") {
        s.agreement = "SQP"; s.code = "1.2"; s.title = "Initial Report";
        s.legalRef = "INFCIRC/153 para. 62; GOV/INF/276/Mod.1";
        s.description = "One-time declaration of all nuclear material in the State, by location, "
                        "as of the date the agreement entered into force. Each line is one holding.";
        s.fields = {
            F("as_of_date", "Inventory as of", FieldType::Date, true),
            F("location", "Location / holder", FieldType::Text, true, true, {}, "e.g. University physics department"),
            F("material", "Material description", FieldType::Text, true, true, {}, "e.g. Depleted uranium shielding"),
            F("element", "Element", FieldType::Element, true),
            F("form", "Physical / chemical form", FieldType::EditableChoice, false, true,
              {"Metal", "Oxide (UO2)", "Oxide (U3O8)", "UF6", "Nitrate / solution", "Sealed source", "Alloy", "Other"}),
            F("weight", "Element weight (g)", FieldType::Decimal, true),
            F("fissile", "Fissile isotope weight (g)", FieldType::Decimal),
            F("enrichment", "Enrichment (wt% U-235)", FieldType::Decimal, false, true, {}, QString(), 4),
            F("items", "No. of items", FieldType::Integer),
            F("use", "Use", FieldType::EditableChoice, false, true,
              {"Research", "Medical", "Industrial", "Shielding / counterweight", "Storage", "Other"}),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Effective kg", [](const QVariantMap &p) {
                 return fmt(effectiveKilograms(elementCode(p), num(p, "weight"), num(p, "enrichment")), 5); },
             nullptr},
        };
    }
    else if (key == "sqp_annual_report") {
        s.agreement = "SQP"; s.code = "1.3"; s.title = "Annual Inventory Change Report";
        s.legalRef = "GOV/INF/276/Mod.1; INFCIRC/153 paras. 62–64";
        s.description = "Yearly report of changes to the nuclear material inventory, or a statement "
                        "that no change occurred during the reporting year.";
        s.fields = {
            F("year", "Reporting year", FieldType::Integer, true),
            F("report_type", "Report type", FieldType::Choice, true, true,
              {"Inventory change", "No change statement"}),
            F("change_date", "Date of change", FieldType::Date),
            F("change_code", "Inventory change code", FieldType::EditableChoice, false, true, inventoryChangeCodes()),
            F("element", "Element", FieldType::Element),
            F("weight", "Element weight (g)", FieldType::Decimal),
            F("fissile", "Fissile isotope weight (g)", FieldType::Decimal),
            F("counterpart", "Shipper / receiver", FieldType::Text),
            F("reference", "Document reference", FieldType::Text),
            F("submitted", "Submitted to IAEA on", FieldType::Date),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
    }
    else if (key == "sqp_facility_notice") {
        s.agreement = "SQP"; s.code = "1.4"; s.title = "Facility Decision Notification";
        s.legalRef = "GOV/INF/276/Mod.1 (modified SQP); INFCIRC/153 para. 42";
        s.description = "Notify the IAEA as soon as a decision is taken to construct or authorise the "
                        "construction of a facility. Once material is in a facility the SQP no longer applies.";
        s.fields = {
            F("decision_date", "Decision date", FieldType::Date, true),
            F("facility_name", "Facility name", FieldType::Text, true),
            F("facility_type", "Facility type", FieldType::EditableChoice, true, true,
              {"Research reactor", "Power reactor", "Critical assembly", "Conversion plant",
               "Fuel fabrication plant", "Enrichment plant", "Reprocessing plant", "Storage facility", "Other"}),
            F("location", "Location", FieldType::Text),
            F("authority", "Deciding / authorising body", FieldType::Text),
            F("construction", "Planned start of construction", FieldType::Date),
            F("operation", "Planned start of operation", FieldType::Date),
            F("notified", "Notified to IAEA on", FieldType::Date),
            F("status", "Status", FieldType::Choice, true, true, {"Draft", "Notified", "Acknowledged"}),
            F("description", "Description", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Notification", [](const QVariantMap &p) {
                 const QDate d = dateOf(p, "decision_date"), n = dateOf(p, "notified");
                 if (!n.isValid()) return QString("Not yet notified");
                 return QString("%1 days after decision").arg(d.isValid() ? d.daysTo(n) : 0); },
             [](const QVariantMap &p) { return !dateOf(p, "notified").isValid(); }},
        };
    }
    else if (key == "sqp_exempted") {
        s.agreement = "SQP"; s.code = "1.5"; s.title = "Exempted Material Register";
        s.legalRef = "INFCIRC/153 paras. 36–38";
        s.description = "Nuclear material exempted from safeguards, its use, location and any later "
                        "de-exemption or termination.";
        s.fields = {
            F("date", "Exemption date", FieldType::Date, true),
            F("basis", "Exemption basis", FieldType::Choice, true, true,
              {"Para. 36(a) — gram quantities as sensing component",
               "Para. 36(b) — non-nuclear activities (recoverable)",
               "Para. 36(c) — plutonium with > 80% Pu-238",
               "Para. 37 — quantity limits"}),
            F("element", "Element", FieldType::Element, true),
            F("material", "Material description", FieldType::Text, true),
            F("weight", "Element weight (g)", FieldType::Decimal, true),
            F("fissile", "Fissile isotope weight (g)", FieldType::Decimal),
            F("location", "Location", FieldType::Text, true),
            F("use", "Use", FieldType::Text),
            F("status", "Status", FieldType::Choice, true, true, {"Exempted", "De-exempted", "Terminated"}),
            F("status_date", "Status date", FieldType::Date),
            F("reference", "IAEA reference", FieldType::Text),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
    }

    // ─────────────────────────────── CSA ───────────────────────────────────
    else if (key == "csa_facility") {
        s.agreement = "CSA"; s.code = "2.1"; s.title = "Facilities and Locations Outside Facilities";
        s.legalRef = "INFCIRC/153 paras. 42–48, 98, 106";
        s.description = "Register of facilities and locations outside facilities (LOFs) under safeguards.";
        s.fields = {
            F("code", "Facility code", FieldType::Text, true, true, {}, "IAEA facility code"),
            F("name", "Name", FieldType::Text, true),
            F("category", "Category", FieldType::Choice, true, true, {"Facility", "Location outside facility (LOF)"}),
            F("facility_type", "Type", FieldType::EditableChoice, false, true,
              {"Research reactor", "Power reactor", "Critical assembly", "Conversion plant",
               "Fuel fabrication plant", "Enrichment plant", "Reprocessing plant", "Storage facility",
               "Hospital / university / industry (LOF)", "Other"}),
            F("location", "Location", FieldType::Text),
            F("operator", "Operator", FieldType::Text),
            F("status", "Status", FieldType::Choice, true, true,
              {"Planned", "Under construction", "Operating", "Shut down", "Decommissioned"}),
            F("since", "Under safeguards since", FieldType::Date),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
    }
    else if (key == "csa_mba") {
        s.agreement = "CSA"; s.code = "2.1"; s.title = "Material Balance Areas";
        s.legalRef = "INFCIRC/153 paras. 46(b), 110";
        s.description = "Material balance areas (MBAs) used across ICR, LII, NLI, MBR and General Ledger.";
        s.fields = {
            F("code", "MBA code", FieldType::Text, true, true, {}, "e.g. XXA1"),
            F("facility", "Facility", FieldType::Facility, true),
            F("description", "Description", FieldType::Text, true),
            F("responsible", "Responsible officer", FieldType::Text),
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
        s.agreement = "CSA"; s.code = "2.2"; s.title = "Design Information Questionnaire (DIQ)";
        s.legalRef = "INFCIRC/153 paras. 42–48";
        s.description = "Design information provided for each facility, its updates and the design "
                        "information verification (DIV) carried out by the IAEA.";
        s.fields = {
            F("facility", "Facility", FieldType::Facility, true),
            F("diq_type", "DIQ type", FieldType::Choice, true, true, {"Initial DIQ", "Update", "Revision"}),
            F("version", "Version", FieldType::Text),
            F("submitted", "Submitted on", FieldType::Date),
            F("status", "Status", FieldType::Choice, true, true, {"Draft", "Submitted", "Verified (DIV)", "Superseded"}),
            F("div_date", "DIV date", FieldType::Date),
            F("max_inventory", "Maximum inventory", FieldType::Text),
            F("reference", "Reference", FieldType::Text),
            F("purpose", "Facility purpose and description", FieldType::MultiLine, true, false),
            F("material", "Nuclear material handled (form, quantity, enrichment)", FieldType::MultiLine, false, false),
            F("structure", "MBA / KMP structure and measurement system", FieldType::MultiLine, false, false),
            F("containment", "Containment, surveillance and safety features", FieldType::MultiLine, false, false),
        };
    }
    else if (key == "csa_special_report") {
        s.agreement = "CSA"; s.code = "2.6"; s.title = "Special Reports";
        s.legalRef = "INFCIRC/153 para. 68";
        s.description = "Report without delay any unusual incident or circumstance that leads to a loss of "
                        "nuclear material beyond specified limits, or an unexpected change in containment.";
        s.fields = {
            F("incident_date", "Incident date", FieldType::Date, true),
            F("report_date", "Reported to IAEA on", FieldType::Date),
            F("mba", "MBA", FieldType::MBA),
            F("report_type", "Report type", FieldType::Choice, true, true,
              {"Para. 68(a) — loss exceeding limits", "Para. 68(b) — unexpected change in containment",
               "Unusual incident or circumstance", "Other"}),
            F("element", "Element", FieldType::Element),
            F("weight", "Quantity involved (g)", FieldType::Decimal),
            F("status", "Status", FieldType::Choice, true, true, {"Draft", "Submitted", "Closed"}),
            F("reference", "Reference", FieldType::Text),
            F("description", "Description of the incident", FieldType::MultiLine, true, false),
            F("actions", "Corrective actions taken", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Reporting delay", [](const QVariantMap &p) {
                 const QDate i = dateOf(p, "incident_date"), r = dateOf(p, "report_date");
                 if (!r.isValid()) return QString("Not reported");
                 return QString("%1 days").arg(i.isValid() ? i.daysTo(r) : 0); },
             [](const QVariantMap &p) { return !dateOf(p, "report_date").isValid(); }},
        };
    }
    else if (key == "csa_srd") {
        s.agreement = "CSA"; s.code = "2.7"; s.title = "Shipper/Receiver Differences";
        s.legalRef = "INFCIRC/153 paras. 30, 58, 65";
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
        s.legalRef = "INFCIRC/153 paras. 91–97";
        s.description = "Advance notification of exports and imports. Notification is required when a "
                        "transfer exceeds one effective kilogram (para. 104).";
        s.fields = {
            F("direction", "Direction", FieldType::Choice, true, true, {"Export", "Import"}),
            F("counterpart_state", "Counterpart State", FieldType::Country, true),
            F("counterpart_facility", "Counterpart facility", FieldType::Text),
            F("mba", "Local MBA", FieldType::MBA),
            F("notified", "Notified to IAEA on", FieldType::Date),
            F("ship_date", "Shipping / arrival date", FieldType::Date, true),
            F("element", "Element", FieldType::Element, true),
            F("weight", "Element weight (g)", FieldType::Decimal, true),
            F("fissile", "Fissile isotope weight (g)", FieldType::Decimal),
            F("enrichment", "Enrichment (wt% U-235)", FieldType::Decimal, false, true, {}, QString(), 4),
            F("form", "Chemical / physical form", FieldType::Text),
            F("items", "No. of items", FieldType::Integer),
            F("status", "Status", FieldType::Choice, true, true,
              {"Draft", "Notified", "Shipped / received", "Confirmed", "Cancelled"}),
            F("reference", "Reference", FieldType::Text),
            F("notes", "Packaging and remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Effective kg", [](const QVariantMap &p) {
                 return fmt(effectiveKilograms(elementCode(p), num(p, "weight"), num(p, "enrichment")), 5); },
             nullptr},
            {"Advance notice", [](const QVariantMap &p) {
                 const double ekg = effectiveKilograms(elementCode(p), num(p, "weight"), num(p, "enrichment"));
                 const QDate n = dateOf(p, "notified"), d = dateOf(p, "ship_date");
                 if (ekg <= 1.0) return QString("Not required (≤ 1 ekg)");
                 if (!n.isValid()) return QString("Required — not notified");
                 return QString("%1 days before transfer").arg(d.isValid() ? n.daysTo(d) : 0); },
             [](const QVariantMap &p) {
                 const double ekg = effectiveKilograms(elementCode(p), num(p, "weight"), num(p, "enrichment"));
                 const QDate n = dateOf(p, "notified"), d = dateOf(p, "ship_date");
                 return ekg > 1.0 && (!n.isValid() || (d.isValid() && n > d)); }},
        };
    }

    // ─────────────────────────────── AP ────────────────────────────────────
    else if (key == "ap_rd") {
        s.agreement = "AP"; s.code = "3.1"; s.title = "Fuel-Cycle Research & Development";
        s.legalRef = "INFCIRC/540 Art. 2.a.(i), 2.a.(ii), 2.b.(i)";
        s.description = "Nuclear fuel-cycle-related research and development activities not involving "
                        "nuclear material, and agreed operational activities at facilities and LOFs.";
        s.fields = {
            F("article", "Article", FieldType::Choice, true, true,
              {"2.a.(i) — funded, authorised or controlled by the State",
               "2.b.(i) — not funded, authorised or controlled by the State",
               "2.a.(ii) — operational activities at facilities / LOFs (as agreed)"}),
            F("location", "Location", FieldType::Text, true),
            F("organisation", "Organisation", FieldType::Text, true),
            F("activity", "Fuel-cycle area", FieldType::EditableChoice, true, true, fuelCycleActivities()),
            F("funding", "Funding / authorising body", FieldType::Text),
            F("start", "Start date", FieldType::Date),
            F("end", "End date", FieldType::Date),
            F("year", "Declaration year", FieldType::Integer, true),
            F("status", "Status", FieldType::Choice, true, true, kStatusDeclaration),
            F("description", "General description of the activity", FieldType::MultiLine, true, false),
        };
    }
    else if (key == "ap_site") {
        s.agreement = "AP"; s.code = "3.2"; s.title = "Site Description";
        s.legalRef = "INFCIRC/540 Art. 2.a.(iii)";
        s.description = "General description of each building on each site, including its use and, if "
                        "not apparent from that description, its contents. Include a map of the site.";
        s.fields = {
            F("site", "Site", FieldType::Text, true),
            F("facility", "Facility / LOF", FieldType::Facility),
            F("building", "Building identifier", FieldType::Text, true),
            F("map_ref", "Map reference", FieldType::Text),
            F("size", "Approximate size (m²)", FieldType::Decimal, false, true, {}, QString(), 0),
            F("year", "Declaration year", FieldType::Integer, true),
            F("status", "Status", FieldType::Choice, true, true,
              {"Draft", "Declared", "Updated", "Decommissioned", "Withdrawn"}),
            F("use", "Use and contents", FieldType::MultiLine, true, false),
        };
    }
    else if (key == "ap_manufacturing") {
        s.agreement = "AP"; s.code = "3.3"; s.title = "Annex I Manufacturing Activities";
        s.legalRef = "INFCIRC/540 Art. 2.a.(iv), Annex I";
        s.description = "Scale of operations for each location engaged in the activities specified in Annex I.";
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
            F("company", "Company / operator", FieldType::Text, true),
            F("scale", "Scale of operations", FieldType::Text, true, true, {}, "e.g. 200 units per year"),
            F("status", "Operational status", FieldType::Choice, true, true, {"Operating", "Planned", "Ceased"}),
            F("year", "Declaration year", FieldType::Integer, true),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
    }
    else if (key == "ap_mines") {
        s.agreement = "AP"; s.code = "3.4"; s.title = "Uranium & Thorium Mines and Concentration Plants";
        s.legalRef = "INFCIRC/540 Art. 2.a.(v)";
        s.description = "Location, operational status and estimated annual production capacity of mines "
                        "and concentration plants; current annual production on request.";
        s.fields = {
            F("name", "Mine / plant", FieldType::Text, true),
            F("plant_type", "Type", FieldType::Choice, true, true,
              {"Uranium mine", "Thorium mine", "Uranium concentration plant", "Thorium concentration plant"}),
            F("location", "Location", FieldType::Text, true),
            F("status", "Operational status", FieldType::Choice, true, true,
              {"Operating", "Under development", "Standby", "Closed", "Decommissioned"}),
            F("capacity", "Est. annual capacity (t)", FieldType::Decimal, false, true, {}, QString(), 2),
            F("production", "Current annual production (t)", FieldType::Decimal, false, true, {}, QString(), 2),
            F("year", "Declaration year", FieldType::Integer, true),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
    }
    else if (key == "ap_source_material") {
        s.agreement = "AP"; s.code = "3.5"; s.title = "Source Material";
        s.legalRef = "INFCIRC/540 Art. 2.a.(vi)";
        s.description = "Source material that has not reached the composition and purity suitable for fuel "
                        "fabrication or isotopic enrichment: holdings, exports and imports.";
        s.fields = {
            F("category", "Declaration", FieldType::Choice, true, true,
              {"(a) Holdings at a location", "(b) Export", "(c) Import"}),
            F("location", "Location / counterpart State", FieldType::Text, true),
            F("element", "Element", FieldType::Choice, true, true, {"U — Uranium", "T — Thorium"}),
            F("composition", "Chemical composition", FieldType::Text, false, true, {}, "e.g. U3O8 (yellowcake)"),
            F("quantity", "Quantity (t)", FieldType::Decimal, true, true, {}, QString(), 3),
            F("use", "Use or intended use", FieldType::Text),
            F("date", "Transfer date", FieldType::Date),
            F("year", "Declaration year", FieldType::Integer, true),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Threshold", [](const QVariantMap &p) {
                 const bool th = elementCode(p) == "T";
                 const double limit = th ? 20.0 : 10.0;
                 return num(p, "quantity") > limit
                     ? QString("Above %1 t — declarable").arg(limit)
                     : QString("Below %1 t").arg(limit); }, nullptr},
        };
    }
    else if (key == "ap_exempted") {
        s.agreement = "AP"; s.code = "3.6"; s.title = "Exempted and Terminated Material";
        s.legalRef = "INFCIRC/540 Art. 2.a.(vii)";
        s.description = "Quantities, uses and locations of nuclear material exempted from safeguards under "
                        "INFCIRC/153 para. 37, or under para. 36(b) but not yet in a non-nuclear end-use form.";
        s.fields = {
            F("basis", "Basis", FieldType::Choice, true, true,
              {"(a) Exempted — para. 37", "(b) Exempted — para. 36(b), not yet in non-nuclear end-use form"}),
            F("location", "Location", FieldType::Text, true),
            F("element", "Element", FieldType::Element, true),
            F("weight", "Quantity (kg)", FieldType::Decimal, true),
            F("use", "Use", FieldType::Text),
            F("year", "Declaration year", FieldType::Integer, true),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
    }
    else if (key == "ap_waste") {
        s.agreement = "AP"; s.code = "3.7"; s.title = "Intermediate and High-Level Waste";
        s.legalRef = "INFCIRC/540 Art. 2.a.(viii), Art. 3.e";
        s.description = "Location or further processing of intermediate or high-level waste containing "
                        "plutonium, HEU or U-233 on which safeguards have been terminated. Planned "
                        "processing must be declared 180 days in advance.";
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
        s.legalRef = "INFCIRC/540 Art. 2.a.(ix), Art. 3.d, Annex II";
        s.description = "Exports of specified equipment and non-nuclear material (declared within 60 days "
                        "of the end of each quarter) and, on request, confirmation of imports.";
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
            F("end_user", "End user / location", FieldType::Text),
            F("date", "Export / import date", FieldType::Date, true),
            F("licence", "Licence reference", FieldType::Text),
            F("status", "Status", FieldType::Choice, true, true, {"Draft", "Declared"}),
            F("notes", "Remarks", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Quarter", [](const QVariantMap &p) {
                 const QDate d = dateOf(p, "date");
                 return d.isValid() ? QString("%1-Q%2").arg(d.year()).arg((d.month() - 1) / 3 + 1) : QString("—"); },
             nullptr},
            {"Declare by", [](const QVariantMap &p) {
                 const QDate d = dateOf(p, "date");
                 if (!d.isValid()) return QString("—");
                 const int q = (d.month() - 1) / 3;
                 const QDate qEnd = QDate(d.year(), q * 3 + 3, 1).addMonths(1).addDays(-1);
                 return qEnd.addDays(60).toString("yyyy-MM-dd"); },
             [](const QVariantMap &p) {
                 const QDate d = dateOf(p, "date");
                 if (!d.isValid() || p.value("status").toString() == "Declared"
                     || !p.value("category").toString().startsWith("(a)")) return false;
                 const int q = (d.month() - 1) / 3;
                 const QDate qEnd = QDate(d.year(), q * 3 + 3, 1).addMonths(1).addDays(-1);
                 return QDate::currentDate() > qEnd.addDays(60); }},
        };
    }
    else if (key == "ap_plans") {
        s.agreement = "AP"; s.code = "3.9"; s.title = "Ten-Year Fuel-Cycle Plans";
        s.legalRef = "INFCIRC/540 Art. 2.a.(x)";
        s.description = "General plans for the succeeding ten-year period relevant to the development of the "
                        "nuclear fuel cycle (including planned R&D), when approved by the appropriate authorities.";
        s.fields = {
            F("period", "Plan period", FieldType::Text, true, true, {}, "e.g. 2027–2036"),
            F("area", "Fuel-cycle area", FieldType::EditableChoice, true, true, fuelCycleActivities()),
            F("approved_by", "Approved by", FieldType::Text),
            F("approval_date", "Approval date", FieldType::Date),
            F("year", "Declaration year", FieldType::Integer, true),
            F("status", "Status", FieldType::Choice, true, true, kStatusDeclaration),
            F("description", "Plan description", FieldType::MultiLine, true, false),
        };
    }
    else if (key == "ap_complementary_access") {
        s.agreement = "AP"; s.code = "3.10"; s.title = "Complementary Access Log";
        s.legalRef = "INFCIRC/540 Arts. 4–6";
        s.description = "IAEA complementary access visits: purpose, notice given, activities carried out, "
                        "findings and follow-up. Advance notice is normally at least 24 hours.";
        s.fields = {
            F("date", "Access date", FieldType::Date, true),
            F("location", "Location / site", FieldType::Text, true),
            F("purpose", "Purpose", FieldType::Choice, true, true,
              {"Art. 4.a.(i) — absence of undeclared material and activities",
               "Art. 4.a.(ii) — resolve a question or inconsistency",
               "Art. 4.a.(iii) — confirm decommissioned status"}),
            F("notice_hours", "Advance notice (hours)", FieldType::Integer),
            F("inspectors", "IAEA inspectors", FieldType::Text),
            F("escorts", "State / operator escorts", FieldType::Text),
            F("status", "Status", FieldType::Choice, true, true, {"Open", "Follow-up pending", "Closed"}),
            F("activities", "Activities performed (Art. 6)", FieldType::MultiLine, false, false),
            F("findings", "Findings", FieldType::MultiLine, false, false),
            F("follow_up", "Follow-up actions", FieldType::MultiLine, false, false),
        };
        s.computed = {
            {"Notice check", [](const QVariantMap &p) {
                 if (p.value("notice_hours").toString().isEmpty()) return QString("—");
                 return p.value("notice_hours").toInt() < 24 ? QString("Less than 24 h")
                                                             : QString("OK"); },
             [](const QVariantMap &p) {
                 return !p.value("notice_hours").toString().isEmpty() && p.value("notice_hours").toInt() < 24; }},
        };
    }
    return s;
}

} // namespace ModuleCatalog
