#ifndef MODULESPEC_H
#define MODULESPEC_H

#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QList>
#include <functional>

// =============================================================================
// Declarative description of a safeguards operation screen. Each SQP / CSA / AP
// operation that is essentially "a register of declarations" is described by a
// ModuleSpec and rendered by RecordModuleWidget (form + register + reports).
// =============================================================================

enum class FieldType {
    Text,            // single line
    MultiLine,       // free text, spans the full form width
    Date,            // stored as yyyy-MM-dd
    Integer,
    Decimal,
    Choice,          // fixed list
    EditableChoice,  // list with free text allowed
    Country,         // searchable IAEA Member State list (stored "CC — Name")
    Element,         // nuclear material element code list
    Facility,        // codes from the CSA facility register (editable)
    MBA,             // codes from the CSA MBA register (editable)
    KMP              // codes from the CSA KMP register (editable)
};

struct FieldSpec {
    QString key;
    QString label;
    FieldType type = FieldType::Text;
    QStringList options;
    bool required = false;
    bool inTable = true;
    QString placeholder;
    int decimals = 3;
};

// A derived column computed from the record payload (e.g. differences,
// effective kilograms, due dates). 'alert' marks the cell for attention.
struct ComputedColumn {
    QString label;
    std::function<QString(const QVariantMap &)> value;
    std::function<bool(const QVariantMap &)> alert;
};

struct ModuleSpec {
    QString key;          // storage key in sg_records.module
    QString agreement;    // "SQP", "CSA" or "AP"
    QString code;         // menu number, e.g. "3.2"
    QString title;        // screen title
    QString legalRef;     // legal basis shown under the title and on reports
    QString description;  // short guidance shown on screen
    QList<FieldSpec> fields;
    QList<ComputedColumn> computed;
};

namespace ModuleCatalog {
    ModuleSpec spec(const QString &key);   // throws nothing: returns empty spec if unknown
    QStringList keys();

    // Shared option lists
    QStringList elementOptions();
    QStringList inventoryChangeCodes();
    QStringList fuelCycleActivities();

    // Nuclear material helpers (INFCIRC/153 para. 104 — effective kilograms)
    double effectiveKilograms(const QString &elementCode, double grams, double enrichmentPercent);
}

#endif // MODULESPEC_H
