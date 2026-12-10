#include "DatabaseManager.h"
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
#include <QDebug>
#include <QSqlError>
#include <QSqlRecord>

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
}

// =========================================================
// ACCESS CONTROL
// =========================================================

bool DatabaseManager::requireWrite(const QString &module) {
    if (Session::instance().canWrite()) return true;
    logAudit("ACCESS DENIED", module, "Write attempted by a read-only account");
    qWarning() << "RBAC: write blocked for" << Session::instance().username() << "on" << module;
    return false;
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
    if (!requireWrite(module)) return -1;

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
    if (!requireWrite(r.module)) return false;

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
    sel.prepare("SELECT module FROM sg_records WHERE id = ?");
    sel.addBindValue(id);
    if (!sel.exec() || !sel.next()) return false;
    const QString module = sel.value(0).toString();
    if (!requireWrite(module)) return false;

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

int DatabaseManager::countTamperedRecords() {
    int tampered = 0;
    for (const SafeguardsRecord &r : getRecords(QString()))
        if (!r.intact) ++tampered;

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
// =========================================================

bool DatabaseManager::isIncreaseCode(const QString &code) {
    static const QStringList inc = {"RD", "RF", "RS", "RN", "NP", "DU", "DQ", "GA"};
    return inc.contains(code.left(2).toUpper());
}

bool DatabaseManager::isDecreaseCode(const QString &code) {
    static const QStringList dec = {"SD", "SF", "SN", "LN", "LD", "LA", "LE", "EU", "EQ", "TU", "TW"};
    return dec.contains(code.left(2).toUpper());
}

bool DatabaseManager::registerInventoryChange(const QMap<QString, QVariant> &data) {
    if (!requireWrite("ICR")) return false;

    const QString code = data["change_code"].toString().left(2).toUpper();
    const bool decrease = isDecreaseCode(code);
    const double weight = data["weight_u"].toDouble();
    const double iso = data["weight_u235"].toDouble();

    db.transaction();

    // Re-use the batch if it already exists (a batch can have many changes).
    int batchId = -1;
    QSqlQuery find(db);
    find.prepare("SELECT id FROM batches WHERE batch_number = ?");
    find.addBindValue(data["batch_number"]);
    if (find.exec() && find.next()) {
        batchId = find.value(0).toInt();
    } else {
        QSqlQuery ins(db);
        ins.prepare("INSERT INTO batches (batch_number, mba, kmp, building, room, "
                    "physical_form, chemical_form, element, weight_u, weight_u235, "
                    "unit, manufacturer, insertion_date, status) "
                    "VALUES (:bn, :mba, :kmp, :bldg, :room, :pf, :cf, :el, "
                    ":wu, :wu235, :unit, :mfg, :date, 'Active')");
        ins.bindValue(":bn", data["batch_number"]);
        ins.bindValue(":mba", decrease ? data["from_mba"] : data["to_mba"]);
        ins.bindValue(":kmp", data["kmp"]);
        ins.bindValue(":bldg", data["building"]);
        ins.bindValue(":room", data["room"]);
        ins.bindValue(":pf", data["physical_form"]);
        ins.bindValue(":cf", data["chemical_form"]);
        ins.bindValue(":el", data["element"]);
        ins.bindValue(":wu", weight);
        ins.bindValue(":wu235", iso);
        ins.bindValue(":unit", data["unit"]);
        ins.bindValue(":mfg", data["manufacturer"]);
        ins.bindValue(":date", data["date"]);
        if (!ins.exec()) { db.rollback(); return false; }
        batchId = ins.lastInsertId().toInt();
    }

    QSqlQuery h(db);
    h.prepare("INSERT INTO history (batch_id, change_type, element_code, items_count, increase_u, decrease_u, "
              "weight_iso, record_date, description, recorded_by) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    h.addBindValue(batchId);
    h.addBindValue(code);
    h.addBindValue(data["element"].toString().left(1));
    h.addBindValue(data["count"]);
    h.addBindValue(decrease ? 0.0 : weight);
    h.addBindValue(decrease ? weight : 0.0);
    h.addBindValue(iso);
    h.addBindValue(data["date"]);
    h.addBindValue(decrease ? "To " + data["to_mba"].toString() : "From " + data["from_mba"].toString());
    h.addBindValue(Session::instance().username());
    if (!h.exec()) { db.rollback(); return false; }

    if (decrease) {
        QSqlQuery st(db);
        st.prepare("UPDATE batches SET status = CASE WHEN "
                   "(SELECT COALESCE(SUM(increase_u),0) - COALESCE(SUM(decrease_u),0) FROM history WHERE batch_id = ?) <= 0 "
                   "THEN 'Closed' ELSE 'Active' END WHERE id = ?");
        st.addBindValue(batchId);
        st.addBindValue(batchId);
        st.exec();
    }

    db.commit();
    logAudit("CREATE", "ICR", QString("%1 %2 batch %3, %4 g")
             .arg(code, decrease ? "decrease" : "increase", data["batch_number"].toString())
             .arg(weight, 0, 'f', 2));
    return true;
}

QSqlQuery DatabaseManager::getInventoryChanges() {
    QSqlQuery query(db);
    query.prepare("SELECT h.id, h.record_date, h.change_type, b.batch_number, h.items_count, "
                  "b.element, b.physical_form, h.increase_u, h.decrease_u, "
                  "COALESCE(h.weight_iso, b.weight_u235) AS weight_u235, h.description "
                  "FROM history h JOIN batches b ON h.batch_id = b.id "
                  "ORDER BY h.id ASC");
    query.exec();
    return query;
}

QSqlQuery DatabaseManager::getICRData(const QString &mba, const QString &startDate, const QString &endDate) {
    QSqlQuery query(db);
    query.prepare("SELECT h.record_date, h.change_type, h.items_count, b.batch_number, "
                  "b.physical_form, b.element, h.increase_u, h.decrease_u, "
                  "COALESCE(h.weight_iso, b.weight_u235) AS weight_u235, h.description "
                  "FROM history h JOIN batches b ON h.batch_id = b.id "
                  "WHERE (:mba = '' OR b.mba = :mba) "
                  "AND h.record_date >= :start AND h.record_date <= :end "
                  "ORDER BY h.id ASC");
    query.bindValue(":mba", mba);
    query.bindValue(":start", startDate);
    query.bindValue(":end", endDate);
    query.exec();
    return query;
}

bool DatabaseManager::deleteInventoryChange(int id) {
    if (!requireWrite("ICR")) return false;
    QSqlQuery query(db);
    query.prepare("DELETE FROM history WHERE id = ?");
    query.addBindValue(id);
    if (!query.exec()) return false;
    // Remove batches that no longer have any inventory change.
    QSqlQuery cleanup(db);
    cleanup.exec("DELETE FROM batches WHERE id NOT IN (SELECT DISTINCT batch_id FROM history)");
    logAudit("DELETE", "ICR", QString("Inventory change #%1").arg(id));
    return true;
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

bool DatabaseManager::addManualLedgerEntry(const QMap<QString, QVariant> &data) {
    if (!requireWrite("General Ledger")) return false;

    const QString sig = ledgerSignature(data["date"].toString(), data["ref"].toString(),
                                        data["code"].toString(), data["type"].toString(),
                                        data["u_weight"].toDouble(), data["u235_weight"].toDouble(),
                                        data["items"].toInt());
    QSqlQuery query(db);
    query.prepare("INSERT INTO manual_ledger (date, ref, code, type, u_weight, u235_weight, items, signature) "
                  "VALUES (:d, :r, :c, :t, :u, :u235, :i, :sig)");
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

QSqlQuery DatabaseManager::getManualLedgerEntries() {
    return QSqlQuery("SELECT * FROM manual_ledger ORDER BY id ASC", db);
}

bool DatabaseManager::deleteManualLedgerEntry(int id) {
    if (!requireWrite("General Ledger")) return false;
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
    query.prepare("INSERT INTO lii_manual (kmp, position, batch, desc, element, weight_elem, weight_fissile, weight_pu, burnup, cooling) "
                  "VALUES (:k, :p, :b, :d, :e, :we, :wf, :wp, :bu, :co)");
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

QSqlQuery DatabaseManager::getLIIEntries() {
    return QSqlQuery("SELECT * FROM lii_manual ORDER BY id ASC", db);
}

bool DatabaseManager::deleteLIIEntry(int id) {
    if (!requireWrite("LII")) return false;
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

bool DatabaseManager::addNLIEntry(const QMap<QString, QVariant> &data) {
    if (!requireWrite("NLI")) return false;
    QSqlQuery query(db);
    query.prepare("INSERT INTO nli_manual (batch, items, code, "
                  "u_elem_code, u_iso_code, u_weight, u_iso_weight, "
                  "p_elem_code, p_weight) "
                  "VALUES (:b, :i, :c, :ue, :ui, :uw, :uiw, :pe, :pw)");
    query.bindValue(":b", data["batch"]);
    query.bindValue(":i", data["items"]);
    query.bindValue(":c", data["code"]);
    query.bindValue(":ue", data["u_elem_code"]);
    query.bindValue(":ui", data["u_iso_code"]);
    query.bindValue(":uw", data["u_weight"]);
    query.bindValue(":uiw", data["u_iso_weight"]);
    query.bindValue(":pe", data["p_elem_code"]);
    query.bindValue(":pw", data["p_weight"]);
    if (!query.exec()) return false;
    logAudit("CREATE", "NLI", QString("%1 loss, batch %2").arg(data["code"].toString(), data["batch"].toString()));
    return true;
}

QSqlQuery DatabaseManager::getNLIEntries() {
    return QSqlQuery("SELECT * FROM nli_manual ORDER BY id ASC", db);
}

bool DatabaseManager::deleteNLIEntry(int id) {
    if (!requireWrite("NLI")) return false;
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

bool DatabaseManager::addMBREntry(const QMap<QString, QVariant> &data) {
    if (!requireWrite("MBR")) return false;

    const QString sig = mbrSignature(data["continuation"].toString(), data["entry_name"].toString(),
                                     data["element"].toString(), data["weight"].toDouble(),
                                     data["unit"].toString(), data["fissile"].toDouble(),
                                     data["isotope"].toString(), data["report_no"].toString());
    QSqlQuery query(db);
    query.prepare("INSERT INTO mbr_entries (continuation, entry_name, element, weight, unit, fissile, isotope, report_no, signature) "
                  "VALUES (:cont, :name, :elem, :wt, :unit, :fis, :iso, :rep, :sig)");
    query.bindValue(":cont", data["continuation"]);
    query.bindValue(":name", data["entry_name"]);
    query.bindValue(":elem", data["element"]);
    query.bindValue(":wt", data["weight"]);
    query.bindValue(":unit", data["unit"]);
    query.bindValue(":fis", data["fissile"]);
    query.bindValue(":iso", data["isotope"]);
    query.bindValue(":rep", data["report_no"]);
    query.bindValue(":sig", sig);
    if (!query.exec()) return false;
    logAudit("CREATE", "MBR", QString("%1 %2 %3 %4").arg(data["entry_name"].toString(), data["element"].toString())
             .arg(data["weight"].toDouble(), 0, 'f', 2).arg(data["unit"].toString()));
    return true;
}

QSqlQuery DatabaseManager::getMBREntries(int limit) {
    QString sql = "SELECT * FROM mbr_entries ORDER BY id ASC";
    if (limit > 0)
        sql = QString("SELECT * FROM (SELECT * FROM mbr_entries ORDER BY id DESC LIMIT %1) ORDER BY id ASC").arg(limit);
    return QSqlQuery(sql, db);
}

bool DatabaseManager::deleteMBREntry(int id) {
    if (!requireWrite("MBR")) return false;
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
