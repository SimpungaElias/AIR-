#include "DatabaseManager.h"
#include "../core/Submissions.h"
#include "../core/Movements.h"
#include "../core/Session.h"
#include <QDateTime>
#include <QDate>
#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QFile>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDebug>
#include <QSqlError>
#include <QSqlRecord>
#include <QSettings>
#include <QSet>
#include <QPair>

DatabaseManager& DatabaseManager::instance() {
    static DatabaseManager _instance;
    return _instance;
}

bool DatabaseManager::connect() {
    if (db.isValid() && db.isOpen()) return true;

    db = QSqlDatabase::contains(QSqlDatabase::defaultConnection)
            ? QSqlDatabase::database()
            : QSqlDatabase::addDatabase("QSQLITE");

    // The operational database lives in the user's Documents folder.
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QDir().mkpath(dir);
    db.setDatabaseName(dir + "/air_inventory.db");

    if (!db.open()) {
        qCritical() << "DB Connection Error:" << db.lastError().text();
        return false;
    }
    initTables();
    return true;
}

QString DatabaseManager::currentDatabaseName() const {
    return db.databaseName();
}

void DatabaseManager::ensureColumn(const QString &table, const QString &column, const QString &type) {
    QSqlQuery q(db);
    q.exec(QString("PRAGMA table_info(%1)").arg(table));
    while (q.next())
        if (q.value("name").toString() == column) return;
    QSqlQuery alter(db);
    alter.exec(QString("ALTER TABLE %1 ADD COLUMN %2 %3").arg(table, column, type));
}

void DatabaseManager::initTables() {
    QSqlQuery query(db);

    // Batches (one row per batch identity)
    query.exec("CREATE TABLE IF NOT EXISTS batches ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT, "
               "batch_number TEXT UNIQUE, mba TEXT, kmp TEXT, building TEXT, room TEXT, "
               "physical_form TEXT, chemical_form TEXT, element TEXT, isotope TEXT, "
               "weight_u REAL, weight_u235 REAL, weight_pu REAL, weight_th REAL, "
               "unit TEXT, manufacturer TEXT, insertion_date TEXT, status TEXT)");

    // Inventory changes (ICR lines)
    query.exec("CREATE TABLE IF NOT EXISTS history ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT, "
               "batch_id INTEGER, change_type TEXT, element_code TEXT, "
               "items_count INTEGER, increase_u REAL, decrease_u REAL, "
               "record_date TEXT, description TEXT, "
               "FOREIGN KEY(batch_id) REFERENCES batches(id))");
    ensureColumn("history", "weight_iso", "REAL");
    ensureColumn("history", "recorded_by", "TEXT");
    // Reporting MBA, KMP, shipper/receiver and report number of the ICR line.
    ensureColumn("history", "mba", "TEXT");
    ensureColumn("history", "kmp", "TEXT");
    ensureColumn("history", "to_mba", "TEXT");
    ensureColumn("history", "from_mba", "TEXT");
    ensureColumn("history", "report_no", "TEXT");
    // Lines imported by the regulatory body from an operator's exchange file.
    ensureColumn("history", "origin", "TEXT");
    // When the operator last changed the line, and (regulator's copies) the operator's line.
    ensureColumn("history", "changed_at", "TEXT");
    ensureColumn("history", "source_ref", "TEXT");

    query.exec("CREATE TABLE IF NOT EXISTS backups ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT, "
               "title TEXT, description TEXT, "
               "filename TEXT, created_date TEXT, created_by TEXT)");

    // General Ledger (signed)
    query.exec("CREATE TABLE IF NOT EXISTS manual_ledger ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT, "
               "date TEXT, ref TEXT, code TEXT, type TEXT, "
               "u_weight REAL, u235_weight REAL, items INTEGER, signature TEXT)");

    // List of Inventory Items
    query.exec("CREATE TABLE IF NOT EXISTS lii_manual ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT, "
               "kmp TEXT, position TEXT, batch TEXT, desc TEXT, "
               "weight_elem REAL, weight_fissile REAL, weight_pu REAL, "
               "burnup REAL, cooling REAL)");
    ensureColumn("lii_manual", "element", "TEXT");

    // Nuclear Loss Items
    query.exec("CREATE TABLE IF NOT EXISTS nli_manual ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT, "
               "batch TEXT, items INTEGER, code TEXT, "
               "u_elem_code TEXT, u_iso_code TEXT, u_weight REAL, u_iso_weight REAL, "
               "p_elem_code TEXT, p_weight REAL)");

    // Material Balance Report (signed)
    query.exec("CREATE TABLE IF NOT EXISTS mbr_entries ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT, "
               "continuation TEXT, entry_name TEXT, element TEXT, "
               "weight REAL, unit TEXT, fissile REAL, "
               "isotope TEXT, report_no TEXT, signature TEXT)");

    // MBA (and, for the MBR, the reporting period) of each PIL item and MBR
    // entry, so the regulator's PIR and MBR pick the right lines.
    ensureColumn("lii_manual", "mba", "TEXT");
    for (const char *c : {"mba", "period_from", "period_to"}) ensureColumn("mbr_entries", c, "TEXT");
    // Rows from earlier versions: the batch's MBA, and the MBR header of the time.
    query.exec("UPDATE lii_manual SET mba = (SELECT b.mba FROM batches b WHERE b.batch_number = lii_manual.batch) "
               "WHERE COALESCE(mba, '') = '' AND EXISTS (SELECT 1 FROM batches b WHERE b.batch_number = lii_manual.batch)");
    {
        QSettings st;
        QSqlQuery fill(db);
        fill.prepare("UPDATE mbr_entries SET mba = ?, period_from = ?, period_to = ? "
                     "WHERE mba IS NULL AND COALESCE(source, '') = ''");
        fill.addBindValue(st.value("MBR/mba").toString());
        fill.addBindValue(st.value("MBR/periodFrom").toString());
        fill.addBindValue(st.value("MBR/periodTo").toString());
        fill.exec();
    }

    // Corrections made by the State Safeguards Inspector to the lines of the
    // regulator's reports. A line from the operator's records is changed
    // (EDIT) or left out (DELETE) by its source reference; lines the SSI adds
    // have no source (ADD). base_cells keeps the operator's line as it was
    // when it was corrected, to tell when the operator changes it later.
    query.exec("CREATE TABLE IF NOT EXISTS regulator_edits ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT, report_key TEXT NOT NULL, form TEXT, source_ref TEXT, "
               "action TEXT NOT NULL, cells TEXT, base_cells TEXT, edited_by TEXT, edited_at TEXT, signature TEXT)");

    // Signatures of the regulator's Code 10 reports (State Safeguards Inspector)
    query.exec("CREATE TABLE IF NOT EXISTS regulator_signatures ("
               "report_key TEXT PRIMARY KEY, digest TEXT, signed_by TEXT, signatory TEXT, "
               "signed_at TEXT, signature TEXT)");

    // 'source' marks rows generated from the ICR (empty for rows entered by hand).
    for (const char *t : {"manual_ledger", "lii_manual", "nli_manual", "mbr_entries"})
        ensureColumn(t, "source", "TEXT");

    // Safeguards records for SQP / CSA / AP operations (signed JSON payload)
    query.exec("CREATE TABLE IF NOT EXISTS sg_records ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT, "
               "module TEXT NOT NULL, payload TEXT NOT NULL, "
               "created_by TEXT, created_at TEXT, updated_by TEXT, updated_at TEXT, "
               "signature TEXT)");
    query.exec("CREATE INDEX IF NOT EXISTS idx_sg_records_module ON sg_records(module)");

    // Audit trail (hash chain)
    query.exec("CREATE TABLE IF NOT EXISTS audit_log ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT, "
               "ts TEXT, username TEXT, role TEXT, action TEXT, module TEXT, details TEXT, "
               "prev_hash TEXT, hash TEXT)");

    // Schema version 3: GL, PIL, NLI and MBR lines are generated from the ICR.
    // Post the inventory changes already recorded once, when upgrading.
    query.exec("PRAGMA user_version");
    const int version = query.next() ? query.value(0).toInt() : 0;
    if (version < 3) {
        db.transaction();
        syncDerivedFromIcr();
        db.commit();
        query.exec("PRAGMA user_version = 3");
    }
}

// =========================================================
// ACCESS CONTROL
// =========================================================

bool DatabaseManager::requireWrite(const QString &module, const QVariantMap &payload) {
    Session &session = Session::instance();
    if (!session.canWrite()) {
        logAudit("ACCESS DENIED", module, "Write attempted by a read-only account");
        qWarning() << "RBAC: write blocked for" << session.username() << "on" << module;
        return false;
    }
    QString agreement = Agreements::forModule(module);
    if (agreement.isEmpty() && module == "calendar_submission")
        agreement = Agreements::forObligation(payload.value("obligation_id").toString());
    if (session.canWriteAgreement(agreement)) return true;
    logAudit("ACCESS DENIED", module, QString("Write outside the account's agreement (%1)").arg(agreement));
    qWarning() << "RBAC:" << session.role() << "may not write" << module;
    return false;
}

// =========================================================
// REGULATOR'S REPORTS (Code 10 ICR / PIR / MBR)
// =========================================================

static QString regulatorRowSignature(const QString &key, const QString &digest, const QString &by,
                                     const QString &signatory, const QString &at) {
    const QString raw = QStringList{key, digest, by, signatory, at}.join('|');
    return QString::fromLatin1(QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Sha256).toHex());
}

bool DatabaseManager::signRegulatorReport(const QString &key, const QString &digest, const QString &signatory) {
    const Session &session = Session::instance();
    if (!session.canViewRegulatorReports()) {
        logAudit("ACCESS DENIED", "Regulator reports", "Signature attempted by an account that is not a State Safeguards Inspector");
        return false;
    }
    const QString at = QDate::currentDate().toString("yyyy-MM-dd");
    QSqlQuery q(db);
    q.prepare("INSERT OR REPLACE INTO regulator_signatures (report_key, digest, signed_by, signatory, signed_at, signature) "
              "VALUES (?, ?, ?, ?, ?, ?)");
    q.addBindValue(key);
    q.addBindValue(digest);
    q.addBindValue(session.username());
    q.addBindValue(signatory);
    q.addBindValue(at);
    q.addBindValue(regulatorRowSignature(key, digest, session.username(), signatory, at));
    if (!q.exec()) return false;
    logAudit("SIGN", "Regulator reports", QString("%1 signed by %2 (digest %3)").arg(key, signatory, digest.left(16)));
    return true;
}

bool DatabaseManager::regulatorSignature(const QString &key, QString *digest, QString *signatory, QString *signedAt) {
    QSqlQuery q(db);
    q.prepare("SELECT digest, signed_by, signatory, signed_at, signature FROM regulator_signatures WHERE report_key = ?");
    q.addBindValue(key);
    if (!q.exec() || !q.next()) return false;
    const QString d = q.value(0).toString(), by = q.value(1).toString(), who = q.value(2).toString(),
                  at = q.value(3).toString();
    // A row changed outside AIR is not a signature.
    if (q.value(4).toString() != regulatorRowSignature(key, d, by, who, at)) return false;
    if (digest) *digest = d;
    if (signatory) *signatory = who;
    if (signedAt) *signedAt = at;
    return true;
}

static QString cellsJson(const QStringList &cells) {
    return QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(cells)).toJson(QJsonDocument::Compact));
}

static QStringList cellsFromJson(const QString &json) {
    QStringList out;
    for (const QJsonValue &v : QJsonDocument::fromJson(json.toUtf8()).array()) out << v.toString();
    return out;
}

static QString regulatorEditSignature(const QString &key, const QString &source, const QString &action,
                                      const QString &cells, const QString &base, const QString &by, const QString &at) {
    const QString raw = QStringList{key, source, action, cells, base, by, at}.join('|');
    return QString::fromLatin1(QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Sha256).toHex());
}

bool DatabaseManager::requireRegulator(const QString &what) {
    if (Session::instance().canViewRegulatorReports()) return true;
    logAudit("ACCESS DENIED", "Regulator reports", QString("%1 attempted by an account that is not a State Safeguards Inspector").arg(what));
    return false;
}

QList<RegulatorEdit> DatabaseManager::regulatorEdits(const QString &reportKey) {
    QList<RegulatorEdit> out;
    QSqlQuery q(db);
    q.prepare("SELECT id, source_ref, action, cells, base_cells, edited_by, edited_at, signature "
              "FROM regulator_edits WHERE report_key = ? ORDER BY id");
    q.addBindValue(reportKey);
    q.exec();
    while (q.next()) {
        RegulatorEdit e;
        e.id = q.value(0).toInt();
        e.sourceRef = q.value(1).toString();
        e.action = q.value(2).toString();
        e.cells = cellsFromJson(q.value(3).toString());
        e.baseCells = cellsFromJson(q.value(4).toString());
        e.editedBy = q.value(5).toString();
        e.editedAt = q.value(6).toString();
        e.intact = q.value(7).toString() == regulatorEditSignature(reportKey, e.sourceRef, e.action, q.value(3).toString(),
                                                                    q.value(4).toString(), e.editedBy, e.editedAt);
        out << e;
    }
    return out;
}

int DatabaseManager::saveRegulatorEdit(const QString &reportKey, const QString &form, const QString &sourceRef,
                                       const QString &action, const QStringList &cells, const QStringList &baseCells,
                                       int editId) {
    if (!requireRegulator("Changing a report line")) return -1;
    const QString by = Session::instance().username();
    const QString at = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    const QString c = cellsJson(cells), b = cellsJson(baseCells);
    // One correction per operator line: replace the earlier one.
    if (editId <= 0 && !sourceRef.isEmpty()) {
        QSqlQuery f(db);
        f.prepare("SELECT id FROM regulator_edits WHERE report_key = ? AND source_ref = ?");
        f.addBindValue(reportKey); f.addBindValue(sourceRef);
        if (f.exec() && f.next()) editId = f.value(0).toInt();
    }
    QSqlQuery q(db);
    if (editId > 0) {
        q.prepare("UPDATE regulator_edits SET action = ?, cells = ?, base_cells = ?, edited_by = ?, edited_at = ?, "
                  "signature = ? WHERE id = ? AND report_key = ?");
        q.addBindValue(action); q.addBindValue(c); q.addBindValue(b); q.addBindValue(by); q.addBindValue(at);
        q.addBindValue(regulatorEditSignature(reportKey, sourceRef, action, c, b, by, at));
        q.addBindValue(editId); q.addBindValue(reportKey);
        if (!q.exec() || q.numRowsAffected() == 0) return -1;
    } else {
        q.prepare("INSERT INTO regulator_edits (report_key, form, source_ref, action, cells, base_cells, edited_by, "
                  "edited_at, signature) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)");
        q.addBindValue(reportKey); q.addBindValue(form); q.addBindValue(sourceRef); q.addBindValue(action);
        q.addBindValue(c); q.addBindValue(b); q.addBindValue(by); q.addBindValue(at);
        q.addBindValue(regulatorEditSignature(reportKey, sourceRef, action, c, b, by, at));
        if (!q.exec()) return -1;
        editId = q.lastInsertId().toInt();
    }
    const QString what = action == "ADD" ? "Line added" : action == "DELETE" ? "Line left out" : "Line corrected";
    logAudit(action == "ADD" ? "CREATE" : action == "DELETE" ? "DELETE" : "UPDATE", "Regulator reports",
             QString("%1: %2%3").arg(reportKey, what, sourceRef.isEmpty() ? QString() : " (" + sourceRef + ")"));
    return editId;
}

bool DatabaseManager::removeRegulatorEdit(const QString &reportKey, int editId) {
    if (!requireRegulator("Removing a report correction")) return false;
    QSqlQuery q(db);
    q.prepare("SELECT source_ref, action FROM regulator_edits WHERE id = ? AND report_key = ?");
    q.addBindValue(editId); q.addBindValue(reportKey);
    if (!q.exec() || !q.next()) return false;
    const QString source = q.value(0).toString(), action = q.value(1).toString();
    QSqlQuery d(db);
    d.prepare("DELETE FROM regulator_edits WHERE id = ?");
    d.addBindValue(editId);
    if (!d.exec()) return false;
    logAudit(action == "ADD" ? "DELETE" : "UPDATE", "Regulator reports",
             action == "ADD" ? QString("%1: added line deleted").arg(reportKey)
                             : QString("%1: operator's line restored (%2)").arg(reportKey, source));
    return true;
}

bool DatabaseManager::requireAdmin(const QString &module) {
    if (Session::instance().isAdmin()) return true;
    logAudit("ACCESS DENIED", module, "Administrator action attempted by a non-admin account");
    return false;
}

// =========================================================
// AUDIT TRAIL
// =========================================================

QString DatabaseManager::auditHash(const QString &prev, const QString &ts, const QString &user,
                                   const QString &role, const QString &action, const QString &module,
                                   const QString &details) {
    const QString raw = QStringList{prev, ts, user, role, action, module, details}.join('|');
    return QString::fromLatin1(QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Sha256).toHex());
}

void DatabaseManager::logAudit(const QString &action, const QString &module, const QString &details) {
    if (!db.isOpen()) return;

    QString prev;
    QSqlQuery last(db);
    last.exec("SELECT hash FROM audit_log ORDER BY id DESC LIMIT 1");
    if (last.next()) prev = last.value(0).toString();

    const QString ts = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    const QString user = Session::instance().isActive() ? Session::instance().username() : QStringLiteral("-");
    const QString role = Session::instance().isActive() ? Session::instance().role() : QStringLiteral("-");

    QSqlQuery q(db);
    q.prepare("INSERT INTO audit_log (ts, username, role, action, module, details, prev_hash, hash) "
              "VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(ts);
    q.addBindValue(user);
    q.addBindValue(role);
    q.addBindValue(action);
    q.addBindValue(module);
    q.addBindValue(details);
    q.addBindValue(prev);
    q.addBindValue(auditHash(prev, ts, user, role, action, module, details));
    if (!q.exec()) qWarning() << "Audit write failed:" << q.lastError().text();
}

QList<AuditEntry> DatabaseManager::getAuditEntries(int limit) {
    QList<AuditEntry> out;
    QSqlQuery q(db);
    q.exec("SELECT id, ts, username, role, action, module, details, prev_hash, hash FROM audit_log ORDER BY id ASC");
    QString expectedPrev;
    while (q.next()) {
        AuditEntry e;
        e.id = q.value(0).toInt();
        e.timestamp = q.value(1).toString();
        e.username = q.value(2).toString();
        e.role = q.value(3).toString();
        e.action = q.value(4).toString();
        e.module = q.value(5).toString();
        e.details = q.value(6).toString();
        const QString prev = q.value(7).toString();
        const QString hash = q.value(8).toString();
        e.intact = (prev == expectedPrev) &&
                   (hash == auditHash(prev, e.timestamp, e.username, e.role, e.action, e.module, e.details));
        expectedPrev = hash;
        out.append(e);
    }
    if (limit > 0 && out.size() > limit) out = out.mid(out.size() - limit);
    return out;
}

AuditChainStatus DatabaseManager::verifyAuditChain() {
    AuditChainStatus st;
    const QList<AuditEntry> entries = getAuditEntries();
    st.entries = entries.size();
    for (const AuditEntry &e : entries) {
        if (!e.intact) { st.intact = false; st.firstBrokenId = e.id; break; }
    }
    return st;
}

// =========================================================
// SAFEGUARDS RECORDS (SQP / CSA / AP)
// =========================================================

static QString payloadToJson(const QVariantMap &payload) {
    return QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(payload)).toJson(QJsonDocument::Compact));
}

QString DatabaseManager::recordSignature(const SafeguardsRecord &r, const QString &payloadJson) {
    const QString raw = QStringList{r.module, payloadJson, r.createdBy, r.createdAt,
                                    r.updatedBy, r.updatedAt}.join('|');
    return QString::fromLatin1(QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Sha256).toHex());
}

int DatabaseManager::addRecord(const QString &module, const QVariantMap &payload) {
    if (!requireWrite(module, payload)) return -1;

    SafeguardsRecord r;
    r.module = module;
    r.createdBy = Session::instance().username();
    r.createdAt = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    const QString json = payloadToJson(payload);

    QSqlQuery q(db);
    q.prepare("INSERT INTO sg_records (module, payload, created_by, created_at, updated_by, updated_at, signature) "
              "VALUES (?, ?, ?, ?, '', '', ?)");
    q.addBindValue(module);
    q.addBindValue(json);
    q.addBindValue(r.createdBy);
    q.addBindValue(r.createdAt);
    q.addBindValue(recordSignature(r, json));
    if (!q.exec()) {
        qWarning() << "addRecord failed:" << q.lastError().text();
        return -1;
    }
    const int id = q.lastInsertId().toInt();
    logAudit("CREATE", module, QString("Record #%1").arg(id));
    return id;
}

bool DatabaseManager::updateRecord(int id, const QVariantMap &payload) {
    QSqlQuery sel(db);
    sel.prepare("SELECT module, created_by, created_at FROM sg_records WHERE id = ?");
    sel.addBindValue(id);
    if (!sel.exec() || !sel.next()) return false;

    SafeguardsRecord r;
    r.id = id;
    r.module = sel.value(0).toString();
    r.createdBy = sel.value(1).toString();
    r.createdAt = sel.value(2).toString();
    if (!requireWrite(r.module, payload)) return false;
    if (Submissions::isLocked(r.module, id)) {
        logAudit("ACCESS DENIED", r.module, QString("Record #%1 is with the regulatory body for review").arg(id));
        return false;
    }

    r.updatedBy = Session::instance().username();
    r.updatedAt = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    const QString json = payloadToJson(payload);

    QSqlQuery q(db);
    q.prepare("UPDATE sg_records SET payload = ?, updated_by = ?, updated_at = ?, signature = ? WHERE id = ?");
    q.addBindValue(json);
    q.addBindValue(r.updatedBy);
    q.addBindValue(r.updatedAt);
    q.addBindValue(recordSignature(r, json));
    q.addBindValue(id);
    if (!q.exec()) return false;
    logAudit("UPDATE", r.module, QString("Record #%1").arg(id));
    return true;
}

bool DatabaseManager::deleteRecord(int id) {
    QSqlQuery sel(db);
    sel.prepare("SELECT module, payload FROM sg_records WHERE id = ?");
    sel.addBindValue(id);
    if (!sel.exec() || !sel.next()) return false;
    const QString module = sel.value(0).toString();
    const QVariantMap stored = QJsonDocument::fromJson(sel.value(1).toString().toUtf8()).object().toVariantMap();
    if (!requireWrite(module, stored)) return false;
    if (Submissions::isLocked(module, id)) {
        logAudit("ACCESS DENIED", module, QString("Record #%1 is with the regulatory body for review").arg(id));
        return false;
    }

    QSqlQuery q(db);
    q.prepare("DELETE FROM sg_records WHERE id = ?");
    q.addBindValue(id);
    if (!q.exec()) return false;
    logAudit("DELETE", module, QString("Record #%1").arg(id));
    return true;
}

QList<SafeguardsRecord> DatabaseManager::getRecords(const QString &module) {
    QList<SafeguardsRecord> out;
    QSqlQuery q(db);
    if (module.isEmpty()) {
        q.prepare("SELECT id, module, payload, created_by, created_at, updated_by, updated_at, signature "
                  "FROM sg_records ORDER BY id ASC");
    } else {
        q.prepare("SELECT id, module, payload, created_by, created_at, updated_by, updated_at, signature "
                  "FROM sg_records WHERE module = ? ORDER BY id ASC");
        q.addBindValue(module);
    }
    q.exec();
    while (q.next()) {
        SafeguardsRecord r;
        r.id = q.value(0).toInt();
        r.module = q.value(1).toString();
        const QString json = q.value(2).toString();
        r.payload = QJsonDocument::fromJson(json.toUtf8()).object().toVariantMap();
        r.createdBy = q.value(3).toString();
        r.createdAt = q.value(4).toString();
        r.updatedBy = q.value(5).toString();
        r.updatedAt = q.value(6).toString();
        r.intact = (q.value(7).toString() == recordSignature(r, json));
        out.append(r);
    }
    return out;
}

int DatabaseManager::countTamperedRecords(const QString &agreement) {
    int tampered = 0;
    for (const SafeguardsRecord &r : getRecords(QString())) {
        if (r.intact) continue;
        if (!agreement.isEmpty()) {
            QString a = Agreements::forModule(r.module);
            if (a.isEmpty() && r.module == "calendar_submission")
                a = Agreements::forObligation(r.payload.value("obligation_id").toString());
            if (a != agreement) continue;
        }
        ++tampered;
    }
    // The General Ledger and the MBR belong to the CSA.
    if (!agreement.isEmpty() && agreement != Agreements::CSA) return tampered;

    QSqlQuery gl(db);
    gl.exec("SELECT date, ref, code, type, u_weight, u235_weight, items, signature FROM manual_ledger");
    while (gl.next()) {
        const QString sig = gl.value(7).toString();
        if (sig.isEmpty()) continue;
        if (sig != ledgerSignature(gl.value(0).toString(), gl.value(1).toString(), gl.value(2).toString(),
                                   gl.value(3).toString(), gl.value(4).toDouble(), gl.value(5).toDouble(),
                                   gl.value(6).toInt()))
            ++tampered;
    }

    QSqlQuery mbr(db);
    mbr.exec("SELECT continuation, entry_name, element, weight, unit, fissile, isotope, report_no, signature FROM mbr_entries");
    while (mbr.next()) {
        const QString sig = mbr.value(8).toString();
        if (sig.isEmpty()) continue;
        if (sig != mbrSignature(mbr.value(0).toString(), mbr.value(1).toString(), mbr.value(2).toString(),
                                mbr.value(3).toDouble(), mbr.value(4).toString(), mbr.value(5).toDouble(),
                                mbr.value(6).toString(), mbr.value(7).toString()))
            ++tampered;
    }
    return tampered;
}

static QStringList codesFromRegister(DatabaseManager &dm, const QString &module) {
    QStringList out;
    for (const SafeguardsRecord &r : dm.getRecords(module)) {
        const QString code = r.payload.value("code").toString().trimmed();
        if (!code.isEmpty() && !out.contains(code)) out << code;
    }
    return out;
}

QStringList DatabaseManager::registeredMBAs()       { return codesFromRegister(*this, "csa_mba"); }
QStringList DatabaseManager::registeredFacilities() { return codesFromRegister(*this, "csa_facility"); }
QStringList DatabaseManager::registeredKMPs()       { return codesFromRegister(*this, "csa_kmp"); }

// =========================================================
// INVENTORY CHANGE REPORT (ICR)
//
// The ICR is the source of the CSA accountancy records. Every change to an
// ICR line is propagated, in the same transaction, to:
//   - the General Ledger (one line per ICR line),
//   - the Nuclear Loss Items (ICR lines with code LN, LD or LA),
//   - the Physical Inventory Listing (one item per batch with a positive
//     balance; position, material code and burnup stay as entered),
//   - the Material Balance Report (totals per change code and element for the
//     MBR period and MBA).
// Generated rows carry a 'source' key and can only be changed through the ICR.
// =========================================================

bool DatabaseManager::isIncreaseCode(const QString &code) {
    static const QStringList inc = {"RD", "RF", "RS", "RN", "NP", "DU", "DQ", "GA"};
    return inc.contains(code.left(2).toUpper());
}

bool DatabaseManager::isExternalMba(const QString &code) {
    const QString c = code.trimmed().toUpper();
    return c.isEmpty() || c == "EXT" || c.startsWith("EXT ") || c.startsWith("EXT(") || c == "EXTERNAL";
}

QString DatabaseManager::resolveIcdMba(const QMap<QString, QVariant> &data) {
    const QString chosen = data.value("mba").toString().trimmed();
    if (!isExternalMba(chosen)) return chosen;
    const bool decrease = isDecreaseCode(data.value("change_code").toString());
    const QString own = data.value(decrease ? "from_mba" : "to_mba").toString().trimmed();
    if (!isExternalMba(own)) return own;
    const QStringList reg = registeredMBAs();
    return reg.size() == 1 ? reg.first() : QString();
}

bool DatabaseManager::isDecreaseCode(const QString &code) {
    static const QStringList dec = {"SD", "SF", "SN", "LN", "LD", "LA", "LE", "EU", "EQ", "TU", "TW"};
    return dec.contains(code.left(2).toUpper());
}

bool DatabaseManager::isLossCode(const QString &code) {
    static const QStringList loss = {"LN", "LD", "LA"};
    return loss.contains(code.left(2).toUpper());
}

QString DatabaseManager::ledgerTypeForCode(const QString &code) {
    const QString c = code.left(2).toUpper();
    if (c == "RD" || c == "RF" || c == "RS" || c == "RN") return QStringLiteral("Receipt");
    if (c == "SD" || c == "SF" || c == "SN")             return QStringLiteral("Shipment");
    if (c == "LN")                                        return QStringLiteral("Nuclear Loss");
    if (isIncreaseCode(c))                                return QStringLiteral("Other Increase");
    return QStringLiteral("Other Decrease");
}

QString DatabaseManager::isotopeCodeFor(const QString &element) {
    const QString e = element.left(1).toUpper();
    if (e == "E") return QStringLiteral("G");
    if (e == "N" || e == "D") return QStringLiteral("C");
    if (e == "T") return QStringLiteral("T");
    return QString();
}

QString DatabaseManager::derivedSource(const QString &table, int id) {
    static const QStringList allowed = {"manual_ledger", "mbr_entries", "nli_manual", "lii_manual"};
    if (!allowed.contains(table)) return QString();
    QSqlQuery q(db);
    q.prepare(QString("SELECT source FROM %1 WHERE id = ?").arg(table));
    q.addBindValue(id);
    if (q.exec() && q.next()) return q.value(0).toString();
    return QString();
}

QVariantMap DatabaseManager::getRow(const QString &table, int id) {
    static const QStringList allowed = {"manual_ledger", "mbr_entries", "nli_manual", "lii_manual"};
    QVariantMap out;
    if (!allowed.contains(table)) return out;
    QSqlQuery q(db);
    q.prepare(QString("SELECT * FROM %1 WHERE id = ?").arg(table));
    q.addBindValue(id);
    if (q.exec() && q.next()) {
        const QSqlRecord rec = q.record();
        for (int i = 0; i < rec.count(); ++i) out.insert(rec.fieldName(i), q.value(i));
    }
    return out;
}

QVariantMap DatabaseManager::getInventoryChange(int id) {
    QVariantMap out;
    QSqlQuery q(db);
    q.prepare("SELECT h.id, h.record_date, h.change_type, h.items_count, h.increase_u, h.decrease_u, "
              "COALESCE(h.weight_iso, 0) AS weight_iso, h.mba, h.report_no, h.to_mba, h.from_mba, "
              "COALESCE(NULLIF(h.kmp, ''), b.kmp) AS kmp, b.batch_number, b.element, b.physical_form "
              "FROM history h JOIN batches b ON h.batch_id = b.id WHERE h.id = ?");
    q.addBindValue(id);
    if (q.exec() && q.next()) {
        const QSqlRecord rec = q.record();
        for (int i = 0; i < rec.count(); ++i) out.insert(rec.fieldName(i), q.value(i));
    }
    return out;
}

int DatabaseManager::findOrCreateBatch(const QMap<QString, QVariant> &data, bool decrease) {
    QSqlQuery find(db);
    find.prepare("SELECT id FROM batches WHERE batch_number = ?");
    find.addBindValue(data["batch_number"].toString().trimmed());
    if (find.exec() && find.next()) {
        const int id = find.value(0).toInt();
        // Keep the batch description current with its latest inventory change.
        QSqlQuery up(db);
        up.prepare("UPDATE batches SET element = COALESCE(NULLIF(?, ''), element), "
                   "physical_form = COALESCE(NULLIF(?, ''), physical_form), "
                   "kmp = COALESCE(NULLIF(?, ''), kmp), "
                   "mba = CASE WHEN TRIM(COALESCE(mba, '')) = '' OR UPPER(TRIM(mba)) LIKE 'EXT%' "
                   "           THEN COALESCE(NULLIF(?, ''), mba) ELSE mba END WHERE id = ?");
        up.addBindValue(data["element"].toString());
        up.addBindValue(data["physical_form"].toString());
        up.addBindValue(data["kmp"].toString());
        up.addBindValue(data.value("mba").toString());
        up.addBindValue(id);
        up.exec();
        return id;
    }
    QSqlQuery ins(db);
    ins.prepare("INSERT INTO batches (batch_number, mba, kmp, building, room, "
                "physical_form, chemical_form, element, weight_u, weight_u235, "
                "unit, manufacturer, insertion_date, status) "
                "VALUES (:bn, :mba, :kmp, :bldg, :room, :pf, :cf, :el, "
                ":wu, :wu235, :unit, :mfg, :date, 'Active')");
    ins.bindValue(":bn", data["batch_number"].toString().trimmed());
    Q_UNUSED(decrease);
    ins.bindValue(":mba", data.value("mba").toString());
    ins.bindValue(":kmp", data["kmp"]);
    ins.bindValue(":bldg", data["building"]);
    ins.bindValue(":room", data["room"]);
    ins.bindValue(":pf", data["physical_form"]);
    ins.bindValue(":cf", data["chemical_form"]);
    ins.bindValue(":el", data["element"]);
    ins.bindValue(":wu", data["weight_u"].toDouble());
    ins.bindValue(":wu235", data["weight_u235"].toDouble());
    ins.bindValue(":unit", data["unit"]);
    ins.bindValue(":mfg", data["manufacturer"]);
    ins.bindValue(":date", data["date"]);
    if (!ins.exec()) return -1;
    return ins.lastInsertId().toInt();
}

// Writes the history columns shared by insert and update.
static void bindHistory(QSqlQuery &h, int batchId, const QMap<QString, QVariant> &data) {
    const QString code = data["change_code"].toString().left(2).toUpper();
    const bool decrease = DatabaseManager::isDecreaseCode(code);
    const double weight = data["weight_u"].toDouble();
    h.addBindValue(batchId);
    h.addBindValue(code);
    h.addBindValue(data["element"].toString().left(1).toUpper());
    h.addBindValue(data["count"].toInt());
    h.addBindValue(decrease ? 0.0 : weight);
    h.addBindValue(decrease ? weight : 0.0);
    h.addBindValue(data["weight_u235"].toDouble());
    h.addBindValue(data["date"]);
    h.addBindValue(decrease ? "To " + data["to_mba"].toString() : "From " + data["from_mba"].toString());
    h.addBindValue(data.value("mba").toString());
    h.addBindValue(data.value("kmp").toString());
    h.addBindValue(data.value("to_mba").toString());
    h.addBindValue(data.value("from_mba").toString());
    h.addBindValue(data.value("report_no").toString());
}

bool DatabaseManager::refuse(const QString &module, const QString &reason) {
    m_lastError = reason;
    logAudit("REFUSED", module, reason);
    return false;
}

namespace {
QString lockReason(const QString &what, int id, const QString &kind) {
    const Submissions::Submission s = Submissions::csaSubmissionOf(kind, id);
    return QString("%1 is in submission #%2, which the regulatory body is reviewing (%3). It can be changed "
                   "when the submission is accepted or returned.").arg(what).arg(s.id).arg(s.status);
}
} // namespace

bool DatabaseManager::registerInventoryChange(const QMap<QString, QVariant> &input) {
    m_lastError.clear();
    QMap<QString, QVariant> data = input;
    data["mba"] = resolveIcdMba(input);
    if (!requireWrite("ICR")) return false;
    const Movements::Result check = Movements::checkIcd(input);
    if (!check.ok()) return refuse("ICR", check.errors.join(" "));

    const QString code = data["change_code"].toString().left(2).toUpper();
    const bool decrease = isDecreaseCode(code);

    db.transaction();
    const int batchId = findOrCreateBatch(data, decrease);
    if (batchId < 0) { db.rollback(); return false; }

    QSqlQuery h(db);
    h.prepare("INSERT INTO history (batch_id, change_type, element_code, items_count, increase_u, decrease_u, "
              "weight_iso, record_date, description, mba, kmp, to_mba, from_mba, report_no, recorded_by) "
              "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    bindHistory(h, batchId, data);
    h.addBindValue(Session::instance().username());
    if (!h.exec()) { db.rollback(); return false; }

    syncDerivedFromIcr();
    db.commit();
    logAudit("CREATE", "ICR", QString("%1 %2 batch %3, %4 g (GL, PIL, MBR%5 updated)")
             .arg(code, decrease ? "decrease" : "increase", data["batch_number"].toString())
             .arg(data["weight_u"].toDouble(), 0, 'f', 2)
             .arg(isLossCode(code) ? ", NLI" : ""));
    return true;
}

bool DatabaseManager::updateInventoryChange(int id, const QMap<QString, QVariant> &input) {
    m_lastError.clear();
    QMap<QString, QVariant> data = input;
    data["mba"] = resolveIcdMba(input);
    if (!requireWrite("ICR")) return false;
    if (Submissions::csaLineLocked("ICD", id)) return refuse("ICR", lockReason(QString("ICD line #%1").arg(id), id, "ICD"));
    const Movements::Result check = Movements::checkIcd(input, id);
    if (!check.ok()) return refuse("ICR", check.errors.join(" "));

    const QString code = data["change_code"].toString().left(2).toUpper();
    db.transaction();
    const int batchId = findOrCreateBatch(data, isDecreaseCode(code));
    if (batchId < 0) { db.rollback(); return false; }

    QSqlQuery h(db);
    h.prepare("UPDATE history SET batch_id = ?, change_type = ?, element_code = ?, items_count = ?, "
              "increase_u = ?, decrease_u = ?, weight_iso = ?, record_date = ?, description = ?, "
              "mba = ?, kmp = ?, to_mba = ?, from_mba = ?, report_no = ?, changed_at = ? WHERE id = ?");
    bindHistory(h, batchId, data);
    h.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
    h.addBindValue(id);
    if (!h.exec() || h.numRowsAffected() == 0) { db.rollback(); return false; }

    QSqlQuery cleanup(db);
    cleanup.exec("DELETE FROM batches WHERE id NOT IN (SELECT DISTINCT batch_id FROM history)");
    syncDerivedFromIcr();
    db.commit();
    logAudit("UPDATE", "ICR", QString("Inventory change #%1: %2 batch %3, %4 g (linked records updated)")
             .arg(id).arg(code, data["batch_number"].toString()).arg(data["weight_u"].toDouble(), 0, 'f', 2));
    return true;
}

QSqlQuery DatabaseManager::getInventoryChanges() {
    QSqlQuery query(db);
    query.prepare("SELECT h.id, h.record_date, h.change_type, b.batch_number, h.items_count, "
                  "b.element, b.physical_form, h.increase_u, h.decrease_u, "
                  "COALESCE(h.weight_iso, b.weight_u235) AS weight_u235, h.description, "
                  "COALESCE(NULLIF(h.mba, ''), b.mba) AS mba, h.report_no, COALESCE(NULLIF(h.kmp, ''), b.kmp) AS kmp, "
                  "h.changed_at FROM history h JOIN batches b ON h.batch_id = b.id "
                  "ORDER BY h.record_date ASC, h.id ASC");
    query.exec();
    return query;
}

QSqlQuery DatabaseManager::getICRData(const QString &mba, const QString &startDate, const QString &endDate) {
    QSqlQuery query(db);
    query.prepare("SELECT h.record_date, h.change_type, h.items_count, b.batch_number, "
                  "b.physical_form, b.element, h.increase_u, h.decrease_u, "
                  "COALESCE(h.weight_iso, b.weight_u235) AS weight_u235, h.description "
                  "FROM history h JOIN batches b ON h.batch_id = b.id "
                  "WHERE (:mba = '' OR COALESCE(NULLIF(h.mba, ''), b.mba) = :mba) "
                  "AND h.record_date >= :start AND h.record_date <= :end "
                  "ORDER BY h.record_date ASC, h.id ASC");
    query.bindValue(":mba", mba);
    query.bindValue(":start", startDate);
    query.bindValue(":end", endDate);
    query.exec();
    return query;
}

bool DatabaseManager::deleteInventoryChange(int id) {
    m_lastError.clear();
    if (!requireWrite("ICR")) return false;
    {
        const Submissions::Submission s = Submissions::csaSubmissionOf("ICD", id);
        if (s.id > 0 && s.inReview()) return refuse("ICR", lockReason(QString("ICD line #%1").arg(id), id, "ICD"));
        if (s.id > 0 && s.status == Submissions::Status::Sent)
            return refuse("ICR", QString("ICD line #%1 was reported to the IAEA in submission #%2%3. A reported line is "
                                         "not deleted: correct it (Save Changes), and the correction goes to the "
                                         "regulatory body with your next submission.")
                                     .arg(id).arg(s.id).arg(s.iaeaRef.isEmpty() ? QString() : " (IAEA ref. " + s.iaeaRef + ")"));
    }
    const Movements::Result check = Movements::checkIcdDeletion(id);
    if (!check.ok()) return refuse("ICR", check.errors.join(" "));
    db.transaction();
    QSqlQuery query(db);
    query.prepare("DELETE FROM history WHERE id = ?");
    query.addBindValue(id);
    if (!query.exec()) { db.rollback(); return false; }
    // Remove batches that no longer have any inventory change.
    QSqlQuery cleanup(db);
    cleanup.exec("DELETE FROM batches WHERE id NOT IN (SELECT DISTINCT batch_id FROM history)");
    syncDerivedFromIcr();
    db.commit();
    logAudit("DELETE", "ICR", QString("Inventory change #%1 (linked records updated)").arg(id));
    return true;
}

// ── Propagation from the ICR ──────────────────────────────────────────────

namespace {
struct IcrLine {
    int id = 0;
    QString date, code, element, batch, kmp, mba, reportNo;
    int items = 0;
    double inc = 0, dec = 0, iso = 0;
    double weight() const { return inc > 0 ? inc : dec; }
};

// Rows of 'table' generated from the ICR whose source key is not in 'keep'.
void deleteStaleDerived(QSqlDatabase &db, const QString &table, const QString &prefix, const QSet<QString> &keep) {
    QSqlQuery q(db);
    q.exec(QString("SELECT id, source FROM %1 WHERE source LIKE '%2%'").arg(table, prefix));
    QList<int> stale;
    while (q.next()) if (!keep.contains(q.value(1).toString())) stale << q.value(0).toInt();
    for (int id : stale) {
        QSqlQuery d(db);
        d.prepare(QString("DELETE FROM %1 WHERE id = ?").arg(table));
        d.addBindValue(id);
        d.exec();
    }
}

int findBySource(QSqlDatabase &db, const QString &table, const QString &source) {
    QSqlQuery f(db);
    f.prepare(QString("SELECT id FROM %1 WHERE source = ?").arg(table));
    f.addBindValue(source);
    if (f.exec() && f.next()) return f.value(0).toInt();
    return 0;
}
} // namespace

void DatabaseManager::syncDerivedFromIcr() {
    QList<IcrLine> lines;
    QSqlQuery q(db);
    q.exec("SELECT h.id, h.record_date, h.change_type, "
           "COALESCE(NULLIF(h.element_code, ''), substr(b.element, 1, 1)), b.batch_number, "
           "COALESCE(NULLIF(h.kmp, ''), b.kmp), COALESCE(NULLIF(h.mba, ''), b.mba), h.report_no, "
           "h.items_count, h.increase_u, h.decrease_u, COALESCE(h.weight_iso, 0) "
           "FROM history h JOIN batches b ON h.batch_id = b.id WHERE COALESCE(h.origin, '') = '' "
           "ORDER BY h.record_date, h.id");
    while (q.next()) {
        IcrLine l;
        l.id = q.value(0).toInt();
        l.date = q.value(1).toString();
        l.code = q.value(2).toString().left(2).toUpper();
        l.element = q.value(3).toString().left(1).toUpper();
        l.batch = q.value(4).toString();
        l.kmp = q.value(5).toString();
        l.mba = q.value(6).toString();
        l.reportNo = q.value(7).toString();
        l.items = q.value(8).toInt();
        l.inc = q.value(9).toDouble();
        l.dec = q.value(10).toDouble();
        l.iso = q.value(11).toDouble();
        lines << l;
    }

    // ── General Ledger: one line per ICR line ─────────────────────────────
    QSet<QString> keep;
    for (const IcrLine &l : lines) {
        const QString src = QString("ICR:%1").arg(l.id);
        keep.insert(src);
        const QString type = ledgerTypeForCode(l.code);
        const QString ref = l.reportNo.isEmpty() ? l.batch : QString("ICD %1 / %2").arg(l.reportNo, l.batch);
        const QString sig = ledgerSignature(l.date, ref, l.code, type, l.weight(), l.iso, l.items);
        const int existing = findBySource(db, "manual_ledger", src);
        QSqlQuery w(db);
        if (existing) {
            w.prepare("UPDATE manual_ledger SET date = ?, ref = ?, code = ?, type = ?, u_weight = ?, "
                      "u235_weight = ?, items = ?, signature = ? WHERE id = ?");
        } else {
            w.prepare("INSERT INTO manual_ledger (date, ref, code, type, u_weight, u235_weight, items, signature, source) "
                      "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)");
        }
        w.addBindValue(l.date); w.addBindValue(ref); w.addBindValue(l.code); w.addBindValue(type);
        w.addBindValue(l.weight()); w.addBindValue(l.iso); w.addBindValue(l.items); w.addBindValue(sig);
        w.addBindValue(existing ? QVariant(existing) : QVariant(src));
        w.exec();
    }
    deleteStaleDerived(db, "manual_ledger", "ICR:", keep);

    // ── Nuclear Loss Items: ICR lines with a loss code ────────────────────
    keep.clear();
    for (const IcrLine &l : lines) {
        if (!isLossCode(l.code)) continue;
        const QString src = QString("ICR:%1").arg(l.id);
        keep.insert(src);
        const bool pu = (l.element == "P");
        const int existing = findBySource(db, "nli_manual", src);
        QSqlQuery w(db);
        if (existing) {
            w.prepare("UPDATE nli_manual SET batch = ?, items = ?, code = ?, u_elem_code = ?, u_iso_code = ?, "
                      "u_weight = ?, u_iso_weight = ?, p_elem_code = ?, p_weight = ? WHERE id = ?");
        } else {
            w.prepare("INSERT INTO nli_manual (batch, items, code, u_elem_code, u_iso_code, u_weight, u_iso_weight, "
                      "p_elem_code, p_weight, source) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
        }
        w.addBindValue(l.batch); w.addBindValue(l.items); w.addBindValue(l.code);
        w.addBindValue(pu ? QString() : l.element);
        w.addBindValue(pu ? QString() : isotopeCodeFor(l.element));
        w.addBindValue(pu ? 0.0 : l.weight());
        w.addBindValue(pu ? 0.0 : l.iso);
        w.addBindValue(pu ? QStringLiteral("P") : QString());
        w.addBindValue(pu ? l.weight() : 0.0);
        w.addBindValue(existing ? QVariant(existing) : QVariant(src));
        w.exec();
    }
    deleteStaleDerived(db, "nli_manual", "ICR:", keep);

    // ── Physical Inventory Listing: one item per batch in stock ───────────
    // Stock per batch and MBA: a batch shipped between two MBAs of the facility
    // (SD at one, RD at the other) is listed where it is. The item in the
    // batch's own MBA keeps the key BATCH:<batch>; other MBAs add @<MBA>.
    struct Stock { double elem = 0, iso = 0; QString element, kmp, mba, batch; };
    QMap<QString, QString> homeMba;   // batch -> MBA of its first line
    for (const IcrLine &l : lines)
        if (!homeMba.contains(l.batch)) homeMba.insert(l.batch, l.mba.trimmed().toUpper());
    QMap<QString, Stock> stock;
    for (const IcrLine &l : lines) {
        const QString m = l.mba.trimmed().toUpper();
        const bool home = m.isEmpty() || m == homeMba.value(l.batch) || homeMba.value(l.batch).isEmpty();
        Stock &s = stock[home ? l.batch : l.batch + "@" + m];
        s.batch = l.batch;
        const double sign = l.inc > 0 ? 1.0 : -1.0;
        s.elem += l.inc - l.dec;
        s.iso += sign * l.iso;
        if (!l.element.isEmpty()) s.element = l.element;
        if (!l.kmp.isEmpty()) s.kmp = l.kmp;
        if (!l.mba.isEmpty()) s.mba = l.mba;
    }
    keep.clear();
    for (auto it = stock.cbegin(); it != stock.cend(); ++it) {
        const Stock &s = it.value();
        if (s.elem <= 1e-9) continue;   // batch no longer in stock
        const QString src = "BATCH:" + it.key();
        keep.insert(src);
        int existing = findBySource(db, "lii_manual", src);
        if (!existing) {
            // Adopt an item entered by hand for the same batch instead of duplicating it.
            QSqlQuery f(db);
            f.prepare("SELECT id FROM lii_manual WHERE batch = ? AND COALESCE(source, '') = '' LIMIT 1");
            f.addBindValue(s.batch);
            if (f.exec() && f.next()) existing = f.value(0).toInt();
        }
        const bool pu = (s.element == "P");
        QSqlQuery w(db);
        if (existing) {
            w.prepare("UPDATE lii_manual SET kmp = COALESCE(NULLIF(?, ''), kmp), mba = COALESCE(NULLIF(?, ''), mba), "
                      "batch = ?, element = ?, weight_elem = ?, weight_fissile = ?, weight_pu = ?, source = ? WHERE id = ?");
            w.addBindValue(s.kmp); w.addBindValue(s.mba); w.addBindValue(s.batch); w.addBindValue(s.element);
            w.addBindValue(pu ? 0.0 : s.elem); w.addBindValue(pu ? 0.0 : qMax(0.0, s.iso));
            w.addBindValue(pu ? s.elem : 0.0); w.addBindValue(src); w.addBindValue(existing);
        } else {
            w.prepare("INSERT INTO lii_manual (kmp, mba, position, batch, desc, element, weight_elem, weight_fissile, "
                      "weight_pu, burnup, cooling, source) VALUES (?, ?, '', ?, '', ?, ?, ?, ?, 0, 0, ?)");
            w.addBindValue(s.kmp); w.addBindValue(s.mba); w.addBindValue(s.batch); w.addBindValue(s.element);
            w.addBindValue(pu ? 0.0 : s.elem); w.addBindValue(pu ? 0.0 : qMax(0.0, s.iso));
            w.addBindValue(pu ? s.elem : 0.0); w.addBindValue(src);
        }
        w.exec();
    }
    deleteStaleDerived(db, "lii_manual", "BATCH:", keep);

    // ── Material Balance Report: totals per change code and element ───────
    QSettings settings;
    const QString mbrMba = settings.value("MBR/mba").toString().trimmed();
    // Default period: the current calendar year up to today (as shown by the MBR screen).
    const QString from = settings.value("MBR/periodFrom",
                                        QDate(QDate::currentDate().year(), 1, 1).toString("yyyy-MM-dd")).toString();
    const QString to = settings.value("MBR/periodTo", QDate::currentDate().toString("yyyy-MM-dd")).toString();
    const QString reportNo = settings.value("MBR/reportNo", "1").toString();
    struct Total { double weight = 0, fissile = 0; };
    QMap<QPair<QString, QString>, Total> totals;   // (code, element)
    for (const IcrLine &l : lines) {
        if (!from.isEmpty() && l.date < from) continue;
        if (!to.isEmpty() && l.date > to) continue;
        if (!mbrMba.isEmpty() && !l.mba.isEmpty() && l.mba != mbrMba) continue;
        Total &t = totals[qMakePair(l.code, l.element)];
        t.weight += l.weight();
        t.fissile += (l.element == "P") ? 0.0 : l.iso;
    }
    QSqlQuery clear(db);
    clear.exec("DELETE FROM mbr_entries WHERE source LIKE 'ICR:%'");
    for (auto it = totals.cbegin(); it != totals.cend(); ++it) {
        const QString code = it.key().first, element = it.key().second;
        const QString iso = isotopeCodeFor(element);
        const Total &t = it.value();
        QSqlQuery w(db);
        w.prepare("INSERT INTO mbr_entries (continuation, entry_name, element, weight, unit, fissile, isotope, "
                  "report_no, signature, source) VALUES ('', ?, ?, ?, 'G', ?, ?, ?, ?, ?)");
        w.addBindValue(code); w.addBindValue(element); w.addBindValue(t.weight); w.addBindValue(t.fissile);
        w.addBindValue(iso); w.addBindValue(reportNo);
        w.addBindValue(mbrSignature(QString(), code, element, t.weight, "G", t.fissile, iso, reportNo));
        w.addBindValue(QString("ICR:%1:%2").arg(code, element));
        w.exec();
    }

    // ── Batch status ──────────────────────────────────────────────────────
    QSqlQuery st(db);
    st.exec("UPDATE batches SET status = CASE WHEN "
            "(SELECT COALESCE(SUM(increase_u),0) - COALESCE(SUM(decrease_u),0) FROM history WHERE batch_id = batches.id) <= 0 "
            "THEN 'Closed' ELSE 'Active' END");
}

void DatabaseManager::setMbrPeriod(const QString &mba, const QDate &from, const QDate &to, const QString &reportNo) {
    QSettings s;
    const QString f = from.toString("yyyy-MM-dd"), t = to.toString("yyyy-MM-dd");
    if (s.value("MBR/mba").toString() == mba && s.value("MBR/periodFrom").toString() == f &&
        s.value("MBR/periodTo").toString() == t && s.value("MBR/reportNo", "1").toString() == reportNo)
        return;
    // The period is part of the MBR; only users who may change CSA records set it.
    if (!Session::instance().canWriteAgreement(Agreements::CSA)) return;
    s.setValue("MBR/mba", mba);
    s.setValue("MBR/periodFrom", f);
    s.setValue("MBR/periodTo", t);
    s.setValue("MBR/reportNo", reportNo);
    db.transaction();
    syncDerivedFromIcr();
    db.commit();
}

// =========================================================
// GENERAL LEDGER
// =========================================================

QString DatabaseManager::ledgerSignature(const QString &date, const QString &ref, const QString &code,
                                         const QString &type, double u, double u235, int items) {
    const QString raw = QString("%1|%2|%3|%4|%5|%6|%7")
        .arg(date, ref, code, type)
        .arg(u, 0, 'f', 4)
        .arg(u235, 0, 'f', 4)
        .arg(items);
    return QString::fromLatin1(QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Sha256).toHex());
}

bool DatabaseManager::refuseDerived(const QString &table, int id, const QString &module) {
    const QString src = derivedSource(table, id);
    if (src.isEmpty()) return false;
    qWarning() << module << "row" << id << "is generated from the ICR and cannot be changed directly";
    return true;
}

bool DatabaseManager::addManualLedgerEntry(const QMap<QString, QVariant> &data) {
    if (!requireWrite("General Ledger")) return false;

    const QString sig = ledgerSignature(data["date"].toString(), data["ref"].toString(),
                                        data["code"].toString(), data["type"].toString(),
                                        data["u_weight"].toDouble(), data["u235_weight"].toDouble(),
                                        data["items"].toInt());
    QSqlQuery query(db);
    query.prepare("INSERT INTO manual_ledger (date, ref, code, type, u_weight, u235_weight, items, signature, source) "
                  "VALUES (:d, :r, :c, :t, :u, :u235, :i, :sig, '')");
    query.bindValue(":d", data["date"]);
    query.bindValue(":r", data["ref"]);
    query.bindValue(":c", data["code"]);
    query.bindValue(":t", data["type"]);
    query.bindValue(":u", data["u_weight"]);
    query.bindValue(":u235", data["u235_weight"]);
    query.bindValue(":i", data["items"]);
    query.bindValue(":sig", sig);
    if (!query.exec()) return false;
    logAudit("CREATE", "General Ledger", QString("%1 %2 ref %3").arg(data["type"].toString(),
             data["code"].toString(), data["ref"].toString()));
    return true;
}

bool DatabaseManager::updateManualLedgerEntry(int id, const QMap<QString, QVariant> &data) {
    if (!requireWrite("General Ledger")) return false;
    if (refuseDerived("manual_ledger", id, "General Ledger")) return false;
    const QString sig = ledgerSignature(data["date"].toString(), data["ref"].toString(),
                                        data["code"].toString(), data["type"].toString(),
                                        data["u_weight"].toDouble(), data["u235_weight"].toDouble(),
                                        data["items"].toInt());
    QSqlQuery q(db);
    q.prepare("UPDATE manual_ledger SET date = ?, ref = ?, code = ?, type = ?, u_weight = ?, u235_weight = ?, "
              "items = ?, signature = ? WHERE id = ?");
    q.addBindValue(data["date"]); q.addBindValue(data["ref"]); q.addBindValue(data["code"]);
    q.addBindValue(data["type"]); q.addBindValue(data["u_weight"]); q.addBindValue(data["u235_weight"]);
    q.addBindValue(data["items"]); q.addBindValue(sig); q.addBindValue(id);
    if (!q.exec()) return false;
    logAudit("UPDATE", "General Ledger", QString("Ledger entry #%1").arg(id));
    return true;
}

QSqlQuery DatabaseManager::getManualLedgerEntries() {
    return QSqlQuery("SELECT * FROM manual_ledger ORDER BY date ASC, id ASC", db);
}

bool DatabaseManager::deleteManualLedgerEntry(int id) {
    if (!requireWrite("General Ledger")) return false;
    if (refuseDerived("manual_ledger", id, "General Ledger")) return false;
    QSqlQuery query(db);
    query.prepare("DELETE FROM manual_ledger WHERE id = ?");
    query.addBindValue(id);
    if (!query.exec()) return false;
    logAudit("DELETE", "General Ledger", QString("Ledger entry #%1").arg(id));
    return true;
}

QSqlQuery DatabaseManager::getGeneralLedgerData(const QString &mba, const QString &elementFilter) {
    QSqlQuery query(db);
    QString sql = "SELECT h.record_date, b.batch_number, h.change_type, h.element_code, "
                  "h.items_count, h.increase_u, h.decrease_u, "
                  "b.weight_u, b.weight_u235 "
                  "FROM history h "
                  "JOIN batches b ON h.batch_id = b.id "
                  "WHERE b.mba = :mba ";

    if (elementFilter == "Depleted Uranium") sql += "AND b.element LIKE 'D%' ";
    else if (elementFilter == "Natural Uranium") sql += "AND b.element LIKE 'N%' ";
    else if (elementFilter == "Enriched Uranium") sql += "AND b.element LIKE 'E%' ";
    else if (elementFilter == "Plutonium") sql += "AND b.element LIKE 'P%' ";
    else if (elementFilter == "Thorium") sql += "AND b.element LIKE 'T%' ";

    sql += "ORDER BY h.record_date ASC, h.id ASC";

    query.prepare(sql);
    query.bindValue(":mba", mba);
    query.exec();
    return query;
}

// =========================================================
// LIST OF INVENTORY ITEMS
// =========================================================

QSqlQuery DatabaseManager::getLIIData(const QString &mba, const QString &date) {
    Q_UNUSED(date);
    QSqlQuery query(db);
    query.prepare("SELECT kmp, building, room, batch_number, physical_form, chemical_form, "
                  "weight_u, weight_u235, weight_pu, weight_th "
                  "FROM batches "
                  "WHERE mba = ? AND status = 'Active' "
                  "ORDER BY kmp, batch_number");
    query.addBindValue(mba);
    query.exec();
    return query;
}

bool DatabaseManager::addLIIEntry(const QMap<QString, QVariant> &data) {
    if (!requireWrite("LII")) return false;
    QSqlQuery query(db);
    query.prepare("INSERT INTO lii_manual (kmp, position, batch, desc, element, weight_elem, weight_fissile, weight_pu, burnup, cooling, source, mba) "
                  "VALUES (:k, :p, :b, :d, :e, :we, :wf, :wp, :bu, :co, '', :m)");
    query.bindValue(":m", data.value("mba").toString().trimmed());
    query.bindValue(":k", data["kmp"]);
    query.bindValue(":p", data["position"]);
    query.bindValue(":b", data["batch"]);
    query.bindValue(":d", data["desc"]);
    query.bindValue(":e", data.value("element", "E"));
    query.bindValue(":we", data["weight_elem"]);
    query.bindValue(":wf", data["weight_fissile"]);
    query.bindValue(":wp", data["weight_pu"]);
    query.bindValue(":bu", data["burnup"]);
    query.bindValue(":co", data.value("cooling", 0.0));
    if (!query.exec()) return false;
    logAudit("CREATE", "LII", QString("Item %1 at %2").arg(data["batch"].toString(), data["kmp"].toString()));
    return true;
}

bool DatabaseManager::updateLIIEntry(int id, const QMap<QString, QVariant> &data) {
    m_lastError.clear();
    if (!requireWrite("LII")) return false;
    if (Submissions::csaLineLocked("PIL", id)) return refuse("LII", lockReason(QString("PIL item #%1").arg(id), id, "PIL"));
    QSqlQuery q(db);
    if (!derivedSource("lii_manual", id).isEmpty()) {
        // Quantities and KMP of an item generated from the ICR follow the ICR;
        // position, material code and burnup are entered here.
        q.prepare("UPDATE lii_manual SET position = ?, desc = ?, burnup = ?, cooling = ? WHERE id = ?");
        q.addBindValue(data["position"]); q.addBindValue(data["desc"]);
        q.addBindValue(data["burnup"]); q.addBindValue(data.value("cooling", 0.0)); q.addBindValue(id);
    } else {
        q.prepare("UPDATE lii_manual SET kmp = ?, position = ?, batch = ?, desc = ?, element = ?, weight_elem = ?, "
                  "weight_fissile = ?, weight_pu = ?, burnup = ?, cooling = ?, "
                  "mba = COALESCE(NULLIF(?, ''), mba) WHERE id = ?");
        q.addBindValue(data["kmp"]); q.addBindValue(data["position"]); q.addBindValue(data["batch"]);
        q.addBindValue(data["desc"]); q.addBindValue(data.value("element", "E")); q.addBindValue(data["weight_elem"]);
        q.addBindValue(data["weight_fissile"]); q.addBindValue(data["weight_pu"]); q.addBindValue(data["burnup"]);
        q.addBindValue(data.value("cooling", 0.0)); q.addBindValue(data.value("mba").toString().trimmed());
        q.addBindValue(id);
    }
    if (!q.exec()) return false;
    logAudit("UPDATE", "LII", QString("Inventory item #%1").arg(id));
    return true;
}

QSqlQuery DatabaseManager::getLIIEntries() {
    return QSqlQuery("SELECT * FROM lii_manual ORDER BY kmp ASC, batch ASC, id ASC", db);
}

bool DatabaseManager::deleteLIIEntry(int id) {
    m_lastError.clear();
    if (!requireWrite("LII")) return false;
    if (Submissions::csaLineLocked("PIL", id)) return refuse("LII", lockReason(QString("PIL item #%1").arg(id), id, "PIL"));
    if (refuseDerived("lii_manual", id, "LII")) return false;
    QSqlQuery query(db);
    query.prepare("DELETE FROM lii_manual WHERE id = ?");
    query.addBindValue(id);
    if (!query.exec()) return false;
    logAudit("DELETE", "LII", QString("Inventory item #%1").arg(id));
    return true;
}

// =========================================================
// NUCLEAR LOSS ITEMS
// =========================================================

static void bindNli(QSqlQuery &q, const QMap<QString, QVariant> &data) {
    q.addBindValue(data["batch"]);
    q.addBindValue(data["items"]);
    q.addBindValue(data["code"]);
    q.addBindValue(data["u_elem_code"]);
    q.addBindValue(data["u_iso_code"]);
    q.addBindValue(data["u_weight"]);
    q.addBindValue(data["u_iso_weight"]);
    q.addBindValue(data["p_elem_code"]);
    q.addBindValue(data["p_weight"]);
}

bool DatabaseManager::addNLIEntry(const QMap<QString, QVariant> &data) {
    if (!requireWrite("NLI")) return false;
    QSqlQuery query(db);
    query.prepare("INSERT INTO nli_manual (batch, items, code, u_elem_code, u_iso_code, u_weight, u_iso_weight, "
                  "p_elem_code, p_weight, source) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, '')");
    bindNli(query, data);
    if (!query.exec()) return false;
    logAudit("CREATE", "NLI", QString("%1 loss, batch %2").arg(data["code"].toString(), data["batch"].toString()));
    return true;
}

bool DatabaseManager::updateNLIEntry(int id, const QMap<QString, QVariant> &data) {
    if (!requireWrite("NLI")) return false;
    if (refuseDerived("nli_manual", id, "NLI")) return false;
    QSqlQuery q(db);
    q.prepare("UPDATE nli_manual SET batch = ?, items = ?, code = ?, u_elem_code = ?, u_iso_code = ?, "
              "u_weight = ?, u_iso_weight = ?, p_elem_code = ?, p_weight = ? WHERE id = ?");
    bindNli(q, data);
    q.addBindValue(id);
    if (!q.exec()) return false;
    logAudit("UPDATE", "NLI", QString("Loss entry #%1").arg(id));
    return true;
}

QSqlQuery DatabaseManager::getNLIEntries() {
    return QSqlQuery("SELECT * FROM nli_manual ORDER BY id ASC", db);
}

bool DatabaseManager::deleteNLIEntry(int id) {
    if (!requireWrite("NLI")) return false;
    if (refuseDerived("nli_manual", id, "NLI")) return false;
    QSqlQuery query(db);
    query.prepare("DELETE FROM nli_manual WHERE id = ?");
    query.addBindValue(id);
    if (!query.exec()) return false;
    logAudit("DELETE", "NLI", QString("Loss entry #%1").arg(id));
    return true;
}

// =========================================================
// MATERIAL BALANCE REPORT
// =========================================================

QString DatabaseManager::mbrSignature(const QString &cont, const QString &name, const QString &elem,
                                      double weight, const QString &unit, double fissile,
                                      const QString &isotope, const QString &reportNo) {
    const QString raw = QString("%1|%2|%3|%4|%5|%6|%7|%8")
        .arg(cont, name, elem)
        .arg(weight, 0, 'f', 4)
        .arg(unit)
        .arg(fissile, 0, 'f', 4)
        .arg(isotope, reportNo);
    return QString::fromLatin1(QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Sha256).toHex());
}

static QString mbrSig(const QMap<QString, QVariant> &data) {
    return DatabaseManager::mbrSignature(data["continuation"].toString(), data["entry_name"].toString(),
                                         data["element"].toString(), data["weight"].toDouble(),
                                         data["unit"].toString(), data["fissile"].toDouble(),
                                         data["isotope"].toString(), data["report_no"].toString());
}

bool DatabaseManager::addMBREntry(const QMap<QString, QVariant> &data) {
    if (!requireWrite("MBR")) return false;
    QSqlQuery query(db);
    query.prepare("INSERT INTO mbr_entries (continuation, entry_name, element, weight, unit, fissile, isotope, report_no, signature, source, "
                  "mba, period_from, period_to) "
                  "VALUES (:cont, :name, :elem, :wt, :unit, :fis, :iso, :rep, :sig, '', :mba, :pf, :pt)");
    {
        // The entry belongs to the MBA and period of the MBR header.
        QSettings st;
        query.bindValue(":mba", data.value("mba", st.value("MBR/mba")).toString().trimmed());
        query.bindValue(":pf", data.value("period_from", st.value("MBR/periodFrom")).toString());
        query.bindValue(":pt", data.value("period_to", st.value("MBR/periodTo")).toString());
    }
    query.bindValue(":cont", data["continuation"]);
    query.bindValue(":name", data["entry_name"]);
    query.bindValue(":elem", data["element"]);
    query.bindValue(":wt", data["weight"]);
    query.bindValue(":unit", data["unit"]);
    query.bindValue(":fis", data["fissile"]);
    query.bindValue(":iso", data["isotope"]);
    query.bindValue(":rep", data["report_no"]);
    query.bindValue(":sig", mbrSig(data));
    if (!query.exec()) return false;
    logAudit("CREATE", "MBR", QString("%1 %2 %3 %4").arg(data["entry_name"].toString(), data["element"].toString())
             .arg(data["weight"].toDouble(), 0, 'f', 2).arg(data["unit"].toString()));
    return true;
}

bool DatabaseManager::updateMBREntry(int id, const QMap<QString, QVariant> &data) {
    m_lastError.clear();
    if (!requireWrite("MBR")) return false;
    if (Submissions::csaLineLocked("MBR", id)) return refuse("MBR", lockReason(QString("MBR entry #%1").arg(id), id, "MBR"));
    if (refuseDerived("mbr_entries", id, "MBR")) return false;
    QSqlQuery q(db);
    q.prepare("UPDATE mbr_entries SET continuation = ?, entry_name = ?, element = ?, weight = ?, unit = ?, "
              "fissile = ?, isotope = ?, report_no = ?, signature = ?, mba = ?, period_from = ?, period_to = ? WHERE id = ?");
    q.addBindValue(data["continuation"]); q.addBindValue(data["entry_name"]); q.addBindValue(data["element"]);
    q.addBindValue(data["weight"]); q.addBindValue(data["unit"]); q.addBindValue(data["fissile"]);
    q.addBindValue(data["isotope"]); q.addBindValue(data["report_no"]); q.addBindValue(mbrSig(data));
    {
        QSettings st;
        q.addBindValue(data.value("mba", st.value("MBR/mba")).toString().trimmed());
        q.addBindValue(data.value("period_from", st.value("MBR/periodFrom")).toString());
        q.addBindValue(data.value("period_to", st.value("MBR/periodTo")).toString());
    }
    q.addBindValue(id);
    if (!q.exec()) return false;
    logAudit("UPDATE", "MBR", QString("MBR entry #%1").arg(id));
    return true;
}

QSqlQuery DatabaseManager::getMBREntries(int limit) {
    // Reporting order: PB, increases, decreases, adjustments, PE, MF.
    static const QString order =
        "CASE WHEN entry_name = 'PB' THEN 0 "
        "WHEN entry_name IN ('RD','RF','RS','RN','NP','GA','DU','DQ') THEN 1 "
        "WHEN entry_name IN ('SD','SF','SN','LN','LD','LA','LE','EU','EQ','TU','TW') THEN 2 "
        "WHEN entry_name = 'BA' THEN 3 WHEN entry_name = 'PE' THEN 4 WHEN entry_name = 'MF' THEN 5 ELSE 6 END";
    QString sql = QString("SELECT * FROM mbr_entries ORDER BY %1, element, id").arg(order);
    if (limit > 0)
        sql = QString("SELECT * FROM (SELECT * FROM mbr_entries ORDER BY id DESC LIMIT %1) ORDER BY %2, element, id")
              .arg(limit).arg(order);
    return QSqlQuery(sql, db);
}

bool DatabaseManager::deleteMBREntry(int id) {
    m_lastError.clear();
    if (!requireWrite("MBR")) return false;
    if (Submissions::csaLineLocked("MBR", id)) return refuse("MBR", lockReason(QString("MBR entry #%1").arg(id), id, "MBR"));
    if (refuseDerived("mbr_entries", id, "MBR")) return false;
    QSqlQuery query(db);
    query.prepare("DELETE FROM mbr_entries WHERE id = ?");
    query.addBindValue(id);
    if (!query.exec()) return false;
    logAudit("DELETE", "MBR", QString("MBR entry #%1").arg(id));
    return true;
}

// =========================================================
// BACKUP & RESTORE (Admin only)
// =========================================================

QString DatabaseManager::backupDirectory() const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/AIR_Backups";
    QDir().mkpath(dir);
    return dir;
}

bool DatabaseManager::createBackup(const QString &title, const QString &description) {
    if (!requireAdmin("Backup")) return false;

    const QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
    const QString filename = QString("backup_%1.db").arg(timestamp);
    const QString destPath = backupDirectory() + "/" + filename;

    // Record the backup (and its audit entry) first so the snapshot contains them.
    logAudit("BACKUP", "Backup", QString("%1 (%2)").arg(title, filename));
    QSqlQuery metaQ(db);
    metaQ.prepare("INSERT INTO backups (title, description, filename, created_date, created_by) "
                  "VALUES (:t, :d, :f, :date, :by)");
    metaQ.bindValue(":t", title);
    metaQ.bindValue(":d", description);
    metaQ.bindValue(":f", filename);
    metaQ.bindValue(":date", QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
    metaQ.bindValue(":by", Session::instance().username());
    if (!metaQ.exec()) return false;
    const QVariant metaId = metaQ.lastInsertId();

    QSqlQuery q(db);
    q.prepare("VACUUM INTO ?");
    q.addBindValue(destPath);
    if (!q.exec()) {
        qCritical() << "Backup failed (VACUUM):" << q.lastError().text();
        QSqlQuery undo(db);
        undo.prepare("DELETE FROM backups WHERE id = ?");
        undo.addBindValue(metaId);
        undo.exec();
        return false;
    }
    return true;
}

bool DatabaseManager::restoreBackup(int backupId) {
    if (!requireAdmin("Backup")) return false;

    QSqlQuery q(db);
    q.prepare("SELECT filename, title FROM backups WHERE id = ?");
    q.addBindValue(backupId);
    if (!q.exec() || !q.next()) return false;

    const QString filename = q.value(0).toString();
    const QString title = q.value(1).toString();
    const QString backupPath = backupDirectory() + "/" + filename;
    const QString currentDb = db.databaseName();
    if (!QFile::exists(backupPath)) return false;

    logAudit("RESTORE", "Backup", QString("Restoring %1 (%2)").arg(title, filename));
    db.close();

    QFile::remove(currentDb + ".old");
    QFile::rename(currentDb, currentDb + ".old");

    if (QFile::copy(backupPath, currentDb)) {
        QFile::setPermissions(currentDb, QFile::ReadOwner | QFile::WriteOwner);
        db.open();
        initTables();
        logAudit("RESTORE", "Backup", QString("Database restored from %1").arg(filename));
        return true;
    }
    QFile::rename(currentDb + ".old", currentDb);
    db.open();
    return false;
}

QSqlQuery DatabaseManager::getBackups() {
    return QSqlQuery("SELECT * FROM backups ORDER BY created_date DESC", db);
}

bool DatabaseManager::deleteBackup(int backupId) {
    if (!requireAdmin("Backup")) return false;

    QSqlQuery q(db);
    q.prepare("SELECT filename FROM backups WHERE id = ?");
    q.addBindValue(backupId);
    if (q.exec() && q.next())
        QFile::remove(backupDirectory() + "/" + q.value(0).toString());

    QSqlQuery del(db);
    del.prepare("DELETE FROM backups WHERE id = ?");
    del.addBindValue(backupId);
    if (!del.exec()) return false;
    logAudit("DELETE", "Backup", QString("Backup #%1").arg(backupId));
    return true;
}
