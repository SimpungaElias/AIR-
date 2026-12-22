#ifndef RADIOSOURCES_H
#define RADIOSOURCES_H

#include <QString>
#include <QStringList>
#include <QDate>

// =============================================================================
// Radioactive sources: radionuclide data, decay and the IAEA categorization.
//
// Categories follow IAEA Safety Standards RS-G-1.9 (Categorization of
// Radioactive Sources): the ratio A/D of the source activity to the
// radionuclide's D-value (IAEA EPR-D-VALUES 2006) gives
//   Category 1: A/D >= 1000      Category 2: 10 <= A/D < 1000
//   Category 3: 1 <= A/D < 10    Category 4: 0.01 <= A/D < 1
//   Category 5: A/D < 0.01 (above exemption levels)
// The Code of Conduct on the Safety and Security of Radioactive Sources and its
// Guidance on the Import and Export of Radioactive Sources apply to Category 1
// and 2 sources (consent and prior notification).
// =============================================================================
namespace RadioSources {

struct Nuclide {
    QString name;          // e.g. "Co-60"
    double halfLifeDays;   // physical half-life
    double dValueTBq;      // IAEA D-value
};

// The radionuclides offered in the source register, as "Co-60" etc.
QStringList nuclideNames();
// Data for a name such as "Cs-137" (case-insensitive, "Cs137" also accepted).
// Returns false when unknown.
bool nuclide(const QString &name, Nuclide *out);

// Activity units offered on the screens and their value in becquerel.
QStringList activityUnits();      // TBq, GBq, MBq, kBq, Bq, Ci, mCi
double toBq(double value, const QString &unit);   // 0 when the unit is unknown
// A readable activity, e.g. "3.70 GBq".
QString formatBq(double bq);

// Activity on 'when' of a source of 'bq' becquerel on 'reference'.
double decayed(double bq, const QString &nuclideName, const QDate &reference, const QDate &when);

// Ratio A/D (activity in TBq over the D-value); -1 when the nuclide is unknown.
double aOverD(double bq, const QString &nuclideName);
// IAEA category 1-5 from A/D; 0 when it cannot be worked out.
int category(double aOverD);
QString categoryText(int category);   // "Category 2", or "—"

// Import/export requirements of the Code of Conduct Guidance for a category.
QString importExportRequirement(int category);

} // namespace RadioSources

#endif // RADIOSOURCES_H
