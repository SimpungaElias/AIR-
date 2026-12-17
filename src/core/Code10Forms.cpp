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

namespace Code10 {
namespace {

// ── Layout of the three forms ────────────────────────────────────────────────
// Coordinates are in form units, measured on the printed forms; a page is
// scaled as a whole to the paper or the screen.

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
    double x0, x1;
    QString head;
    bool vertical = false;
    QString pos;                       // card column printed under the heading
    Qt::Alignment align = Qt::AlignLeft;
    bool shaded = false;               // no entries (MBR: rest of the entry-name field)
    bool joinNext = false;             // heading spans this and the next column
};

struct Group { double x0, x1; QString text; double px; };

struct Layout {
    QSizeF size;
    double titleH = 28, titlePx = 20;
    double labelPx = 13, headPx = 13, dataPx = 13;
    QList<Box> boxes;
    double posY = 0;                   // header row of card columns
    QList<QPair<double, QString>> marks;
    double codeY0 = 0, codeY1 = 0;     // report-type row ("3" ... "1")
    QList<double> codeEdges;
    int codeCell = 0;
    QString codeLeft, codeRight;
    double groupY0 = 0, groupY1 = 0, headY1 = 0;
    QList<Group> groups;
    QList<Col> cols;                   // data columns; the line-type column is last
    double stripH = 14, rowH = 21;
    int lines = 20;
    QString lineDigit;
};

const Qt::Alignment kLeft = Qt::AlignLeft, kRight = Qt::AlignRight, kCenter = Qt::AlignHCenter;

Col col(double x0, double x1, const QString &head, const QString &pos, Qt::Alignment a = kLeft, bool vertical = false) {
    Col c; c.x0 = x0; c.x1 = x1; c.head = head; c.pos = pos; c.align = a; c.vertical = vertical;
    return c;
}

Box label(double x, double y, double w, double h, const QString &t, Qt::Alignment a = Qt::AlignLeft | Qt::AlignVCenter) {
    Box b; b.r = QRectF(x, y, w, h); b.text = t; b.align = a; return b;
}
Box entry(double x, double y, double w, double h, Field f, Qt::Alignment a = Qt::AlignLeft | Qt::AlignVCenter) {
    Box b; b.r = QRectF(x, y, w, h); b.field = f; b.white = true; b.align = a; return b;
}

Layout icrLayout() {
    Layout l;
    l.size = QSizeF(1520, 756);
    l.titleH = 28; l.titlePx = 20; l.labelPx = 13; l.headPx = 13; l.dataPx = 13;
    const char *left[] = {"COUNTRY", "FACILITY", "MATERIAL BALANCE AREA"};
    const Field lf[] = {Country, Facility, Mba};
    for (int i = 0; i < 3; ++i) {
        l.boxes << label(0, 28 + 28 * i, 226, 28, left[i]) << entry(226, 28 + 28 * i, 79, 28, lf[i]);
    }
    const Qt::Alignment rv = Qt::AlignRight | Qt::AlignVCenter;
    l.boxes << label(746, 28, 289, 28, "PERIOD COVERED BY REPORT FROM") << entry(1035, 28, 221, 28, From, rv)
            << label(1256, 28, 35, 28, "TO") << entry(1291, 28, 71, 28, To, rv)
            << label(746, 56, 115, 28, "REPORT NO") << entry(861, 56, 174, 28, ReportNo, rv);
    Box page = label(746, 84, 289, 46, QString(), Qt::AlignLeft | Qt::AlignTop); page.field = PageText;
    l.boxes << page << label(1035, 84, 135, 46, "SIGNATURE", Qt::AlignLeft | Qt::AlignTop)
            << entry(1170, 84, 350, 46, Signature);
    l.posY = 112;
    l.marks = {{0, "1"}, {84, "5"}, {226, "9"}, {305, "13"}, {385, "19"}, {493, "25"}, {667, "28"}, {703, "31"}};
    l.codeY0 = 130; l.codeY1 = 151;
    l.codeEdges = {0, 48, 84, 226, 306, 385, 492, 666, 746, 1034, 1256, 1362, 1488, 1520};
    l.codeCell = 6; l.codeLeft = "3"; l.codeRight = "1";
    l.groupY0 = 151; l.groupY1 = 170; l.headY1 = 298;
    l.groups = {{226, 385, "MBA/COUNTRY", 13}, {826, 1291, "ACCOUNTANCY DATA", 13}, {1362, 1488, "CORRECTION TO", 13}};
    l.cols = {
        col(0, 49, "ENTRY NO.", "1", kRight), col(49, 84, "CONTINUATION", "3", kLeft, true),
        col(84, 226, "DATE OF INVENTORY CHANGE", "4", kRight),
        col(226, 305, "FROM", "10"), col(305, 385, "TO", "14"),
        col(385, 458, "TYPE OF INVENTORY CHANGE", "18", kLeft, true), col(458, 493, "KMP CODE", "20", kRight, true),
        col(493, 667, "NAME OR NUMBER OF BATCH", "21"), col(667, 747, "NUMBER OF ITEMS IN BATCH", "29", kRight),
        col(747, 826, "MATERIAL DESCRIPTION", "33", kLeft, true), col(826, 861, "ELEMENT", "37", kLeft, true),
        col(861, 1035, "WEIGHT OF ELEMENT", "38", kRight), col(1035, 1083, "UNIT kg/g", "46", kLeft, true),
        col(1083, 1256, "WEIGHT OF FISSILE ISOTOPES (URANIUM ONLY) (g)", "48", kRight),
        col(1256, 1291, "ISOTOPE CODE", "56", kLeft, true), col(1291, 1326, "MEASUR. BASIS", "72", kLeft, true),
        col(1326, 1362, "CONCISE NOTE", "73", kLeft, true),
        col(1362, 1441, "REPORT NO.", "74", kRight), col(1441, 1488, "ENTRY NO.", "78", kRight),
        col(1488, 1520, QString(), "80", kRight)};
    l.stripH = 15; l.rowH = 21; l.lines = 21; l.lineDigit = "2";
    return l;
}

Layout pirLayout() {
    Layout l;
    l.size = QSizeF(1110, 786);
    l.titleH = 28; l.titlePx = 20; l.labelPx = 13.5; l.headPx = 13.5; l.dataPx = 13.5;
    const char *left[] = {"COUNTRY", "FACILITY", "MATERIAL BALANCE AREA"};
    const Field lf[] = {Country, Facility, Mba};
    const double ys[] = {28, 52, 76}, hs[] = {24, 24, 22};
    for (int i = 0; i < 3; ++i)
        l.boxes << label(0, ys[i], 276, hs[i], left[i]) << entry(276, ys[i], 78, hs[i], lf[i]);
    const Qt::Alignment rv = Qt::AlignRight | Qt::AlignVCenter;
    Box page = label(468, 76, 378, 22, QString()); page.field = PageText;
    l.boxes << label(468, 28, 220, 24, "DATE") << entry(688, 28, 158, 24, Date, rv)
            << label(468, 52, 220, 24, "REPORT NO.") << entry(688, 52, 158, 24, ReportNo, rv)
            << page << label(846, 76, 96, 22, "SIGNATURE:") << entry(942, 76, 168, 46, Signature);
    l.posY = 98;
    l.marks = {{0, "1"}, {120, "5"}, {150, "9"}, {355, "19"}, {468, "25"}, {505, "28"},
               {640, "31"}, {688, "45"}, {715, "52"}, {846, "70"}};
    l.codeY0 = 122; l.codeY1 = 145;
    l.codeEdges = {0, 48, 118, 276, 355, 468, 640, 688, 846, 881, 950, 1076, 1110};
    l.codeCell = 5; l.codeLeft = "5"; l.codeRight = "4";
    l.groupY0 = 145; l.groupY1 = 168; l.headY1 = 280;
    l.groups = {{434, 881, "ACCOUNTANCY DATA", 13.5}, {950, 1076, "CORRECTION TO", 10}};
    l.cols = {
        col(0, 49, "ENTRY NO.", "1", kRight, true), col(49, 83, "CONTINUATION", "3", kLeft, true),
        col(83, 118, "KMP CODE", "20", kLeft, true), col(118, 276, "NAME OR NUMBER OF BATCH", "21", kCenter),
        col(276, 355, "NUMBER OF ITEMS IN BATCH", "29", kCenter), col(355, 434, "MATERIAL DESCRIPTION", "33", kCenter, true),
        col(434, 468, "ELEMENT", "37", kCenter, true), col(468, 640, "WEIGHT OF ELEMENT", "38", kRight),
        col(640, 688, "UNIT kg/g", "46", kLeft, true),
        col(688, 846, "WEIGHT OF FISSILE ISOTOPES (URANIUM ONLY) (G)", "48", kRight),
        col(846, 881, "ISOTOPE CODE", "56", kLeft, true), col(881, 916, "MEASUR. BASIS", "72", kLeft, true),
        col(916, 950, "CONCISE NOTE", "73", kLeft, true),
        col(950, 1029, "REPORT NO.", "74", kRight), col(1029, 1076, "ENTRY NO.", "78", kRight, true),
        col(1076, 1110, QString(), "80", kRight)};
    l.stripH = 12; l.rowH = 29; l.lines = 17; l.lineDigit = "5";
    return l;
}

Layout mbrLayout() {
    Layout l;
    l.size = QSizeF(1077, 649);
    l.titleH = 31; l.titlePx = 22; l.labelPx = 15; l.headPx = 15; l.dataPx = 15;
    const char *left[] = {"COUNTRY", "FACILITY", "MATERIAL BALANCE AREA"};
    const Field lf[] = {Country, Facility, Mba};
    const double ys[] = {31, 60, 89}, hs[] = {29, 29, 30};
    for (int i = 0; i < 3; ++i)
        l.boxes << label(0, ys[i], 234, hs[i], left[i]) << entry(234, ys[i], 145, hs[i], lf[i]);
    const Qt::Alignment rv = Qt::AlignRight | Qt::AlignVCenter;
    Box page = label(423, 89, 403, 30, QString()); page.field = PageText;
    l.boxes << label(423, 31, 233, 29, "REPORTING PERIOD: FROM") << entry(656, 31, 170, 29, From, rv)
            << label(826, 31, 36, 29, "TO", Qt::AlignCenter) << entry(862, 31, 121, 29, To, rv)
            << label(423, 60, 183, 29, "REPORT NO.") << entry(606, 60, 50, 29, ReportNo, rv)
            << page << label(826, 89, 94, 30, "SIGNATURE:") << entry(920, 89, 157, 49, Signature);
    l.posY = 119;
    l.marks = {{0, "1"}, {100, "5"}, {234, "9"}, {423, "25"}, {465, "28"}, {606, "31"},
               {656, "45"}, {690, "52"}, {826, "70"}, {862, "74"}};
    l.codeY0 = 138; l.codeY1 = 160;
    l.codeEdges = {0, 56, 100, 234, 423, 606, 656, 826, 862, 899, 1033, 1077};
    l.codeCell = 4; l.codeLeft = "8"; l.codeRight = "6";
    l.groupY0 = 160; l.groupY1 = 184; l.headY1 = 302;
    l.groups = {{379, 862, "ACCOUNTANCY DATA", 15}, {899, 1033, "CORRECTION TO", 11}};
    Col name = col(100, 168, "ENTRY NAME", "18");
    name.joinNext = true;
    Col rest = col(168, 379, QString(), "22");
    rest.shaded = true;
    l.cols = {
        col(0, 56, "ENTRY NO.", "1", kRight, true), col(56, 100, "CONTINUATION", "3", kLeft, true), name, rest,
        col(379, 423, "ELEMENT", "37", kLeft, true), col(423, 606, "WEIGHT OF ELEMENT", "38", kRight),
        col(606, 656, "UNIT kg/g", "46", kLeft, true),
        col(656, 826, "WEIGHT OF FISSILE ISOTOPES (URANIUM ONLY) (G)", "48", kRight),
        col(826, 862, "ISOTOPE CODE", "56", kLeft, true), col(862, 899, "CONCISE NOTE", "73", kLeft, true),
        col(899, 983, "REPORT NO.", "74", kRight), col(983, 1033, "ENTRY NO.", "78", kRight, true),
        col(1033, 1077, QString(), "80", kRight)};
    l.stripH = 16; l.rowH = 22; l.lines = 15; l.lineDigit = "7";
    return l;
}

const Layout &layoutFor(Form f) {
    static const Layout icr = icrLayout(), pir = pirLayout(), mbr = mbrLayout();
    return f == Form::ICR ? icr : f == Form::PIR ? pir : mbr;
}

// ── Painting helpers ─────────────────────────────────────────────────────────

const QColor kPaper("#f7f5f5");
const QColor kRule("#9a9a9a");

QFont formFont(double px, bool bold = false) {
    QFont f("Arial");
    f.setStyleHint(QFont::SansSerif);
    f.setPixelSize(qMax(1, qRound(px)));
    f.setBold(bold);
    return f;
}

// Draws text in 'r', reducing the size until it fits.
void drawFit(QPainter &p, const QRectF &r, const QString &text, Qt::Alignment align, double px,
             bool bold = false, bool wrap = true) {
    if (text.isEmpty()) return;
    const int flags = int(align) | (wrap ? Qt::TextWordWrap : 0);
    double size = px;
    for (; size > 6; size -= 0.5) {
        const QFontMetricsF fm(formFont(size, bold));
        const QRectF need = fm.boundingRect(r, flags, text);
        if (need.width() <= r.width() + 0.5 && need.height() <= r.height() + 0.5) break;
    }
    p.setFont(formFont(size, bold));
    p.drawText(r, flags, text);
}

// Vertical heading, read from bottom to top and started at the bottom of the cell.
void drawVertical(QPainter &p, const QRectF &r, const QString &text, double px) {
    if (text.isEmpty()) return;
    p.save();
    p.translate(r.left(), r.bottom());
    p.rotate(-90);
    drawFit(p, QRectF(5, 1, r.height() - 8, r.width() - 2), text, Qt::AlignLeft | Qt::AlignVCenter, px);
    p.restore();
}

// One line of data: elided to the cell.
void drawCell(QPainter &p, const QRectF &r, const QString &text, Qt::Alignment align, double px) {
    if (text.isEmpty()) return;
    const QFont f = formFont(px);
    p.setFont(f);
    const QRectF in = r.adjusted(3, 0, -3, 0);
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

void paintSignature(QPainter &p, const QRectF &box, const Report &r, double px) {
    if (r.signature.isEmpty()) return;
    QFont f("Brush Script MT");
    f.setStyleHint(QFont::Cursive);
    f.setItalic(true);
    f.setPixelSize(qRound(px * 1.35));
    p.save();
    p.setPen(QColor("#1a2a6c"));
    p.setFont(f);
    const QRectF in = box.adjusted(8, 2, -6, -px * 0.8);
    p.drawText(in, Qt::AlignLeft | Qt::AlignVCenter,
               QFontMetricsF(f).elidedText(r.signature, Qt::ElideRight, in.width()));
    p.setPen(Qt::black);
    p.setFont(formFont(px * 0.6));
    p.drawText(box.adjusted(8, 0, -6, -1), Qt::AlignRight | Qt::AlignBottom, r.signedAt);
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
    const bool single = DatabaseManager::instance().registeredMBAs().size() <= 1;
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
        if (!mba.isEmpty()) {
            if (!where.isEmpty() && where != mba) continue;
            if (where.isEmpty() && !single) continue;
        }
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

} // namespace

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
    while (q.next()) {
        const QString lineMba = q.value("mba").toString().trimmed();
        if (!r.mba.isEmpty() && lineMba != r.mba) continue;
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
    QSqlQuery q(QSqlDatabase::database());
    q.exec("SELECT h.record_date, h.change_type, h.increase_u, h.decrease_u, h.weight_iso, h.element_code, "
           "COALESCE(NULLIF(h.mba, ''), b.mba) AS mba, b.element "
           "FROM history h LEFT JOIN batches b ON b.id = h.batch_id ORDER BY h.record_date, h.id");
    while (q.next()) {
        if (!r.mba.isEmpty() && q.value("mba").toString().trimmed() != r.mba) continue;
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
    m.prepare("SELECT id, entry_name, element, weight, unit, fissile FROM mbr_entries "
              "WHERE COALESCE(source, '') NOT LIKE 'ICR:%' AND COALESCE(mba, '') = ? "
              "AND COALESCE(period_from, '') = ? AND COALESCE(period_to, '') = ? ORDER BY id");
    m.addBindValue(r.mba); m.addBindValue(f); m.addBindValue(t);
    m.exec();
    while (m.next()) {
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
    finish(r);
    return r;
}

// ── Painting ─────────────────────────────────────────────────────────────────

void paintPage(QPainter &p, const QRectF &target, const Report &r, int page) {
    const Layout &l = layoutFor(r.form);
    const double scale = qMin(target.width() / l.size.width(), target.height() / l.size.height());
    const QSizeF drawn = l.size * scale;
    const int pages = pageCount(r);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.translate(target.left() + (target.width() - drawn.width()) / 2,
                target.top() + (target.height() - drawn.height()) / 2);
    p.scale(scale, scale);

    const QRectF all(QPointF(0, 0), l.size);
    const double W = l.size.width();
    QPen major(Qt::black, 1.6);
    QPen minor(Qt::black, 1.0);
    QPen rule(kRule, 0.8);

    p.fillRect(all, kPaper);

    // Title
    p.setPen(Qt::black);
    drawFit(p, QRectF(0, 0, W, l.titleH), formTitle(r.form), Qt::AlignCenter, l.titlePx, true, false);

    // Header boxes
    for (const Box &b : l.boxes) {
        if (b.white) p.fillRect(b.r, Qt::white);
        if (b.border) { p.setPen(minor); p.drawRect(b.r); }
        p.setPen(Qt::black);
        const QString text = b.field == Static ? b.text : fieldText(r, b.field, page, pages);
        if (b.field == Signature) { paintSignature(p, b.r, r, l.labelPx); continue; }
        const QRectF in = b.r.adjusted(4, 2, -4, -2);
        drawFit(p, in, text, b.align, l.labelPx, false, false);
    }

    // Card columns of the header block
    p.setFont(formFont(9));
    for (const auto &m : l.marks)
        p.drawText(QRectF(m.first + 2, l.posY, 40, l.codeY0 - l.posY), Qt::AlignLeft | Qt::AlignBottom, m.second);

    // Report-type row
    p.setPen(major);
    p.drawLine(QPointF(0, l.codeY0), QPointF(W, l.codeY0));
    p.setPen(minor);
    for (int i = 0; i + 1 < l.codeEdges.size(); ++i) {
        const QRectF cell(l.codeEdges[i], l.codeY0, l.codeEdges[i + 1] - l.codeEdges[i], l.codeY1 - l.codeY0);
        p.drawRect(cell);
        p.setPen(Qt::black);
        if (i == l.codeCell) drawFit(p, cell.adjusted(4, 0, -2, 0), l.codeLeft, Qt::AlignLeft | Qt::AlignVCenter, l.labelPx);
        if (i == l.codeEdges.size() - 2)
            drawFit(p, cell.adjusted(2, 0, -4, 0), l.codeRight, Qt::AlignRight | Qt::AlignVCenter, l.labelPx, true);
        p.setPen(minor);
    }

    // Column headings
    for (const Group &g : l.groups) {
        const QRectF gr(g.x0, l.groupY0, g.x1 - g.x0, l.groupY1 - l.groupY0);
        p.setPen(minor);
        p.drawRect(gr);
        p.setPen(Qt::black);
        drawFit(p, gr, g.text, Qt::AlignCenter, g.px, false, false);
    }
    auto inGroup = [&](const Col &c) {
        for (const Group &g : l.groups) if (c.x0 >= g.x0 - 0.5 && c.x1 <= g.x1 + 0.5) return true;
        return false;
    };
    for (int i = 0; i < l.cols.size(); ++i) {
        const Col &c = l.cols[i];
        if (i > 0 && l.cols[i - 1].joinNext) continue;     // drawn with the previous column
        const double top = inGroup(c) ? l.groupY1 : l.groupY0;
        const double x1 = c.joinNext && i + 1 < l.cols.size() ? l.cols[i + 1].x1 : c.x1;
        const QRectF hr(c.x0, top, x1 - c.x0, l.headY1 - top);
        p.setPen(minor);
        p.drawRect(hr);
        p.setPen(Qt::black);
        if (c.vertical) drawVertical(p, hr, c.head, l.headPx);
        else {
            // ICR: "ENTRY NO." is printed small and horizontally.
            const double px = (r.form == Form::ICR && i == 0) ? l.headPx * 0.75 : l.headPx;
            drawFit(p, hr.adjusted(2, 2, -2, -2), c.head, Qt::AlignCenter, px);
        }
    }
    p.setPen(major);
    p.drawLine(QPointF(0, l.headY1), QPointF(W, l.headY1));

    // Card columns of the lines
    const double y0 = l.headY1, yLines = l.headY1 + l.stripH;
    const double yEnd = yLines + l.rowH * l.lines;
    p.setPen(Qt::black);
    p.setFont(formFont(9));
    for (const Col &c : l.cols)
        p.drawText(QRectF(c.x0 + 2, y0, c.x1 - c.x0, l.stripH), Qt::AlignLeft | Qt::AlignVCenter, c.pos);

    // Lines
    const int first = page * l.lines;
    for (int i = 0; i < l.lines; ++i) {
        const double y = yLines + i * l.rowH;
        for (const Col &c : l.cols)
            if (!c.shaded) p.fillRect(QRectF(c.x0, y, c.x1 - c.x0, l.rowH), Qt::white);
        p.setPen(i == 0 ? minor : rule);
        for (const Col &c : l.cols)
            if (!c.shaded) p.drawLine(QPointF(c.x0, y), QPointF(c.x1, y));
        p.setPen(Qt::black);
        const int idx = first + i;
        if (idx < r.lines.size()) {
            const QStringList &cells = r.lines[idx];
            for (int k = 0; k < l.cols.size() - 1 && k < cells.size(); ++k) {
                const Col &c = l.cols[k];
                drawCell(p, QRectF(c.x0, y, c.x1 - c.x0, l.rowH), cells[k], c.align, l.dataPx);
            }
        }
        const Col &last = l.cols.last();
        drawCell(p, QRectF(last.x0, y, last.x1 - last.x0, l.rowH), l.lineDigit, Qt::AlignRight, l.dataPx);
    }
    // Column rules through the card-column strip and the lines; the MBR
    // entry-name field has its rule after the code part on the lines only.
    p.setPen(minor);
    for (int i = 1; i < l.cols.size(); ++i) {
        const double top = l.cols[i - 1].joinNext ? yLines : y0;
        p.drawLine(QPointF(l.cols[i].x0, top), QPointF(l.cols[i].x0, yEnd));
    }

    // Outer frame and title rule
    p.setPen(major);
    p.drawLine(QPointF(0, l.titleH), QPointF(W, l.titleH));
    p.drawRect(all.adjusted(0.8, 0.8, -0.8, -0.8));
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
