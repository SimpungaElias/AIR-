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
    QString note;           // where the lines came from (shown on screen, not on the form)
};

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
