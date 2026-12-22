#ifndef MOVEMENTS_H
#define MOVEMENTS_H

#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariant>

// =============================================================================
// Checks on the recording of nuclear material movements (ICD lines, CSA 2.3).
//
// Errors make the line impossible to report and are refused, also by the
// database layer: shipping or losing more of a batch than the MBA holds, a
// decrease of a batch that never came in, a date in the future, the same MBA
// as shipper and receiver. Warnings are shown to the operator, who may correct
// the line or record it anyway: element and enrichment that do not match, a
// receipt or shipment code that does not match its partner, an international
// transfer without its notification (2.8), a batch recorded with another element.
// =============================================================================

namespace Movements {

struct Result {
    QStringList errors;
    QStringList warnings;
    bool ok() const { return errors.isEmpty(); }
};

// Stock of a batch in one MBA, from the ICD lines.
struct Stock {
    double element = 0;   // g of element
    double fissile = 0;   // g of fissile isotope
};

// Checks one ICD line (the data given to DatabaseManager::registerInventoryChange).
// 'excludeId' is the line being changed, left out of the balance.
Result checkIcd(const QMap<QString, QVariant> &data, int excludeId = 0);
// Checks that deleting an ICD line leaves the later decreases of its batch covered.
Result checkIcdDeletion(int id);
// Stock of a batch per MBA today (MBA "" when the lines have no MBA).
QMap<QString, Stock> batchStock(const QString &batch);
// The receipt (RD) recorded at the receiving MBA for a domestic shipment (SD):
// same batch, date and weight. 0 when there is none.
int matchingReceipt(int shipmentId);
// U-235 content in percent of the element weight (0 when not known).
double enrichment(double elementGrams, double isotopeGrams);

} // namespace Movements

#endif // MOVEMENTS_H
