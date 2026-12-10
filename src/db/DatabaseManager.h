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
    int  countTamperedRecords();

    // Facility register (CSA 2.1) helpers used across the application
    QStringList registeredMBAs();
    QStringList registeredFacilities();
    QStringList registeredKMPs();

    // ── Inventory Change Report (ICR) ────────────────────────────────────
    bool registerInventoryChange(const QMap<QString, QVariant> &data);
    QSqlQuery getInventoryChanges();
    QSqlQuery getICRData(const QString &mba, const QString &startDate, const QString &endDate);
    bool deleteInventoryChange(int id);
    static bool isIncreaseCode(const QString &code);
    static bool isDecreaseCode(const QString &code);

    // ── General Ledger ───────────────────────────────────────────────────
    bool addManualLedgerEntry(const QMap<QString, QVariant> &data);
    QSqlQuery getManualLedgerEntries();
    bool deleteManualLedgerEntry(int id);
    QSqlQuery getGeneralLedgerData(const QString &mba, const QString &elementFilter);

    // ── List of Inventory Items / Physical Inventory Listing ─────────────
    bool addLIIEntry(const QMap<QString, QVariant> &data);
    QSqlQuery getLIIEntries();
    QSqlQuery getLIIData(const QString &mba, const QString &date);
    bool deleteLIIEntry(int id);

    // ── Nuclear Loss Items ───────────────────────────────────────────────
    bool addNLIEntry(const QMap<QString, QVariant> &data);
    QSqlQuery getNLIEntries();
    bool deleteNLIEntry(int id);

    // ── Material Balance Report ──────────────────────────────────────────
    bool addMBREntry(const QMap<QString, QVariant> &data);
    QSqlQuery getMBREntries(int limit = 0); // 0 = all, >0 = most recent rows
    bool deleteMBREntry(int id);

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
    void initTables();
    void ensureColumn(const QString &table, const QString &column, const QString &type);
    bool requireWrite(const QString &module);
    bool requireAdmin(const QString &module);
    static QString recordSignature(const SafeguardsRecord &r, const QString &payloadJson);
    static QString auditHash(const QString &prev, const QString &ts, const QString &user,
                             const QString &role, const QString &action, const QString &module,
                             const QString &details);
    QString backupDirectory() const;
    QSqlDatabase db;
};

#endif // DATABASEMANAGER_H
