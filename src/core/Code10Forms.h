#ifndef CODE10FORMS_H
#define CODE10FORMS_H

#include <QDate>
#include <QList>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>

class QPainter;

// =============================================================================
// Code10 — the State's accounting reports to the IAEA, drawn in the layout of
// the Code 10 report forms (Subsidiary Arrangements, General Part):
//
//   ICR  Inventory Change Report       FORM R.01.1/c (QCVS)
//   PIR  Physical Inventory Listing    FORM R.02/c   (QCVS)
//   MBR  Material Balance Report       FORM R.03     (QCVS)
//
// These are the regulator's reports. Their lines are not typed in: they are
// built from the facility operator's records — the Inventory Change Document
// (ICD, CSA 2.3), the Physical Inventory Listing (PIL, CSA 2.4) and the Material
// Balance Report (MBR, CSA 2.5) — for one material balance area.
//
// Each form keeps the printed layout: header block, card-column numbers, the
// report-type row, the column headings (vertical where the form has them) and
// a fixed number of lines per page, each ending with the line-type digit.
// Weights follow Code 10 units: grams for enriched uranium and plutonium,
// kilograms for natural and depleted uranium and thorium; the fissile weight
// (uranium only) is always in grams.
// =============================================================================
namespace Code10 {

enum class Form { ICR, PIR, MBR };

// Where a line of a report comes from, and what the inspector did with it.
struct LineInfo {
    enum Origin { Operator, Edited, Added, Removed };
    Origin origin = Operator;
    QString source;          // "ICD:12", "PIL:4", "MBR:7", "CALC:BA:E"; empty for added lines
    QString sourceLabel;     // shown to the user
    QStringList operatorCells;  // the line as the operator's records give it
    int editId = 0;          // the inspector's correction, if any
    QString editedBy;
    bool conflict = false;   // the operator changed the line after it was corrected
    bool sourceGone = false; // the operator's line was deleted after it was corrected
    bool intact = true;      // the correction's signature is valid
};

struct Report {
    Form form = Form::ICR;
    QString country;        // State code
    QString facility;       // facility code
    QString mba;            // material balance area
    QDate from, to;         // ICR / MBR period
    QDate date;             // PIR: date of the physical inventory
    QString reportNo;
    QString signature;      // name of the signatory, empty if unsigned
    QString signedAt;       // yyyy-MM-dd of the signature
    bool signatureStale = false;  // signed, but the lines changed afterwards
    QList<QStringList> lines;   // one entry per report line, cells in column order
    QList<LineInfo> info;       // parallel to lines
    QList<QStringList> removed; // operator lines left out by the inspector (not printed)
    QList<LineInfo> removedInfo;
    QString editKey;            // the report the inspector's corrections belong to
    QString note;           // where the lines came from (shown on screen, not on the form)
};

// The operator's records of an MBA: the dates of its ICD lines and the period
// of the operator's latest MBR entry, so a report can open on the data.
struct Coverage {
    int icdLines = 0;
    QDate first, last;      // first and last ICD line
    int mbrEntries = 0;
    QDate mbrFrom, mbrTo;   // period of the operator's latest MBR entry
};
Coverage coverage(const QString &mba);
// Every MBA the operator's records name (register first).
QStringList reportMbas();
// The MBA of the operator's latest ICD line (empty when none can be told).
QString latestMba();

// Short name and the title printed on the form.
QString shortName(Form f);          // "ICR", "PIR", "MBR"
QString longName(Form f);           // "Inventory Change Report" ...
QString formTitle(Form f);          // "INVENTORY CHANGE REPORT (ICR) FORM R.01.1/c  (QCVS)"
QStringList columnNames(Form f);    // the data columns of a line, in order

// Builds a report for one MBA from the operator's records.
Report buildIcr(const QString &mba, const QDate &from, const QDate &to, const QString &reportNo);
Report buildPir(const QString &mba, const QDate &date, const QString &reportNo);
Report buildMbr(const QString &mba, const QDate &from, const QDate &to, const QString &reportNo);

// SHA-256 over the header and lines (not the signature): a signature is valid
// only while the report still has this content.
QString digest(const Report &r);
// The key a signature is stored under: form, MBA, period or date, report no.
QString signatureKey(const Report &r);
// The key the inspector's corrections are stored under: form, MBA and period
// (or date). The report number is not part of it.
QString editKey(Form f, const QString &mba, const QDate &from, const QDate &to);

// Code 10 conventions shared with the screens.
QString yymmdd(const QDate &d);
QString unitFor(const QString &element);                  // "g" or "kg"
QString formatWeight(double grams, const QString &unit);   // 544613 / 1.336

// Page layout.
QSizeF pageSize(Form f);        // logical size of a page (form units)
int linesPerPage(Form f);
int pageCount(const Report &r);
// Paints page 'page' (0-based) of the report into 'target', keeping the
// proportions of the form.
void paintPage(QPainter &p, const QRectF &target, const Report &r, int page);
// Writes every page to a landscape A4 PDF.
bool exportPdf(const Report &r, const QString &fileName);

} // namespace Code10

#endif // CODE10FORMS_H
