#include "Code10Forms.h"
#include "../db/DatabaseManager.h"

#include <QCryptographicHash>
#include <QFont>
#include <QFontMetricsF>
#include <QMap>
#include <QPainter>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QSet>
#include <QSettings>
#include <QSqlQuery>
#include <QtMath>
#include <algorithm>
#include <tuple>

namespace Code10 {
namespace {

// ── Layout of the three forms ────────────────────────────────────────────────
// Each form keeps the format of the IAEA Code 10 form: the same header fields,
// the report-type row, the column headings in the same order (vertical for the
// one-character fields), the card-column numbers and the line-type digit on
// every line. Widths, heights and type sizes are set for a clean, readable
// page: one type size for all headings, one for all entries, and every column
// wide enough for its entries. Coordinates are in form units (1 unit = 1 pixel
// at 100 %); a page is scaled as a whole to the paper or the screen.

enum Field { Static, Country, Facility, Mba, From, To, Date, ReportNo, PageText, Signature };

struct Box {
    QRectF r;
    QString text;          // static text (labels)
    Field field = Static;
    bool white = false;    // entry box
    bool border = true;
    Qt::Alignment align = Qt::AlignLeft | Qt::AlignVCenter;
};

struct Col {
    double x0 = 0, x1 = 0;
    QString head;
    bool vertical = false;
    QString pos;                       // card column printed under the heading
    Qt::Alignment align = Qt::AlignLeft;
    bool shaded = false;               // no entries (MBR: rest of the entry-name field)
};

struct Group { double x0, x1; QString text; };

struct Layout {
    QSizeF size;
    double titleH = 36;
    double headerY1 = 114;             // end of the header block
    double codeY0 = 114, codeY1 = 134; // report-type row
    double groupY0 = 134, groupY1 = 154, headY1 = 254;
    double stripH = 12, rowH = 24;
    int lines = 20;
    int codeCol = 0;                   // column of the report-type code
    QString codeLeft, codeRight, lineDigit;
    QList<Box> boxes;
    QList<Group> groups;
    QList<Col> cols;                   // data columns; the line-type column is last
};

// Type sizes (form units).
const double kTitlePx = 15, kLabelPx = 10, kValuePx = 12, kHeadPx = 9.5, kGroupPx = 10, kDataPx = 11.5, kCardPx = 7.5;

const Qt::Alignment kLeft = Qt::AlignLeft, kRight = Qt::AlignRight, kCenter = Qt::AlignHCenter;

struct Spec { double w; const char *head; const char *pos; Qt::Alignment a; bool vertical; bool shaded; };
Spec H(double w, const char *head, const char *pos, Qt::Alignment a = kLeft) { return {w, head, pos, a, false, false}; }
Spec V(double w, const char *head, const char *pos) { return {w, head, pos, kCenter, true, false}; }

void place(Layout &l, const QList<Spec> &specs, const QList<std::tuple<int, int, const char *>> &groups) {
    double x = 0;
    for (const Spec &sp : specs) {
        Col c;
        c.x0 = x; c.x1 = x + sp.w; c.head = QString::fromUtf8(sp.head); c.pos = sp.pos;
        c.align = sp.a; c.vertical = sp.vertical; c.shaded = sp.shaded;
        l.cols << c;
        x += sp.w;
    }
    for (const auto &g : groups)
        l.groups << Group{l.cols[std::get<0>(g)].x0, l.cols[std::get<1>(g)].x1, QString::fromUtf8(std::get<2>(g))};
    const double W = x;
    const double H = qRound(W / 1.4142);      // A4 landscape
    l.size = QSizeF(W, H);
    l.lines = int((H - l.headY1 - l.stripH - 18) / l.rowH);
}

// Header block: country, facility and MBA on the left; period or date, report
// number, page and signature on the right.
void header(Layout &l, Form f) {
    const double W = l.size.width(), y0 = l.titleH, rh = 26;
    const Qt::Alignment lv = Qt::AlignLeft | Qt::AlignVCenter, rv = Qt::AlignRight | Qt::AlignVCenter;
    auto label = [&](double x, double y, double w, double h, const QString &t) {
        Box b; b.r = QRectF(x, y, w, h); b.text = t; return b;
    };
    auto entry = [&](double x, double y, double w, double h, Field fd, Qt::Alignment a) {
        Box b; b.r = QRectF(x, y, w, h); b.field = fd; b.white = true; b.align = a; return b;
    };
    const char *left[] = {"COUNTRY", "FACILITY", "MATERIAL BALANCE AREA"};
    const Field lf[] = {Country, Facility, Mba};
    for (int i = 0; i < 3; ++i)
        l.boxes << label(0, y0 + rh * i, 200, rh, left[i]) << entry(200, y0 + rh * i, 150, rh, lf[i], lv);

    const double sigW = 210, valW = 130, labW = 220;
    const double rx = W - (labW + valW + sigW);
    if (f == Form::PIR) {
        l.boxes << label(rx, y0, labW, rh, "DATE") << entry(rx + labW, y0, valW, rh, Date, rv);
    } else {
        l.boxes << label(rx, y0, labW, rh, f == Form::ICR ? "PERIOD COVERED BY REPORT FROM" : "REPORTING PERIOD: FROM")
                << entry(rx + labW, y0, valW, rh, From, rv)
                << label(rx + labW + valW, y0, 44, rh, "TO")
                << entry(rx + labW + valW + 44, y0, sigW - 44, rh, To, rv);
    }
    l.boxes << label(rx, y0 + rh, labW, rh, "REPORT NO.") << entry(rx + labW, y0 + rh, valW, rh, ReportNo, rv);
    Box page = label(rx, y0 + 2 * rh, labW + valW, rh, QString()); page.field = PageText;
    l.boxes << page;
    Box sig = entry(rx + labW + valW, y0 + rh, sigW, 2 * rh, Signature, lv);
    l.boxes << sig;
    l.headerY1 = y0 + 3 * rh;
}

Layout icrLayout() {
    Layout l;
    place(l, {
        H(44, "ENTRY NO.", "1", kRight), V(28, "CONTINUATION", "3"), H(76, "DATE OF INVENTORY CHANGE", "4", kCenter),
        H(62, "FROM", "10", kCenter), H(62, "TO", "14", kCenter),
        V(32, "TYPE OF INVENTORY CHANGE", "18"), V(28, "KMP CODE", "20"),
        H(132, "NAME OR NUMBER OF BATCH", "21"), H(60, "NUMBER OF ITEMS IN BATCH", "29", kRight),
        H(118, "MATERIAL DESCRIPTION", "33"), V(28, "ELEMENT", "37"),
        H(110, "WEIGHT OF ELEMENT", "38", kRight), V(32, "UNIT kg/g", "46"),
        H(120, "WEIGHT OF FISSILE ISOTOPES (URANIUM ONLY) (g)", "48", kRight),
        V(28, "ISOTOPE CODE", "56"), V(28, "MEASUR. BASIS", "72"), V(28, "CONCISE NOTE", "73"),
        H(60, "REPORT NO.", "74", kRight), H(48, "ENTRY NO.", "78", kRight), H(28, "", "80", kCenter)},
        {{3, 4, "MBA/COUNTRY"}, {10, 14, "ACCOUNTANCY DATA"}, {17, 18, "CORRECTION TO"}});
    header(l, Form::ICR);
    l.codeCol = 7; l.codeLeft = "3"; l.codeRight = "1"; l.lineDigit = "2";
    return l;
}

Layout pirLayout() {
    Layout l;
    place(l, {
        H(44, "ENTRY NO.", "1", kRight), V(28, "CONTINUATION", "3"), V(28, "KMP CODE", "20"),
        H(170, "NAME OR NUMBER OF BATCH", "21"), H(70, "NUMBER OF ITEMS IN BATCH", "29", kRight),
        H(150, "MATERIAL DESCRIPTION", "33"), V(28, "ELEMENT", "37"),
        H(120, "WEIGHT OF ELEMENT", "38", kRight), V(32, "UNIT kg/g", "46"),
        H(130, "WEIGHT OF FISSILE ISOTOPES (URANIUM ONLY) (g)", "48", kRight),
        V(28, "ISOTOPE CODE", "56"), V(28, "MEASUR. BASIS", "72"), V(28, "CONCISE NOTE", "73"),
        H(60, "REPORT NO.", "74", kRight), H(48, "ENTRY NO.", "78", kRight), H(28, "", "80", kCenter)},
        {{6, 10, "ACCOUNTANCY DATA"}, {13, 14, "CORRECTION TO"}});
    header(l, Form::PIR);
    l.codeCol = 7; l.codeLeft = "5"; l.codeRight = "4"; l.lineDigit = "5";
    return l;
}

Layout mbrLayout() {
    Layout l;
    Spec rest{150, "", "22", kLeft, false, true};
    place(l, {
        H(44, "ENTRY NO.", "1", kRight), V(28, "CONTINUATION", "3"), H(90, "ENTRY NAME", "18", kCenter), rest,
        V(28, "ELEMENT", "37"), H(170, "WEIGHT OF ELEMENT", "38", kRight), V(32, "UNIT kg/g", "46"),
        H(180, "WEIGHT OF FISSILE ISOTOPES (URANIUM ONLY) (g)", "48", kRight),
        V(28, "ISOTOPE CODE", "56"), V(28, "CONCISE NOTE", "73"),
        H(70, "REPORT NO.", "74", kRight), H(56, "ENTRY NO.", "78", kRight), H(28, "", "80", kCenter)},
        {{4, 8, "ACCOUNTANCY DATA"}, {10, 11, "CORRECTION TO"}});
    header(l, Form::MBR);
    l.codeCol = 5; l.codeLeft = "8"; l.codeRight = "6"; l.lineDigit = "7";
    return l;
}

const Layout &layoutFor(Form f) {
    static const Layout icr = icrLayout(), pir = pirLayout(), mbr = mbrLayout();
    return f == Form::ICR ? icr : f == Form::PIR ? pir : mbr;
}

// ── Painting helpers ─────────────────────────────────────────────────────────

const QColor kLabelFill("#f0f0f0");
const QColor kShade("#d9d9d9");
const QColor kRowRule("#a6a6a6");
const QColor kCardInk("#666666");

QFont formFont(double px, bool bold = false) {
    QFont f("Arial");
    f.setStyleHint(QFont::SansSerif);
    f.setPixelSize(qMax(1, qRound(px)));
    f.setBold(bold);
    return f;
}

bool fits(const QRectF &r, const QString &text, double px, bool bold, int flags) {
    const QRectF need = QFontMetricsF(formFont(px, bold)).boundingRect(r, flags, text);
    return need.width() <= r.width() + 0.5 && need.height() <= r.height() + 0.5;
}

// The largest size, at most 'px', at which every text fits its rectangle: one
// type size for a whole set of cells.
double commonSize(const QList<QPair<QRectF, QString>> &cells, double px, bool bold) {
    double size = px;
    for (const auto &c : cells)
        while (size > 6 && !fits(c.first, c.second, size, bold, Qt::AlignCenter | Qt::TextWordWrap)) size -= 0.25;
    return size;
}

QRectF headingRect(const Layout &l, int i) {
    const Col &c = l.cols[i];
    double top = l.groupY0;
    for (const Group &g : l.groups) if (c.x0 >= g.x0 - 0.5 && c.x1 <= g.x1 + 0.5) top = l.groupY1;
    return QRectF(c.x0, top, c.x1 - c.x0, l.headY1 - top);
}

// Text area of a heading: rotated for vertical headings (width and height swapped).
QRectF headingTextRect(const QRectF &r, bool vertical) {
    return vertical ? QRectF(0, 0, r.height() - 8, r.width() - 4) : r.adjusted(3, 3, -3, -3);
}

double headingSize(const Layout &l) {
    QList<QPair<QRectF, QString>> cells;
    for (int i = 0; i < l.cols.size(); ++i)
        if (!l.cols[i].head.isEmpty()) cells << qMakePair(headingTextRect(headingRect(l, i), l.cols[i].vertical), l.cols[i].head);
    return commonSize(cells, kHeadPx, true);
}

void drawHeading(QPainter &p, const QRectF &r, const QString &text, bool vertical, double px) {
    if (text.isEmpty()) return;
    p.setFont(formFont(px, true));
    if (!vertical) { p.drawText(headingTextRect(r, false), Qt::AlignCenter | Qt::TextWordWrap, text); return; }
    // Read from bottom to top, as on the printed form.
    p.save();
    p.translate(r.left() + 2, r.bottom() - 4);
    p.rotate(-90);
    p.drawText(headingTextRect(r, true), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, text);
    p.restore();
}

// One entry: on one line, shortened with "…" if it is longer than the cell.
void drawCell(QPainter &p, const QRectF &r, const QString &text, Qt::Alignment align, double px) {
    if (text.isEmpty()) return;
    const QFont f = formFont(px);
    p.setFont(f);
    const QRectF in = r.adjusted(5, 0, -5, 0);
    const QString shown = QFontMetricsF(f).elidedText(text, Qt::ElideRight, in.width());
    p.drawText(in, int(align | Qt::AlignVCenter), shown);
}

QString fieldText(const Report &r, Field f, int page, int pages) {
    switch (f) {
    case Country:  return r.country;
    case Facility: return r.facility;
    case Mba:      return r.mba;
    case From:     return yymmdd(r.from);
    case To:       return yymmdd(r.to);
    case Date:     return yymmdd(r.date);
    case ReportNo: return r.reportNo;
    case PageText: return QString("PAGE NO. %1 OF %2 PAGES").arg(page + 1).arg(pages);
    default:       return QString();
    }
}

void paintSignature(QPainter &p, const QRectF &box, const Report &r) {
    p.save();
    p.setPen(Qt::black);
    p.setFont(formFont(kLabelPx * 0.85, true));
    p.drawText(box.adjusted(6, 3, -6, -3), Qt::AlignLeft | Qt::AlignTop, "SIGNATURE");
    if (!r.signature.isEmpty()) {
        QFont f("Brush Script MT");
        f.setStyleHint(QFont::Cursive);
        f.setItalic(true);
        f.setPixelSize(19);
        p.setPen(QColor("#1a2a6c"));
        p.setFont(f);
        const QRectF in = box.adjusted(10, 12, -8, -10);
        p.drawText(in, Qt::AlignLeft | Qt::AlignVCenter, QFontMetricsF(f).elidedText(r.signature, Qt::ElideRight, in.width()));
        p.setPen(Qt::black);
        p.setFont(formFont(8.5));
        p.drawText(box.adjusted(6, 0, -6, -3), Qt::AlignRight | Qt::AlignBottom, r.signedAt);
    }
    p.restore();
}

// ── Data helpers ─────────────────────────────────────────────────────────────

QString facilityOf(const QString &mba) {
    for (const SafeguardsRecord &rec : DatabaseManager::instance().getRecords("csa_mba"))
        if (rec.payload.value("code").toString().trimmed() == mba) {
            const QString f = rec.payload.value("facility").toString().trimmed();
            if (!f.isEmpty()) return f;
        }
    return QSettings().value("Org/facility").toString();
}

void fillHeader(Report &r, const QString &mba, const QString &reportNo) {
    QSettings s;
    r.country = s.value("Org/stateCode").toString();
    r.mba = mba.trimmed();
    r.facility = r.mba.isEmpty() ? s.value("Org/facility").toString() : facilityOf(r.mba);
    r.reportNo = reportNo.trimmed();
}

// The element letter of a stored value ("E", "E — Enriched uranium", ...).
QString elementCode(const QString &v) { return v.trimmed().left(1).toUpper(); }

bool isReceipt(const QString &code)  { return QStringList{"RD", "RF", "RN", "RS"}.contains(code); }
bool isShipment(const QString &code) { return QStringList{"SD", "SF", "SN"}.contains(code); }

QString itemsText(int n) { return n > 0 ? QString::number(n) : QString(); }

// Whether a record of the operator belongs to the MBA of the report. A record
// without an MBA belongs to the only MBA of the facility; a report without an
// MBA takes every record.
struct MbaFilter {
    QString mba;
    bool single = true;
    explicit MbaFilter(const QString &m) : mba(m.trimmed()) {
        single = DatabaseManager::instance().registeredMBAs().size() <= 1;
    }
    // A record with no MBA of the facility (empty, or the "EXT (External)"
    // placeholder of an ICD entered before any MBA was registered) belongs to
    // the facility's only MBA. Codes match whatever their case.
    bool operator()(const QString &recordMba) const {
        const QString r = recordMba.trimmed();
        if (mba.isEmpty() || r.compare(mba, Qt::CaseInsensitive) == 0) return true;
        return DatabaseManager::isExternalMba(r) && single;
    }
};

int elementOrder(const QString &e) {
    const int i = QString("ENDPT").indexOf(e);
    return i < 0 ? 99 : i;
}

// The accountancy columns of a line for an element and a weight in grams.
void accountancy(QStringList &cells, const QString &element, double grams, double fissileGrams,
                 bool allowZero = false) {
    const QString unit = unitFor(element);
    cells << element
          << ((grams != 0 || allowZero) ? formatWeight(grams, unit) : QString())
          << ((grams != 0 || allowZero) ? unit : QString());
    const bool uranium = (element == "E");
    cells << (uranium && fissileGrams != 0 ? formatWeight(fissileGrams, "g") : QString())
          << (uranium ? QStringLiteral("G") : QString());
}

int entryRank(const QString &name) {
    if (name == "PB") return 0;
    if (DatabaseManager::isIncreaseCode(name)) return 1;
    if (DatabaseManager::isDecreaseCode(name)) return 2;
    if (name == "BA") return 3;
    if (name == "PE") return 4;
    if (name == "MF") return 5;
    return 6;
}

// The reporting order of the lines of each form.
bool lineBefore(Form f, const QStringList &a, const QStringList &b) {
    auto at = [](const QStringList &l, int i) { return i < l.size() ? l[i] : QString(); };
    if (f == Form::ICR) return at(a, 2) < at(b, 2);                                    // date
    if (f == Form::PIR) return QStringList{at(a, 2), at(a, 3)} < QStringList{at(b, 2), at(b, 3)};  // KMP, batch
    const int ea = elementOrder(at(a, 4)), eb = elementOrder(at(b, 4));                // element, entry
    if (ea != eb) return ea < eb;
    return entryRank(at(a, 2)) < entryRank(at(b, 2));
}

// Adds a line from the operator's records.
void addOperatorLine(Report &r, const QStringList &cells, const QString &source, const QString &label) {
    LineInfo info;
    info.origin = LineInfo::Operator;
    info.source = source;
    info.sourceLabel = label;
    info.operatorCells = cells;
    r.lines << cells;
    r.info << info;
}

bool sameLine(const QStringList &a, const QStringList &b) {
    // The entry number is given by the position of the line: leave it out.
    return a.mid(1) == b.mid(1);
}

// Applies the inspector's corrections, puts the lines in reporting order,
// numbers them and checks the signature.
void finish(Report &r) {
    const int width = columnNames(r.form).size();
    QMap<QString, int> bySource;
    for (int i = 0; i < r.info.size(); ++i) bySource.insert(r.info[i].source, i);
    QSet<int> removed;
    for (const RegulatorEdit &e : DatabaseManager::instance().regulatorEdits(r.editKey)) {
        QStringList cells = e.cells;
        while (cells.size() < width) cells << QString();
        if (e.action == "ADD") {
            LineInfo info;
            info.origin = LineInfo::Added;
            info.sourceLabel = "Added by the State Safeguards Inspector";
            info.editId = e.id;
            info.editedBy = e.editedBy;
            info.intact = e.intact;
            r.lines << cells;
            r.info << info;
            continue;
        }
        const int i = bySource.value(e.sourceRef, -1);
        if (i < 0) {
            // The operator's line is gone: the correction no longer applies.
            LineInfo info;
            info.origin = LineInfo::Removed;
            info.source = e.sourceRef;
            info.sourceLabel = "The operator's line no longer exists";
            info.editId = e.id;
            info.editedBy = e.editedBy;
            info.sourceGone = true;
            info.intact = e.intact;
            r.removed << (e.action == "EDIT" ? cells : e.baseCells);
            r.removedInfo << info;
            continue;
        }
        LineInfo &info = r.info[i];
        info.editId = e.id;
        info.editedBy = e.editedBy;
        info.intact = e.intact;
        info.conflict = !e.baseCells.isEmpty() && !sameLine(e.baseCells, info.operatorCells);
        if (e.action == "DELETE") { removed.insert(i); continue; }
        info.origin = LineInfo::Edited;
        r.lines[i] = cells;
    }
    QList<QStringList> lines;
    QList<LineInfo> infos;
    for (int i = 0; i < r.lines.size(); ++i) {
        if (removed.contains(i)) {
            LineInfo info = r.info[i];
            info.origin = LineInfo::Removed;
            r.removed << info.operatorCells;
            r.removedInfo << info;
        } else {
            lines << r.lines[i];
            infos << r.info[i];
        }
    }
    QList<int> order;
    for (int i = 0; i < lines.size(); ++i) order << i;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return lineBefore(r.form, lines[a], lines[b]); });
    r.lines.clear();
    r.info.clear();
    for (int i : order) {
        QStringList cells = lines[i];
        while (cells.size() < width) cells << QString();
        cells[0] = QString::number(r.lines.size() + 1);
        r.lines << cells;
        r.info << infos[i];
    }

    QString d, name, at;
    if (!DatabaseManager::instance().regulatorSignature(signatureKey(r), &d, &name, &at)) return;
    if (d == digest(r)) { r.signature = name; r.signedAt = at; }
    else r.signatureStale = true;
}

// MBA of each PIL item: its batch, else its KMP in the register.
QMap<QString, QString> kmpMbas() {
    QMap<QString, QString> out;
    for (const SafeguardsRecord &rec : DatabaseManager::instance().getRecords("csa_kmp"))
        out.insert(rec.payload.value("code").toString().trimmed(), rec.payload.value("mba").toString().trimmed());
    return out;
}

struct PilItem { int id = 0; QString kmp, batch, desc, element; double grams = 0, fissile = 0; int items = 0; };

QList<PilItem> pilItems(const QString &mba) {
    QList<PilItem> out;
    const QMap<QString, QString> kmpMba = kmpMbas();
    const MbaFilter belongs(mba);
    QSqlQuery q(QSqlDatabase::database());
    q.exec("SELECT l.id, l.kmp, l.batch, l.desc, l.element, l.weight_elem, l.weight_fissile, l.weight_pu, "
           "COALESCE(NULLIF(l.mba, ''), b.mba) AS bmba, b.physical_form, "
           "(SELECT COALESCE(SUM(CASE WHEN h.increase_u > 0 THEN h.items_count ELSE -h.items_count END), 0) "
           "   FROM history h WHERE h.batch_id = b.id) AS items "
           "FROM lii_manual l LEFT JOIN batches b ON b.batch_number = l.batch "
           "ORDER BY l.kmp, l.batch, l.id");
    while (q.next()) {
        QString where = q.value("bmba").toString().trimmed();
        if (where.isEmpty()) where = kmpMba.value(q.value("kmp").toString().trimmed());
        if (!belongs(where)) continue;
        PilItem it;
        it.id = q.value("id").toInt();
        it.kmp = q.value("kmp").toString().trimmed();
        it.batch = q.value("batch").toString().trimmed();
        it.desc = q.value("desc").toString().trimmed();
        if (it.desc.isEmpty()) it.desc = q.value("physical_form").toString().trimmed();
        it.element = elementCode(q.value("element").toString());
        const double pu = q.value("weight_pu").toDouble();
        if (it.element.isEmpty() && pu > 0) it.element = "P";
        it.grams = (it.element == "P") ? pu : q.value("weight_elem").toDouble();
        it.fissile = q.value("weight_fissile").toDouble();
        it.items = q.value("items").toInt();
        out << it;
    }
    return out;
}

// An entry of the operator's MBR belongs to a report of the same balance
// period: the same start (the end of the operator's period may still be
// moving), or a period inside the report's. Entries without a period count.
bool mbrPeriodMatches(const QString &pf, const QString &pt, const QString &f, const QString &t) {
    if (pf.isEmpty()) return true;
    if (pf == f) return true;
    return pf >= f && !pt.isEmpty() && pt <= t;
}

} // namespace

Coverage coverage(const QString &mba) {
    Coverage c;
    const MbaFilter belongs(mba);
    QSqlQuery q(QSqlDatabase::database());
    q.exec("SELECT h.record_date, COALESCE(NULLIF(h.mba, ''), b.mba) AS mba FROM history h "
           "LEFT JOIN batches b ON b.id = h.batch_id");
    while (q.next()) {
        if (!belongs(q.value("mba").toString())) continue;
        const QDate d = QDate::fromString(q.value("record_date").toString().left(10), "yyyy-MM-dd");
        if (!d.isValid()) continue;
        ++c.icdLines;
        if (!c.first.isValid() || d < c.first) c.first = d;
        if (!c.last.isValid() || d > c.last) c.last = d;
    }
    QSqlQuery m(QSqlDatabase::database());
    m.exec("SELECT mba, period_from, period_to FROM mbr_entries WHERE COALESCE(source, '') NOT LIKE 'ICR:%' "
           "ORDER BY id DESC");
    while (m.next()) {
        if (!belongs(m.value("mba").toString())) continue;
        const QDate f = QDate::fromString(m.value("period_from").toString(), "yyyy-MM-dd");
        const QDate t = QDate::fromString(m.value("period_to").toString(), "yyyy-MM-dd");
        if (!f.isValid() || !t.isValid()) continue;
        ++c.mbrEntries;
        if (!c.mbrFrom.isValid()) { c.mbrFrom = f; c.mbrTo = t; }   // the latest entry
    }
    return c;
}

QString latestMba() {
    QSqlQuery q(QSqlDatabase::database());
    q.exec("SELECT COALESCE(NULLIF(h.mba, ''), b.mba) FROM history h LEFT JOIN batches b ON b.id = h.batch_id "
           "ORDER BY h.record_date DESC, h.id DESC");
    while (q.next()) {
        const QString m = q.value(0).toString().trimmed();
        if (!DatabaseManager::isExternalMba(m)) return m;
        const QStringList reg = DatabaseManager::instance().registeredMBAs();
        if (reg.size() == 1) return reg.first();
    }
    return QString();
}

QStringList reportMbas() {
    QStringList out = DatabaseManager::instance().registeredMBAs();
    QSqlQuery q(QSqlDatabase::database());
    q.exec("SELECT mba FROM batches UNION SELECT mba FROM history UNION SELECT mba FROM lii_manual "
           "UNION SELECT mba FROM mbr_entries");
    while (q.next()) {
        const QString m = q.value(0).toString().trimmed();
        if (DatabaseManager::isExternalMba(m)) continue;
        bool known = false;
        for (const QString &o : out) known = known || o.compare(m, Qt::CaseInsensitive) == 0;
        if (!known) out << m;
    }
    return out;
}

// ── Public helpers ───────────────────────────────────────────────────────────

QString shortName(Form f) { return f == Form::ICR ? "ICR" : f == Form::PIR ? "PIR" : "MBR"; }

QString longName(Form f) {
    return f == Form::ICR ? "Inventory Change Report" : f == Form::PIR ? "Physical Inventory Report"
                                                                       : "Material Balance Report";
}

QString formTitle(Form f) {
    if (f == Form::ICR) return "INVENTORY CHANGE REPORT (ICR) FORM R.01.1/c  (QCVS)";
    if (f == Form::PIR) return "PHYSICAL INVENTORY LISTING (PIL) FORM R.02/c  (QCVS)";
    return "MATERIAL BALANCE REPORT (MBR) FORM R.03  (QCVS)";
}

QStringList columnNames(Form f) {
    QStringList out;
    for (const Col &c : layoutFor(f).cols) {
        if (c.head.isEmpty() && !c.shaded) continue;   // line-type column
        out << c.head;
    }
    return out;
}

QString yymmdd(const QDate &d) { return d.isValid() ? d.toString("yyMMdd") : QString(); }

QString unitFor(const QString &element) {
    // Code 10: enriched uranium and plutonium in grams; natural and depleted
    // uranium and thorium in kilograms.
    const QString e = elementCode(element);
    return (e == "N" || e == "D" || e == "T") ? QStringLiteral("kg") : QStringLiteral("g");
}

QString formatWeight(double grams, const QString &unit) {
    if (unit == "kg") {
        QString s = QString::number(grams / 1000.0, 'f', 3);
        while (s.contains('.') && (s.endsWith('0') || s.endsWith('.'))) s.chop(1);
        return s == "-0" ? QStringLiteral("0") : s;
    }
    return QString::number(qRound64(grams));
}

QSizeF pageSize(Form f) { return layoutFor(f).size; }
int linesPerPage(Form f) { return layoutFor(f).lines; }

int pageCount(const Report &r) {
    const int n = linesPerPage(r.form);
    return qMax(1, (int(r.lines.size()) + n - 1) / n);
}

QString digest(const Report &r) {
    QStringList parts = {shortName(r.form), r.country, r.facility, r.mba, yymmdd(r.from), yymmdd(r.to),
                         yymmdd(r.date), r.reportNo};
    for (const QStringList &line : r.lines) parts << line.join('\x1f');
    return QString::fromLatin1(QCryptographicHash::hash(parts.join('\x1e').toUtf8(),
                                                        QCryptographicHash::Sha256).toHex());
}

QString editKey(Form f, const QString &mba, const QDate &from, const QDate &to) {
    const QString period = f == Form::PIR ? yymmdd(from) : yymmdd(from) + "-" + yymmdd(to);
    return QStringList{shortName(f), mba.trimmed(), period}.join('|');
}

QString signatureKey(const Report &r) {
    const QString period = r.form == Form::PIR ? yymmdd(r.date) : yymmdd(r.from) + "-" + yymmdd(r.to);
    return QStringList{shortName(r.form), r.mba, period, r.reportNo}.join('|');
}

// ── Builders ─────────────────────────────────────────────────────────────────

Report buildIcr(const QString &mba, const QDate &from, const QDate &to, const QString &reportNo) {
    Report r;
    r.form = Form::ICR;
    r.from = from; r.to = to;
    fillHeader(r, mba, reportNo);
    r.editKey = editKey(Form::ICR, r.mba, from, to);

    QSqlQuery q(QSqlDatabase::database());
    q.prepare("SELECT h.id, h.record_date, h.change_type, h.items_count, h.increase_u, h.decrease_u, h.weight_iso, "
              "h.element_code, COALESCE(NULLIF(h.mba, ''), b.mba) AS mba, COALESCE(NULLIF(h.kmp, ''), b.kmp) AS kmp, "
              "h.to_mba, h.from_mba, b.batch_number, b.physical_form, b.element "
              "FROM history h LEFT JOIN batches b ON b.id = h.batch_id "
              "WHERE h.record_date >= ? AND h.record_date <= ? "
              "ORDER BY h.record_date, h.id");
    q.addBindValue(from.toString("yyyy-MM-dd"));
    q.addBindValue(to.toString("yyyy-MM-dd"));
    q.exec();
    int n = 0;
    const MbaFilter belongs(r.mba);
    while (q.next()) {
        QString lineMba = q.value("mba").toString().trimmed();
        if (!belongs(lineMba)) continue;
        if (lineMba.isEmpty()) lineMba = r.mba;
        const QString code = q.value("change_type").toString().left(2).toUpper();
        QString element = elementCode(q.value("element_code").toString());
        if (element.isEmpty()) element = elementCode(q.value("element").toString());
        const double inc = q.value("increase_u").toDouble(), dec = q.value("decrease_u").toDouble();
        const double grams = inc > 0 ? inc : dec;

        QString fromMba = lineMba, toMba = lineMba;      // other changes: this MBA
        // Code of the other MBA or State ("EXT (External)" -> "EXT").
        auto codeOf = [](const QString &v) { return v.trimmed().section(' ', 0, 0); };
        if (isReceipt(code)) fromMba = codeOf(q.value("from_mba").toString());
        if (isShipment(code)) toMba = codeOf(q.value("to_mba").toString());

        QStringList cells;
        cells << QString() << QString()
              << yymmdd(QDate::fromString(q.value("record_date").toString().left(10), "yyyy-MM-dd"))
              << fromMba << toMba << code << q.value("kmp").toString().trimmed()
              << q.value("batch_number").toString().trimmed() << itemsText(q.value("items_count").toInt())
              << q.value("physical_form").toString().trimmed();
        accountancy(cells, element, grams, q.value("weight_iso").toDouble());
        // Measurement basis: receipts are booked on the shipper's data (N) until
        // measured; every other change is measured at the MBA (M).
        cells << (isReceipt(code) ? QStringLiteral("N") : QStringLiteral("M"))
              << QString() << QString() << QString();
        const int id = q.value("id").toInt();
        addOperatorLine(r, cells, QString("ICD:%1").arg(id), QString("ICD line #%1 (CSA 2.3)").arg(id));
        ++n;
    }
    r.note = QString("%1 line(s) from the Inventory Change Document (CSA 2.3) dated %2 to %3%4.")
             .arg(n).arg(from.toString("yyyy-MM-dd"), to.toString("yyyy-MM-dd"),
                  r.mba.isEmpty() ? QString(" (all MBAs)") : QString(" in MBA %1").arg(r.mba));
    const Coverage c = coverage(r.mba);
    if (c.icdLines > n)
        r.note += QString(" The ICD has %1 line(s) of this MBA in all, dated %2 to %3.")
                  .arg(c.icdLines).arg(c.first.toString("yyyy-MM-dd"), c.last.toString("yyyy-MM-dd"));
    finish(r);
    return r;
}

Report buildPir(const QString &mba, const QDate &date, const QString &reportNo) {
    Report r;
    r.form = Form::PIR;
    r.date = date;
    fillHeader(r, mba, reportNo);
    r.editKey = editKey(Form::PIR, r.mba, date, date);
    int n = 0;
    for (const PilItem &it : pilItems(r.mba)) {
        QStringList cells;
        cells << QString() << QString() << it.kmp << it.batch << itemsText(it.items) << it.desc;
        accountancy(cells, it.element, it.grams, it.fissile);
        cells << QStringLiteral("M") << QString() << QString() << QString();
        addOperatorLine(r, cells, QString("PIL:%1").arg(it.id), QString("PIL item #%1 (CSA 2.4)").arg(it.id));
        ++n;
    }
    r.note = QString("%1 item(s) from the operator's Physical Inventory Listing (CSA 2.4)%2.")
             .arg(n).arg(r.mba.isEmpty() ? QString() : QString(" for MBA %1").arg(r.mba));
    finish(r);
    return r;
}

Report buildMbr(const QString &mba, const QDate &from, const QDate &to, const QString &reportNo) {
    Report r;
    r.form = Form::MBR;
    r.from = from; r.to = to;
    fillHeader(r, mba, reportNo);
    r.editKey = editKey(Form::MBR, r.mba, from, to);
    const QString f = from.toString("yyyy-MM-dd"), t = to.toString("yyyy-MM-dd");

    // 1. The changes booked in the ICD: the balance before the period (PB) and
    //    the totals per change code in the period, for each element.
    struct Amount { double grams = 0, fissile = 0; };
    struct Element {
        Amount pb;
        QMap<QString, Amount> changes;       // ICD totals per code
        QMap<QString, QList<QPair<int, Amount>>> entered;   // operator's MBR lines per entry name
    };
    QMap<QString, Element> el;
    QString lastDate;
    const MbaFilter belongs(r.mba);
    QSqlQuery q(QSqlDatabase::database());
    q.exec("SELECT h.record_date, h.change_type, h.increase_u, h.decrease_u, h.weight_iso, h.element_code, "
           "COALESCE(NULLIF(h.mba, ''), b.mba) AS mba, b.element "
           "FROM history h LEFT JOIN batches b ON b.id = h.batch_id ORDER BY h.record_date, h.id");
    while (q.next()) {
        if (!belongs(q.value("mba").toString())) continue;
        const QString d = q.value("record_date").toString().left(10);
        if (d > lastDate) lastDate = d;
        if (d > t) continue;
        QString e = elementCode(q.value("element_code").toString());
        if (e.isEmpty()) e = elementCode(q.value("element").toString());
        const double inc = q.value("increase_u").toDouble(), dec = q.value("decrease_u").toDouble();
        const double iso = q.value("weight_iso").toDouble();
        if (d < f) {
            el[e].pb.grams += inc - dec;
            el[e].pb.fissile += (inc > 0 ? 1.0 : -1.0) * iso;
            continue;
        }
        Amount &c = el[e].changes[q.value("change_type").toString().left(2).toUpper()];
        c.grams += inc > 0 ? inc : dec;
        c.fissile += iso;
    }

    // 2. What the operator entered in the MBR (CSA 2.5) for this MBA and
    //    period: PB, PE, BA, MF and changes not in the ICD. Lines the MBR
    //    screen totals from the ICD are counted in step 1.
    int entered = 0;
    QSqlQuery m(QSqlDatabase::database());
    m.exec("SELECT id, entry_name, element, weight, unit, fissile, mba, period_from, period_to FROM mbr_entries "
           "WHERE COALESCE(source, '') NOT LIKE 'ICR:%' ORDER BY id");
    while (m.next()) {
        if (!belongs(m.value("mba").toString())) continue;
        if (!mbrPeriodMatches(m.value("period_from").toString(), m.value("period_to").toString(), f, t)) continue;
        const double factor = m.value("unit").toString().trimmed().toUpper() == "KG" ? 1000.0 : 1.0;
        Amount a{m.value("weight").toDouble() * factor, m.value("fissile").toDouble() * factor};
        el[elementCode(m.value("element").toString())].entered[m.value("entry_name").toString().trimmed().toUpper()]
            << qMakePair(m.value("id").toInt(), a);
        ++entered;
    }

    // 3. The ending physical inventory from the PIL, when nothing was booked
    //    after the end of the period.
    const bool listingIsEnding = lastDate.isEmpty() || lastDate <= t;
    QMap<QString, Amount> listing;
    if (listingIsEnding)
        for (const PilItem &it : pilItems(r.mba)) {
            listing[it.element].grams += it.grams;
            listing[it.element].fissile += it.fissile;
            el[it.element];
        }

    auto line = [&](const QString &name, const QString &e, const Amount &a, const QString &source, const QString &label) {
        QStringList cells;
        cells << QString() << QString() << name << QString();
        accountancy(cells, e, a.grams, a.fissile, true);
        cells << QString() << QString() << QString();
        addOperatorLine(r, cells, source, label);
    };
    auto enteredLine = [&](const QString &name, const QString &e, const QPair<int, Amount> &p) {
        line(name, e, p.second, QString("MBR:%1").arg(p.first), QString("MBR entry #%1 (CSA 2.5)").arg(p.first));
    };
    const QString calc = "Worked out from the ICD (CSA 2.3) and PIL (CSA 2.4)";
    for (auto it = el.begin(); it != el.end(); ++it) {
        const QString e = it.key();
        if (e.isEmpty()) continue;
        Element &x = it.value();
        // PB: entered, else the ICD balance before the period.
        Amount pb = x.pb;
        if (x.entered.contains("PB")) {
            pb = Amount();
            for (const auto &p : x.entered.value("PB")) { enteredLine("PB", e, p); pb.grams += p.second.grams; pb.fissile += p.second.fissile; }
        } else line("PB", e, pb, QString("CALC:PB:%1").arg(e), calc);
        // Changes: ICD totals, and changes entered in the MBR only.
        Amount book = pb;
        auto book_add = [&](const QString &code, const Amount &a) {
            const double sign = DatabaseManager::isDecreaseCode(code) ? -1.0 : 1.0;
            book.grams += sign * a.grams;
            book.fissile += sign * a.fissile;
        };
        for (auto c = x.changes.cbegin(); c != x.changes.cend(); ++c) {
            line(c.key(), e, c.value(), QString("CALC:%1:%2").arg(c.key(), e), calc);
            book_add(c.key(), c.value());
        }
        for (auto en = x.entered.cbegin(); en != x.entered.cend(); ++en) {
            if (QStringList{"PB", "BA", "PE", "MF"}.contains(en.key())) continue;
            for (const auto &p : en.value()) { enteredLine(en.key(), e, p); book_add(en.key(), p.second); }
        }
        // BA: entered, else the book balance.
        if (x.entered.contains("BA")) for (const auto &p : x.entered.value("BA")) enteredLine("BA", e, p);
        else line("BA", e, book, QString("CALC:BA:%1").arg(e), calc);
        // PE: entered, else the PIL total; MF = PE - BA.
        bool havePe = false;
        Amount pe;
        if (x.entered.contains("PE")) {
            havePe = true;
            for (const auto &p : x.entered.value("PE")) { enteredLine("PE", e, p); pe.grams += p.second.grams; pe.fissile += p.second.fissile; }
        } else if (listingIsEnding) {
            havePe = true;
            pe = listing.value(e);
            line("PE", e, pe, QString("CALC:PE:%1").arg(e), calc);
        }
        if (x.entered.contains("MF")) for (const auto &p : x.entered.value("MF")) enteredLine("MF", e, p);
        else if (havePe)
            line("MF", e, Amount{pe.grams - book.grams, pe.fissile - book.fissile}, QString("CALC:MF:%1").arg(e), calc);
    }
    r.note = QString("PB, changes, BA, PE and MF%1 from the ICD (CSA 2.3) and PIL (CSA 2.4), with %2 line(s) "
                     "entered in the operator's MBR (CSA 2.5) for this MBA and period.%3")
             .arg(r.mba.isEmpty() ? QString() : QString(" of MBA %1").arg(r.mba)).arg(entered)
             .arg(listingIsEnding ? QString() : QString(" PE and MF are left out: changes were booked after the period."));
    const Coverage c = coverage(r.mba);
    if (c.mbrEntries > 0 && (c.mbrFrom != from || c.mbrTo != to))
        r.note += QString(" The operator's latest MBR (CSA 2.5) for this MBA covers %1 to %2.")
                  .arg(c.mbrFrom.toString("yyyy-MM-dd"), c.mbrTo.toString("yyyy-MM-dd"));
    finish(r);
    return r;
}

// ── Painting ─────────────────────────────────────────────────────────────────

void paintPage(QPainter &p, const QRectF &target, const Report &r, int page) {
    const Layout &l = layoutFor(r.form);
    const double scale = qMin(target.width() / l.size.width(), target.height() / l.size.height());
    const QSizeF drawn = l.size * scale;
    const int pages = pageCount(r);
    static QMap<int, double> headPx;         // one heading size per form
    if (!headPx.contains(int(r.form))) headPx.insert(int(r.form), headingSize(l));
    const double hpx = headPx.value(int(r.form));

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.translate(target.left() + (target.width() - drawn.width()) / 2,
                target.top() + (target.height() - drawn.height()) / 2);
    p.scale(scale, scale);

    const double W = l.size.width();
    const QPen frame(Qt::black, 1.4), grid(Qt::black, 0.7), rowRule(kRowRule, 0.5);
    const double yStrip = l.headY1, yLines = l.headY1 + l.stripH, yEnd = yLines + l.rowH * l.lines;
    const QRectF form(0, 0, W, yEnd);

    p.fillRect(QRectF(QPointF(0, 0), l.size), Qt::white);

    // Title
    p.setPen(Qt::black);
    p.setFont(formFont(kTitlePx, true));
    p.drawText(QRectF(0, 0, W, l.titleH), Qt::AlignCenter, formTitle(r.form));

    // Header block
    for (const Box &b : l.boxes) {
        p.fillRect(b.r, b.white ? QColor(Qt::white) : kLabelFill);
        p.setPen(grid);
        p.drawRect(b.r);
        p.setPen(Qt::black);
        if (b.field == Signature) { paintSignature(p, b.r, r); continue; }
        const QRectF in = b.r.adjusted(7, 0, -7, 0);
        if (b.field == Static || b.field == PageText) {
            p.setFont(formFont(kLabelPx, true));
            p.drawText(in, int(b.align), b.field == Static ? b.text : fieldText(r, b.field, page, pages));
        } else {
            drawCell(p, b.r.adjusted(2, 0, -2, 0), fieldText(r, b.field, page, pages), b.align, kValuePx);
        }
    }

    // Report-type row: the code of the report and the line type of the header record.
    for (int i = 0; i < l.cols.size(); ++i) {
        const Col &c = l.cols[i];
        const QRectF cell(c.x0, l.codeY0, c.x1 - c.x0, l.codeY1 - l.codeY0);
        p.fillRect(cell, Qt::white);
        p.setPen(grid);
        p.drawLine(cell.topLeft(), cell.topRight());
        p.setPen(Qt::black);
        if (i == l.codeCol) drawCell(p, cell, l.codeLeft, Qt::AlignLeft, kDataPx);
        if (i == l.cols.size() - 1) {
            p.setFont(formFont(kDataPx, true));
            p.drawText(cell, Qt::AlignCenter, l.codeRight);
        }
    }

    // Column headings
    for (const Group &g : l.groups) {
        const QRectF gr(g.x0, l.groupY0, g.x1 - g.x0, l.groupY1 - l.groupY0);
        p.fillRect(gr, kLabelFill);
        p.setPen(grid);
        p.drawRect(gr);
        p.setPen(Qt::black);
        p.setFont(formFont(kGroupPx, true));
        p.drawText(gr, Qt::AlignCenter, g.text);
    }
    for (int i = 0; i < l.cols.size(); ++i) {
        const QRectF hr = headingRect(l, i);
        p.fillRect(hr, l.cols[i].shaded ? kShade : kLabelFill);
        p.setPen(grid);
        p.drawRect(hr);
        p.setPen(Qt::black);
        drawHeading(p, hr, l.cols[i].head, l.cols[i].vertical, hpx);
    }

    // Card columns of the lines
    p.setPen(kCardInk);
    p.setFont(formFont(kCardPx));
    for (const Col &c : l.cols) {
        p.fillRect(QRectF(c.x0, yStrip, c.x1 - c.x0, l.stripH), Qt::white);
        p.drawText(QRectF(c.x0 + 3, yStrip, c.x1 - c.x0 - 3, l.stripH), Qt::AlignLeft | Qt::AlignVCenter, c.pos);
    }

    // Lines
    const int first = page * l.lines;
    for (int i = 0; i < l.lines; ++i) {
        const double y = yLines + i * l.rowH;
        for (const Col &c : l.cols)
            p.fillRect(QRectF(c.x0, y, c.x1 - c.x0, l.rowH), c.shaded ? kShade : QColor(Qt::white));
        p.setPen(i == 0 ? grid : rowRule);
        for (const Col &c : l.cols)
            if (!c.shaded) p.drawLine(QPointF(c.x0, y), QPointF(c.x1, y));
        p.setPen(Qt::black);
        const int idx = first + i;
        if (idx < r.lines.size()) {
            const QStringList &cells = r.lines[idx];
            for (int k = 0; k < l.cols.size() - 1 && k < cells.size(); ++k) {
                const Col &c = l.cols[k];
                if (!c.shaded) drawCell(p, QRectF(c.x0, y, c.x1 - c.x0, l.rowH), cells[k], c.align, kDataPx);
            }
        }
        const Col &last = l.cols.last();
        p.setPen(kCardInk);
        drawCell(p, QRectF(last.x0, y, last.x1 - last.x0, l.rowH), l.lineDigit, Qt::AlignHCenter, kDataPx);
        p.setPen(Qt::black);
    }

    // Column rules in the report-type row and through the lines (the headings
    // have their own boxes, so group headings are not crossed).
    p.setPen(grid);
    for (int i = 1; i < l.cols.size(); ++i) {
        p.drawLine(QPointF(l.cols[i].x0, l.codeY0), QPointF(l.cols[i].x0, l.codeY1));
        p.drawLine(QPointF(l.cols[i].x0, l.headY1), QPointF(l.cols[i].x0, yEnd));
    }
    p.drawLine(QPointF(0, yLines), QPointF(W, yLines));

    // Frame, and the rules that close the header, the headings and the title.
    p.setPen(frame);
    p.drawLine(QPointF(0, l.titleH), QPointF(W, l.titleH));
    p.drawLine(QPointF(0, l.codeY0), QPointF(W, l.codeY0));
    p.drawLine(QPointF(0, l.headY1), QPointF(W, l.headY1));
    p.drawRect(form.adjusted(0.7, 0.7, -0.7, -0.7));

    // Footer: what the page is, below the form.
    p.setPen(kCardInk);
    p.setFont(formFont(8.5));
    p.drawText(QRectF(2, yEnd + 2, W - 4, l.size.height() - yEnd - 2), Qt::AlignLeft | Qt::AlignTop,
               QString("%1 — %2").arg(shortName(r.form), longName(r.form)));
    p.drawText(QRectF(2, yEnd + 2, W - 4, l.size.height() - yEnd - 2), Qt::AlignRight | Qt::AlignTop,
               QString("Page %1 of %2").arg(page + 1).arg(pages));
    p.restore();
}

bool exportPdf(const Report &r, const QString &fileName) {
    QPdfWriter pdf(fileName);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setPageOrientation(QPageLayout::Landscape);
    pdf.setPageMargins(QMarginsF(8, 8, 8, 8), QPageLayout::Millimeter);
    pdf.setResolution(300);
    pdf.setTitle(QString("%1 — %2").arg(shortName(r.form), r.mba));
    pdf.setCreator("AIR - Atom Inventory Record");
    QPainter p;
    if (!p.begin(&pdf)) return false;
    const int pages = pageCount(r);
    for (int i = 0; i < pages; ++i) {
        if (i > 0) pdf.newPage();
        const QRectF area(QPointF(0, 0), QSizeF(pdf.width(), pdf.height()));
        paintPage(p, area, r, i);
    }
    p.end();
    return true;
}

} // namespace Code10
