#ifndef SUBMISSIONS_H
#define SUBMISSIONS_H

#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QList>
#include <QDate>

// =============================================================================
// Submissions: the operator -> regulatory body -> IAEA workflow.
//
// An operator submits the lines of a register (an SQP, CSA, AP or radioactive
// source page), or the ICD, PIL and MBR of an MBA for a period, to the
// regulatory body. The submission keeps a signed snapshot of the lines as they
// were sent. The regulatory body reviews it, completes what is missing (its
// additions are kept apart from the operator's values), and accepts it or
// returns it with comments; an accepted submission is marked as sent to the
// IAEA with the date and the IAEA reference.
//
//   Submitted -> Under review -> Accepted -> Sent to IAEA
//                             \-> Returned (the operator corrects and submits again)
//
// While a submission is Submitted or Under review its lines are locked in the
// operator's register. Operators and the regulatory body on different
// computers exchange signed files (.airx): the operator sends the submission,
// the regulatory body sends back its decision. Files are sealed with
// HMAC-SHA256 using the exchange key set in System Settings, so a file changed
// on the way, or made with another key, is refused.
// =============================================================================
namespace Submissions {

namespace Status {
    inline const QString Submitted   = QStringLiteral("Submitted");
    inline const QString UnderReview = QStringLiteral("Under review");
    inline const QString Returned    = QStringLiteral("Returned");
    inline const QString Accepted    = QStringLiteral("Accepted");
    inline const QString Sent        = QStringLiteral("Sent to IAEA");
    inline QStringList all() { return {Submitted, UnderReview, Returned, Accepted, Sent}; }
}

// The module key of a submission of the CSA accountancy (ICD, PIL and MBR).
inline const QString CsaAccountancy = QStringLiteral("csa_accountancy");

struct Item {
    int recordId = 0;            // the operator's record (0 for imported lines)
    QString kind;                // CSA accountancy: "ICD", "PIL" or "MBR"; empty otherwise
    QVariantMap payload;         // the values as submitted
    QVariantMap supplement;      // values added or corrected by the regulatory body
    QStringList issues;          // completeness problems found when submitted
};

struct Submission {
    int id = 0;
    QString uid;                 // the same on the operator's and the regulator's computer
    QString agreement, module, title;
    QString facility, mba, periodFrom, periodTo;
    QString status;
    QString operatorComment, regulatorComment;
    QString submittedBy, submittedAt, reviewedBy, reviewedAt;
    QString sentAt, iaeaRef;
    QString origin;              // "local" or "imported"
    QString installation;        // the computer the submission was made on
    QList<Item> items;
    bool intact = true;          // signature matches the stored content

    int issueCount() const;
    QVariantMap merged(int index) const;   // payload with the regulator's supplement applied
    bool inReview() const { return status == Status::Submitted || status == Status::UnderReview; }
};

// Title of a module ("2.3–2.5 ICD, PIL and MBR" for the CSA accountancy).
QString moduleTitle(const QString &module);
QString moduleCode(const QString &module);
// Column keys and labels of a module's lines.
QList<QPair<QString, QString>> columns(const QString &module);

// What the IAEA format needs and the line lacks (required fields, the page's
// own checks, and for the CSA accountancy the Code 10 fields).
QStringList completeness(const QString &module, const QVariantMap &payload, const QString &kind = QString());

// ── Operator ───────────────────────────────────────────────────────────────
// Records of a register that are not yet with the regulatory body: never
// submitted, returned, or changed since they were last submitted.
QList<int> pendingRecords(const QString &module);
// Creates a submission of the given records. Returns its id, or -1.
int submitRecords(const QString &module, const QList<int> &recordIds, const QString &facility,
                  const QString &comment, const QDate &from = QDate(), const QDate &to = QDate());
// Submits the ICD lines dated in the period, the PIL items and the MBR
// entries of an MBA. Returns its id, or -1 (nothing to submit or no right).
int submitCsaAccountancy(const QString &mba, const QDate &from, const QDate &to,
                         const QString &facility, const QString &comment);

// Review state of a record: "Not submitted", "Submitted", ..., with
// " — changed since" when the record was edited after it was submitted.
QString recordState(const QString &module, int recordId, const QString &lastChange);
// Records being reviewed cannot be changed or deleted.
bool isLocked(const QString &module, int recordId);
// The latest submission of the CSA accountancy made on this computer that
// holds the line (kind "ICD", "PIL" or "MBR"); id 0 when never submitted.
Submission csaSubmissionOf(const QString &kind, int recordId);
// ICD lines, PIL items and MBR entries are locked while their submission is reviewed.
bool csaLineLocked(const QString &kind, int recordId);

// ── Regulatory body ────────────────────────────────────────────────────────
bool startReview(int id);
bool returnToOperator(int id, const QString &comment);
bool accept(int id, const QString &comment);
bool markSent(int id, const QDate &date, const QString &iaeaRef);
// Adds or corrects a value of a line (empty value removes the addition).
bool setSupplement(int id, int index, const QString &field, const QString &value);

// ── Queries ───────────────────────────────────────────────────────────────
QList<Submission> list(const QString &agreement = QString());
Submission get(int id);
int countWithStatus(const QStringList &statuses, const QString &agreement = QString());

// ── Exchange files ─────────────────────────────────────────────────────────
QString installationId();
// Writes the submission (operator) or the decision (regulatory body).
bool exportFile(int id, const QString &fileName, QString *error = nullptr);
// Reads a file: a submission becomes (or replaces, when resubmitted) an
// imported submission for review; a decision updates the operator's own
// submission. 'message' says what was done.
bool importFile(const QString &fileName, QString *message);

} // namespace Submissions

#endif // SUBMISSIONS_H
