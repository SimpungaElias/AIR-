#ifndef SAFEGUARDS_H
#define SAFEGUARDS_H

#include <QString>
#include <QStringList>
#include <QDate>
#include <QList>

// =============================================================================
// Safeguards calculations that are not tied to a single screen:
//   - SQP eligibility against the quantity limits of INFCIRC/153 para. 37
//   - reporting obligations and deadlines for the declaration calendar
// =============================================================================
namespace Safeguards {

// ── Agreements in force (System Settings) ────────────────────────────────────
// Original SQP (1974 text): no initial report, design information 180 days
// before material enters a facility. Modified SQP (GOV/INF/276/Mod.1): initial
// report and annual updates, decision to construct notified, inspections.
enum class Regime { CSA, SqpModified, SqpOriginal };
Regime regime();
bool sqpInForce();
QString regimeSetting(Regime r);     // value stored in Org/regime
QString regimeText(Regime r);        // short description for screens

// ── SQP eligibility ──────────────────────────────────────────────────────────
struct EligibilityLine {
    QString category;    // para. 37 sub-paragraph
    QString basis;       // how the quantity is counted
    double quantity = 0; // in the unit of the limit
    double limit = 0;
    QString unit;
    double percent() const { return limit > 0 ? quantity / limit * 100.0 : 0; }
};

enum class EligibilityState { Eligible, Approaching, NotEligible };

struct EligibilityResult {
    QList<EligibilityLine> lines;
    QStringList warnings;      // facility conditions, missing data
    EligibilityState state = EligibilityState::Eligible;
    QString source;
    int holdings = 0;
};

enum class HoldingsSource { PhysicalInventory, SqpInitialReport };

EligibilityResult evaluateSqpEligibility(HoldingsSource source);
QString stateText(EligibilityState s);
QString resultText(const EligibilityResult &r);   // states the reason when SQP does not apply

// ── Reporting obligations ────────────────────────────────────────────────────
struct Obligation {
    QString id;          // stable identifier used to record submission
    QString agreement;   // SQP / CSA / AP
    QString title;
    QString basis;       // legal basis
    QDate due;
    QString period;
    bool submitted = false;
    QString submittedOn;
    QString reference;
};

enum class ObligationStatus { Submitted, Overdue, DueSoon, Upcoming };

QList<Obligation> obligationsForYear(int year);
// 'agreement' limits the list to SQP, CSA or AP obligations; empty means all.
QList<Obligation> upcomingObligations(const QDate &from, int count, const QString &agreement = QString());
ObligationStatus statusOf(const Obligation &o, const QDate &today = QDate::currentDate());
QString statusText(ObligationStatus s);

} // namespace Safeguards

#endif // SAFEGUARDS_H
