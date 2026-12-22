#ifndef DATABASEMANAGER_H
#define DATABASEMANAGER_H

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QVariant>
#include <QVariantMap>
#include <QMap>
#include <QList>
#include <QDebug>
#include <QStringList>
#include <QDate>

// A record of one safeguards operation (declaration, register entry, report
// log...). Fields live in a JSON payload; the row is signed with SHA-256 so
// that edits made outside AIR are detected.
struct SafeguardsRecord {
    int id = 0;
    QString module;
    QVariantMap payload;
    QString createdBy;
    QString createdAt;
    QString updatedBy;
    QString updatedAt;
    bool intact = true;
};

// A correction by the State Safeguards Inspector to a line of a regulator's report.
struct RegulatorEdit {
    int id = 0;
    QString sourceRef;      // operator record the line comes from; empty for an added line
    QString action;         // EDIT, DELETE or ADD
    QStringList cells;      // the corrected line (EDIT, ADD)
    QStringList baseCells;  // the operator's line when it was corrected (EDIT, DELETE)
    QString editedBy, editedAt;
    bool intact = true;     // signature verified
};

struct AuditEntry {
    int id = 0;
    QString timestamp;
    QString username;
    QString role;
    QString action;
    QString module;
    QString details;
    bool intact = true;   // false when this entry breaks the hash chain
};

struct AuditChainStatus {
    bool intact = true;
    int entries = 0;
    int firstBrokenId = 0;
};

class DatabaseManager {
public:
    static DatabaseManager& instance();
    bool connect();
    QString currentDatabaseName() const;

    // ── Audit trail (hash-chained, append-only) ──────────────────────────
    void logAudit(const QString &action, const QString &module, const QString &details = QString());
    QList<AuditEntry> getAuditEntries(int limit = 0);
    AuditChainStatus verifyAuditChain();

    // ── Safeguards records (SQP / CSA / AP operations) ───────────────────
    int  addRecord(const QString &module, const QVariantMap &payload);
    bool updateRecord(int id, const QVariantMap &payload);
    bool deleteRecord(int id);
    QList<SafeguardsRecord> getRecords(const QString &module);
    // Counts rows whose signature no longer matches; an empty agreement counts all.
    int  countTamperedRecords(const QString &agreement = QString());

    // Facility register (CSA 2.1) helpers used across the application
    QStringList registeredMBAs();
    QStringList registeredFacilities();
    QStringList registeredKMPs();

    // ── Inventory Change Report (ICR) ────────────────────────────────────
    bool registerInventoryChange(const QMap<QString, QVariant> &data);
    QSqlQuery getInventoryChanges();
    QSqlQuery getICRData(const QString &mba, const QString &startDate, const QString &endDate);
    bool updateInventoryChange(int id, const QMap<QString, QVariant> &data);
    QVariantMap getInventoryChange(int id);
    bool deleteInventoryChange(int id);
    // Why the last ICD, PIL or MBR change was refused (empty when it was not).
    QString lastError() const { return m_lastError; }
    static bool isIncreaseCode(const QString &code);
    // True for a code that names no MBA of this facility: empty, or the
    // external-partner placeholder offered by the ICD ("EXT (External)").
    static bool isExternalMba(const QString &code);
    // The MBA an ICD line belongs to: the MBA chosen on the ICD, else the
    // facility side of the transfer (To MBA for an increase, From MBA for a
    // decrease), else the facility's only registered MBA.
    QString resolveIcdMba(const QMap<QString, QVariant> &data);
    static bool isDecreaseCode(const QString &code);
    static bool isLossCode(const QString &code);
    static QString ledgerTypeForCode(const QString &code);
    static QString isotopeCodeFor(const QString &element);

    // Rebuilds the GL, NLI, PIL and MBR rows generated from the ICR.
    void syncDerivedFromIcr();
    // MBR period and MBA used for the MBR totals generated from the ICR.
    void setMbrPeriod(const QString &mba, const QDate &from, const QDate &to, const QString &reportNo);

    // A row of manual_ledger, lii_manual, nli_manual or mbr_entries.
    QVariantMap getRow(const QString &table, int id);
    // Non-empty when the row was generated from the ICR.
    QString derivedSource(const QString &table, int id);

    // ── General Ledger ───────────────────────────────────────────────────
    bool addManualLedgerEntry(const QMap<QString, QVariant> &data);
    QSqlQuery getManualLedgerEntries();
    bool updateManualLedgerEntry(int id, const QMap<QString, QVariant> &data);
    bool deleteManualLedgerEntry(int id);
    QSqlQuery getGeneralLedgerData(const QString &mba, const QString &elementFilter);

    // ── List of Inventory Items / Physical Inventory Listing ─────────────
    bool addLIIEntry(const QMap<QString, QVariant> &data);
    QSqlQuery getLIIEntries();
    QSqlQuery getLIIData(const QString &mba, const QString &date);
    bool updateLIIEntry(int id, const QMap<QString, QVariant> &data);
    bool deleteLIIEntry(int id);

    // ── Nuclear Loss Items ───────────────────────────────────────────────
    bool addNLIEntry(const QMap<QString, QVariant> &data);
    QSqlQuery getNLIEntries();
    bool updateNLIEntry(int id, const QMap<QString, QVariant> &data);
    bool deleteNLIEntry(int id);

    // ── Material Balance Report ──────────────────────────────────────────
    bool addMBREntry(const QMap<QString, QVariant> &data);
    QSqlQuery getMBREntries(int limit = 0); // 0 = all, >0 = most recent rows
    bool updateMBREntry(int id, const QMap<QString, QVariant> &data);
    bool deleteMBREntry(int id);

    // ── Regulator's Code 10 reports (ICR, PIR, MBR) ──────────────────────
    // A State Safeguards Inspector (or Admin) signs a report: the signature
    // holds the SHA-256 digest of the report's content and is shown only while
    // the report still has that content.
    bool signRegulatorReport(const QString &key, const QString &digest, const QString &signatory);
    bool regulatorSignature(const QString &key, QString *digest, QString *signatory, QString *signedAt);
    // Corrections to the lines of a regulator's report (SSI or Admin only).
    // saveRegulatorEdit returns the id of the correction, or -1.
    QList<RegulatorEdit> regulatorEdits(const QString &reportKey);
    int saveRegulatorEdit(const QString &reportKey, const QString &form, const QString &sourceRef,
                          const QString &action, const QStringList &cells, const QStringList &baseCells,
                          int editId = 0);
    bool removeRegulatorEdit(const QString &reportKey, int editId);

    // ── Backup / Restore (Admin only) ────────────────────────────────────
    bool createBackup(const QString &title, const QString &description);
    bool restoreBackup(int backupId);
    QSqlQuery getBackups();
    bool deleteBackup(int backupId);

    // Signature helpers shared with the views that verify integrity.
    static QString ledgerSignature(const QString &date, const QString &ref, const QString &code,
                                   const QString &type, double u, double u235, int items);
    static QString mbrSignature(const QString &cont, const QString &name, const QString &elem,
                                double weight, const QString &unit, double fissile,
                                const QString &isotope, const QString &reportNo);

private:
    DatabaseManager() {}
    bool refuse(const QString &module, const QString &reason);
    QString m_lastError;
    void initTables();
    void ensureColumn(const QString &table, const QString &column, const QString &type);
    bool requireWrite(const QString &module, const QVariantMap &payload = QVariantMap());
    bool refuseDerived(const QString &table, int id, const QString &module);
    int  findOrCreateBatch(const QMap<QString, QVariant> &data, bool decrease);
    bool requireAdmin(const QString &module);
    bool requireRegulator(const QString &what);
    static QString recordSignature(const SafeguardsRecord &r, const QString &payloadJson);
    static QString auditHash(const QString &prev, const QString &ts, const QString &user,
                             const QString &role, const QString &action, const QString &module,
                             const QString &details);
    QString backupDirectory() const;
    QSqlDatabase db;
};

#endif // DATABASEMANAGER_H
