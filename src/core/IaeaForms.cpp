#include "IaeaForms.h"
#include "Session.h"
#include "../modules/ModuleSpec.h"
#include <QSettings>
#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QMap>
#include <QTextDocument>
#include <QPrinter>
#include <QPageSize>
#include <QPageLayout>
#include <algorithm>

namespace IaeaForms {
namespace {

QString esc(const QString &s) { return s.toHtmlEscaped().replace("\n", "<br>"); }
QString str(const QVariantMap &p, const QString &k) { return p.value(k).toString().trimmed(); }

QString styleSheet() {
    return "<style>"
           "body { font-family: Helvetica; font-size: 9pt; }"
           "h2 { text-align: center; font-size: 14pt; margin-bottom: 0px; }"
           "h3 { font-size: 11pt; margin-top: 10px; margin-bottom: 4px; }"
           ".sub { text-align: center; font-size: 8.5pt; color: #333; margin-top: 2px; }"
           "table.box { width: 100%; border-collapse: collapse; }"
           "table.box td { border: 1px solid black; padding: 4px; font-size: 9pt; vertical-align: top; }"
           "table.box td.k { background-color: #f0f0f0; font-weight: bold; width: 28%; }"
           "table.data { width: 100%; border-collapse: collapse; margin-top: 6px; }"
           "table.data th, table.data td { border: 1px solid black; padding: 3px; vertical-align: top; font-size: 8pt; }"
           "table.data th { background-color: #f0f0f0; font-weight: bold; text-align: center; }"
           "td.num { text-align: right; }"
           ".note { font-size: 7.5pt; color: #333; margin-top: 8px; }"
           "</style>";
}

QString kv(const QString &k, const QString &v) {
    return "<tr><td class='k'>" + esc(k) + "</td><td>" + (v.isEmpty() ? QString("&nbsp;") : esc(v)) + "</td></tr>";
}

QString stateLine() {
    QSettings s;
    const QString name = s.value("Org/stateName").toString(), code = s.value("Org/stateCode").toString();
    return name.isEmpty() ? code : QString("%1 (%2)").arg(name, code);
}

// Part 1 — information on the State and the SRA (common to both forms).
QString part1(const QString &title, const QList<QPair<QString, QString>> &extra) {
    QSettings s;
    QString h = "<h3>" + esc(title) + "</h3><table class='box' width='100%' cellspacing='0'>";
    h += kv("State", stateLine());
    h += kv("Name of organisation (SRA)", s.value("Org/authority").toString());
    h += kv("Visiting address", s.value("Org/sraVisitAddress").toString());
    h += kv("Mailing address", s.value("Org/sraMailAddress").toString());
    h += kv("Responsible official", s.value("Org/sraOfficial").toString());
    h += kv("Telephone", s.value("Org/sraPhone").toString());
    h += kv("Email", s.value("Org/sraEmail").toString());
    for (const auto &e : extra) h += kv(e.first, e.second);
    h += "</table>";
    return h;
}

QString footer() {
    return QString("<p class='note'>Prepared by %1 (%2) on %3 with AIR — Atom Inventory Record. "
                   "Records failing SHA-256 signature verification are marked ALTERED.</p>")
            .arg(esc(Session::instance().username()), esc(Session::instance().role()),
                 QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm"));
}

QString weightText(const QVariantMap &p) {
    const double w = p.value("weight").toDouble();
    QString unit = str(p, "unit");
    if (unit.isEmpty()) unit = "g";
    return QString::number(w, 'f', w == qRound64(w) ? 0 : 3) + " " + unit;
}

// ── Report on Nuclear Material (SVS-22 Appendix 2) ──────────────────────────
QString nuclearMaterialReport(const QList<SafeguardsRecord> &records) {
    // Location information from the SQP location register (1.7), matched by name.
    QMap<QString, QVariantMap> lofs;
    for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("sqp_lof"))
        lofs.insert(str(r.payload, "name").toLower(), r.payload);

    QMap<QString, QList<SafeguardsRecord>> byLocation;
    QStringList order;
    QDate asOf;
    bool update = false, anyLive = false;
    for (const SafeguardsRecord &r : records) {
        const QString loc = str(r.payload, "location");
        if (!byLocation.contains(loc)) order << loc;
        byLocation[loc] << r;
        const QDate d = QDate::fromString(str(r.payload, "as_of_date"), "yyyy-MM-dd");
        if (d.isValid() && (!asOf.isValid() || d > asOf)) asOf = d;
        const QString st = str(r.payload, "line_status");
        if (st == "Added" || st == "Changed" || st == "Deleted" || st == "Unchanged") update = true;
        if (st != "Deleted") anyLive = true;
    }

    QString h = "<html><head>" + styleSheet() + "</head><body>";
    h += "<h2>REPORT ON NUCLEAR MATERIAL</h2>";
    h += QString("<p class='sub'>%1 — Small Quantities Protocol (INFCIRC/153 para. 62; GOV/INF/276/Mod.1)</p>")
             .arg(update ? "Update of the report" : "Initial report");
    h += part1("PART 1 — STATE AND SRA INFORMATION", {
        {"Type of report", update ? "Update (changes marked)" : "Initial report"},
        {"Inventory as of", asOf.isValid() ? asOf.toString("dd-MM-yyyy") : QString()},
        {"Reporting date", QDate::currentDate().toString("dd-MM-yyyy")},
        {"No nuclear material in the State", anyLive ? "☐" : "☒"},
        {"Number of locations (Part 2 pages)", QString::number(order.size())},
    });

    int page = 0;
    for (const QString &loc : order) {
        ++page;
        QList<SafeguardsRecord> lines = byLocation.value(loc);
        std::sort(lines.begin(), lines.end(), [](const SafeguardsRecord &a, const SafeguardsRecord &b) {
            return a.payload.value("entry_no").toInt() < b.payload.value("entry_no").toInt();
        });
        const QVariantMap first = lines.first().payload;
        const QVariantMap lof = lofs.value(loc.toLower());
        auto pick = [&](const QString &k1, const QString &k2) {
            const QString v = str(first, k1);
            return v.isEmpty() ? str(lof, k2) : v;
        };
        h += "<p style='page-break-before: always'></p>";
        h += QString("<h3>PART 2 — NUCLEAR MATERIAL AT LOCATION &nbsp;&nbsp; (page %1 of %2)</h3>").arg(page).arg(order.size());
        h += "<table class='box' width='100%' cellspacing='0'>";
        h += kv("Name of location", loc);
        h += kv("Geographical location (coordinates)", pick("coordinates", "coordinates"));
        h += kv("Visiting address", str(lof, "visit_address"));
        h += kv("Mailing address", str(lof, "mail_address"));
        h += kv("Owner / operator", pick("owner", "owner"));
        h += kv("Accountancy and control procedures", str(lof, "procedures"));
        h += kv("Date", asOf.isValid() ? asOf.toString("dd-MM-yyyy") : QString());
        h += "</table>";

        h += "<table class='data' width='100%' cellspacing='0'><thead><tr>"
             "<th>(1)<br>Entry no.</th><th>(2)<br>General description and use</th><th>(3)<br>Number of items</th>"
             "<th>(4)<br>Type of material</th><th>(5)<br>Element code</th><th>(6)<br>Weight of element</th>"
             "<th>Enrichment (%)</th><th>Isotope</th><th>Comments</th></tr></thead><tbody>";
        for (const SafeguardsRecord &r : lines) {
            const QVariantMap &p = r.payload;
            const QString st = str(p, "line_status");
            const bool deleted = st == "Deleted", changed = st == "Changed" || st == "Added";
            auto cell = [&](const QString &v, bool num = false) {
                QString t = v.isEmpty() ? QString("&nbsp;") : esc(v);
                if (deleted) t = "<s>" + t + "</s>";
                return QString("<td%1>%2</td>").arg(num ? " class='num'" : "", t);
            };
            const double e = p.value("enrichment").toDouble();
            QString comment = str(p, "comments");
            if (!r.intact) comment = "ALTERED — " + comment;
            if (st == "Added" || st == "Changed" || st == "Deleted")
                comment = QString("[%1%2] %3").arg(st, str(p, "change_date").isEmpty() ? QString()
                                                    : " " + str(p, "change_date"), comment);
            h += changed ? "<tr style='background-color:#d9d9d9;'>" : "<tr>";
            h += cell(str(p, "entry_no")) + cell(str(p, "material")) + cell(str(p, "items"), true)
               + cell(str(p, "form")) + cell(str(p, "element").left(1)) + cell(weightText(p), true)
               + cell(e > 0 ? QString::number(e, 'f', 2) : QString(), true) + cell(str(p, "isotope"))
               + "<td>" + esc(comment) + "</td></tr>";
        }
        h += "</tbody></table>";
    }
    h += "<p class='note'>Element codes: T thorium, P plutonium, N natural uranium, D depleted uranium, "
         "E enriched uranium. Weights are of the element (kg for T, D and N; g for P and E). In updates, deleted "
         "lines are struck through and added or changed lines are shaded; each change is explained in the "
         "comments. Material in mining or ore processing activities is not included (para. 33).</p>";
    h += footer() + "</body></html>";
    return h;
}

// ── Report of Exports and Imports (SVS-22 Appendix 3) ───────────────────────
QString transferReport(const QList<SafeguardsRecord> &records) {
    QList<SafeguardsRecord> exports, imports;
    QDate from, to;
    for (const SafeguardsRecord &r : records) {
        (str(r.payload, "direction") == "Export" ? exports : imports) << r;
        const QDate d = QDate::fromString(str(r.payload, "date"), "yyyy-MM-dd");
        if (!d.isValid()) continue;
        if (!from.isValid() || d < from) from = d;
        if (!to.isValid() || d > to) to = d;
    }
    auto byDate = [](const SafeguardsRecord &a, const SafeguardsRecord &b) {
        return a.payload.value("date").toString() < b.payload.value("date").toString();
    };
    std::sort(exports.begin(), exports.end(), byDate);
    std::sort(imports.begin(), imports.end(), byDate);

    auto ddmmyyyy = [](const QString &iso) {
        const QDate d = QDate::fromString(iso, "yyyy-MM-dd");
        return d.isValid() ? d.toString("dd-MM-yyyy") : QString();
    };
    auto compositionOf = [](const QVariantMap &p) {
        QString c = str(p, "composition");
        const int k = c.indexOf(" (");
        return k > 0 ? c.left(k) : c;
    };
    auto table = [&](const QList<SafeguardsRecord> &list, bool exp) {
        QString t = "<table class='data' width='100%' cellspacing='0'><thead><tr>";
        t += exp ? "<th>Shipping date</th><th>Country of final destination</th><th>Intermediate destinations / transit States</th>"
                   "<th>Estimated date of arrival</th>"
                 : "<th>Date of receipt</th><th>Country of origin</th><th>Transit States</th>"
                   "<th>Date of shipment from origin</th>";
        t += "<th>Material</th><th>Chemical composition</th><th>Category code</th><th>Enrichment (%)</th>"
             "<th>Quantity of contained element (kg)</th><th>Identification / batch-lot</th><th>Remarks</th></tr></thead><tbody>";
        if (list.isEmpty()) t += "<tr><td colspan='11'>Nothing to report.</td></tr>";
        for (const SafeguardsRecord &r : list) {
            const QVariantMap &p = r.payload;
            QString country = str(p, "country");
            const int k = country.indexOf("— ");
            if (k > 0) country = country.mid(k + 2) + " (" + country.left(2) + ")";
            QString remark = str(p, "notes");
            if (exp && ModuleCatalog::isNuclearWeaponState(str(p, "country")) && str(p, "stage").startsWith("Pre"))
                remark = "Voluntary report (NWS). " + remark;
            if (!r.intact) remark = "ALTERED. " + remark;
            const double e = p.value("enrichment").toDouble();
            t += "<tr><td>" + esc(ddmmyyyy(str(p, "date"))) + "</td><td>" + esc(country) + "</td><td>"
               + esc(str(p, "transit")) + "</td><td>" + esc(ddmmyyyy(str(p, "other_date"))) + "</td><td>"
               + esc(str(p, "stage").startsWith("34(c)") ? "34(c)" : "Pre-34(c)") + "</td><td>"
               + esc(compositionOf(p)) + "</td><td>" + esc(str(p, "element").left(1)) + "</td><td class='num'>"
               + (e > 0 ? QString::number(e, 'f', 2) : QString()) + "</td><td class='num'>"
               + QString::number(p.value("weight").toDouble(), 'f', 3) + "</td><td>" + esc(str(p, "lot"))
               + "</td><td>" + esc(remark) + "</td></tr>";
        }
        return t + "</tbody></table>";
    };

    QString h = "<html><head>" + styleSheet() + "</head><body>";
    h += "<h2>REPORT OF EXPORTS AND IMPORTS OF NUCLEAR MATERIAL</h2>";
    h += "<p class='sub'>INFCIRC/153 para. 34(a)–(c); GOV/INF/276/Mod.1 — Small Quantities Protocol</p>";
    h += part1("PART 1 — STATE AND SRA INFORMATION", {
        {"Reporting period", from.isValid() ? QString("%1 to %2").arg(from.toString("dd-MM-yyyy"), to.toString("dd-MM-yyyy")) : QString()},
        {"Reporting date", QDate::currentDate().toString("dd-MM-yyyy")},
        {"Number of exports / imports", QString("%1 / %2").arg(exports.size()).arg(imports.size())},
    });
    h += "<h3>A. EXPORTS</h3>" + table(exports, true);
    h += "<h3>B. IMPORTS</h3>" + table(imports, false);

    QString containers;
    for (const SafeguardsRecord &r : records) {
        if (str(r.payload, "containers").isEmpty()) continue;
        containers += "<tr><td>" + esc(str(r.payload, "direction")) + "</td><td>"
                    + esc(ddmmyyyy(str(r.payload, "date"))) + "</td><td>" + esc(str(r.payload, "lot"))
                    + "</td><td>" + esc(str(r.payload, "containers")) + "</td></tr>";
    }
    if (!containers.isEmpty()) {
        h += "<h3>C. SHIPPING CONTAINERS</h3><table class='data' width='100%' cellspacing='0'><thead><tr><th>Direction</th><th>Date</th>"
             "<th>Batch / lot</th><th>Containers (number, net and gross weight)</th></tr></thead><tbody>"
             + containers + "</tbody></table>";
    }
    h += "<p class='note'>Category code: T thorium, P plutonium, N natural uranium, D depleted uranium, E enriched "
         "uranium. All 34(c) material is reported. Pre-34(c) material is reported unless it is for a specifically "
         "non-nuclear purpose; exports of pre-34(c) material to a nuclear-weapon State are reported voluntarily. "
         "Reports are due at least annually; the IAEA prefers them within 30 days of the transfer.</p>";
    h += footer() + "</body></html>";
    return h;
}

} // namespace

QString formHtml(const QString &module, const QList<SafeguardsRecord> &records) {
    if (module == "sqp_initial_report") return nuclearMaterialReport(records);
    if (module == "sqp_transfer_report") return transferReport(records);
    return QString();
}

bool exportForm(const QString &module, const QString &fileName, const QList<SafeguardsRecord> &records) {
    const QString html = formHtml(module, records);
    if (html.isEmpty()) return false;
    QTextDocument document;
    document.setHtml(html);
    QPrinter printer(QPrinter::PrinterResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setPageSize(QPageSize::A4);
    printer.setPageOrientation(QPageLayout::Landscape);
    printer.setPageMargins(QMarginsF(12, 12, 12, 12), QPageLayout::Millimeter);
    printer.setOutputFileName(fileName);
    document.setPageSize(printer.pageRect(QPrinter::Point).size());
    document.print(&printer);
    return QFile::exists(fileName);
}

} // namespace IaeaForms
