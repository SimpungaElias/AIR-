#ifndef IAEAFORMS_H
#define IAEAFORMS_H

#include <QString>
#include <QList>
#include "../db/DatabaseManager.h"

// =============================================================================
// Reports in the layout of the IAEA forms for States with a Small Quantities
// Protocol (IAEA Services Series 22):
//   - Report on Nuclear Material (initial report and updates), Appendix 2:
//     Part 1 State / SRA information, Part 2 one page per location. Deleted
//     lines are struck through and changed lines shaded, each with a comment.
//   - Report of Exports and Imports, Appendix 3, with shipping containers.
// =============================================================================
namespace IaeaForms {

// HTML of the form for a register ('module' is sqp_initial_report or
// sqp_transfer_report). Empty for registers without an IAEA form.
QString formHtml(const QString &module, const QList<SafeguardsRecord> &records);

// Prints the form to a PDF file; false when the module has no form or the
// file could not be written.
bool exportForm(const QString &module, const QString &fileName, const QList<SafeguardsRecord> &records);

} // namespace IaeaForms

#endif // IAEAFORMS_H
