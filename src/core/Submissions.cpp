#include "Submissions.h"
#include "Session.h"
#include "../db/DatabaseManager.h"
#include "../modules/ModuleSpec.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <QDateTime>
#include <QSettings>
#include <QUuid>
#include <QFile>
#include <QSet>
#include <QDebug>
#include <functional>

namespace Submissions {

namespace {

QSqlDatabase db() { return QSqlDatabase::database(); }

QString now() { return QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"); }

void ensureTable() {
    static bool done = false;
    if (done && db().tables().contains("submissions")) return;
    QSqlQuery q(db());
    q.exec("CREATE TABLE IF NOT EXISTS submissions ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT, uid TEXT UNIQUE, agreement TEXT, module TEXT, title TEXT, "
           "facility TEXT, mba TEXT, period_from TEXT, period_to TEXT, status TEXT, "
           "operator_comment TEXT, regulator_comment TEXT, submitted_by TEXT, submitted_at TEXT, "
           "reviewed_by TEXT, reviewed_at TEXT, sent_at TEXT, iaea_ref TEXT, origin TEXT, installation TEXT, "
           "items TEXT, signature TEXT)");
    done = true;
}

QJsonArray itemsToJson(const QList<Item> &items) {
    QJsonArray a;
    for (const Item &i : items) {
        QJsonObject o;
        o["record_id"] = i.recordId;
        o["kind"] = i.kind;
        o["payload"] = QJsonObject::fromVariantMap(i.payload);
        o["supplement"] = QJsonObject::fromVariantMap(i.supplement);
        o["issues"] = QJsonArray::fromStringList(i.issues);
        a.append(o);
    }
    return a;
}

QList<Item> itemsFromJson(const QJsonArray &a) {
    QList<Item> out;
    for (const QJsonValue &v : a) {
        const QJsonObject o = v.toObject();
        Item i;
        i.recordId = o["record_id"].toInt();
        i.kind = o["kind"].toString();
        i.payload = o["payload"].toObject().toVariantMap();
        i.supplement = o["supplement"].toObject().toVariantMap();
        for (const QJsonValue &s : o["issues"].toArray()) i.issues << s.toString();
        out << i;
    }
    return out;
}

QString itemsText(const QList<Item> &items) {
    return QString::fromUtf8(QJsonDocument(itemsToJson(items)).toJson(QJsonDocument::Compact));
}

QString signatureOf(const Submission &s, const QString &items) {
    const QString raw = QStringList{s.uid, s.agreement, s.module, s.facility, s.mba, s.periodFrom, s.periodTo,
                                    s.status, s.operatorComment, s.regulatorComment, s.submittedBy, s.submittedAt,
                                    s.reviewedBy, s.reviewedAt, s.sentAt, s.iaeaRef, s.origin, s.installation,
                                    items}.join('|');
    return QString::fromLatin1(QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Sha256).toHex());
}

Submission fromQuery(const QSqlQuery &q) {
    Submission s;
    s.id = q.value("id").toInt();
    s.uid = q.value("uid").toString();
    s.agreement = q.value("agreement").toString();
    s.module = q.value("module").toString();
    s.title = q.value("title").toString();
    s.facility = q.value("facility").toString();
    s.mba = q.value("mba").toString();
    s.periodFrom = q.value("period_from").toString();
    s.periodTo = q.value("period_to").toString();
    s.status = q.value("status").toString();
    s.operatorComment = q.value("operator_comment").toString();
    s.regulatorComment = q.value("regulator_comment").toString();
    s.submittedBy = q.value("submitted_by").toString();
    s.submittedAt = q.value("submitted_at").toString();
    s.reviewedBy = q.value("reviewed_by").toString();
    s.reviewedAt = q.value("reviewed_at").toString();
    s.sentAt = q.value("sent_at").toString();
    s.iaeaRef = q.value("iaea_ref").toString();
    s.origin = q.value("origin").toString();
    s.installation = q.value("installation").toString();
    const QString items = q.value("items").toString();
    s.items = itemsFromJson(QJsonDocument::fromJson(items.toUtf8()).array());
    s.intact = q.value("signature").toString() == signatureOf(s, items);
    return s;
}

// Writes a submission (insert when id is 0). Returns the id, or -1.
int store(Submission &s) {
    ensureTable();
    const QString items = itemsText(s.items);
    QSqlQuery q(db());
    if (s.id <= 0) {
        q.prepare("INSERT INTO submissions (uid, agreement, module, title, facility, mba, period_from, period_to, "
                  "status, operator_comment, regulator_comment, submitted_by, submitted_at, reviewed_by, reviewed_at, "
                  "sent_at, iaea_ref, origin, installation, items, signature) "
                  "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    } else {
        q.prepare("UPDATE submissions SET uid = ?, agreement = ?, module = ?, title = ?, facility = ?, mba = ?, "
                  "period_from = ?, period_to = ?, status = ?, operator_comment = ?, regulator_comment = ?, "
                  "submitted_by = ?, submitted_at = ?, reviewed_by = ?, reviewed_at = ?, sent_at = ?, iaea_ref = ?, "
                  "origin = ?, installation = ?, items = ?, signature = ? WHERE id = ?");
    }
    for (const QString &v : {s.uid, s.agreement, s.module, s.title, s.facility, s.mba, s.periodFrom, s.periodTo,
                             s.status, s.operatorComment, s.regulatorComment, s.submittedBy, s.submittedAt,
                             s.reviewedBy, s.reviewedAt, s.sentAt, s.iaeaRef, s.origin, s.installation, items})
        q.addBindValue(v);
    q.addBindValue(signatureOf(s, items));
    if (s.id > 0) q.addBindValue(s.id);
    if (!q.exec()) {
        qWarning() << "Submission write failed:" << q.lastError().text();
        return -1;
    }
    if (s.id <= 0) s.id = q.lastInsertId().toInt();
    return s.id;
}

Submission byUid(const QString &uid) {
    ensureTable();
    QSqlQuery q(db());
    q.prepare("SELECT * FROM submissions WHERE uid = ?");
    q.addBindValue(uid);
    if (q.exec() && q.next()) return fromQuery(q);
    return Submission();
}

QString str(const QVariantMap &p, const QString &k) { return p.value(k).toString().trimmed(); }

bool emptyValue(const QVariant &v, FieldType t) {
    if (t == FieldType::Decimal) return false;
    return v.toString().trimmed().isEmpty();
}

// Whether a record's MBA belongs to the submission's MBA (records naming no
// MBA of the facility count for its only MBA).
bool mbaMatches(const QString &record, const QString &mba) {
    const QString r = record.trimmed();
    if (mba.isEmpty() || r.compare(mba, Qt::CaseInsensitive) == 0) return true;
    return DatabaseManager::isExternalMba(r) && DatabaseManager::instance().registeredMBAs().size() <= 1;
}

bool denied(const QString &module, const QString &what) {
    DatabaseManager::instance().logAudit("ACCESS DENIED", "submissions", QString("%1 (%2)").arg(what, module));
    return false;
}

QByteArray exchangeKey() { return QSettings().value("Exchange/key").toString().toUtf8(); }

QString macOf(const QByteArray &body, const QByteArray &key) {
    if (key.isEmpty())
        return QString::fromLatin1(QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex());
    return QString::fromLatin1(QMessageAuthenticationCode::hash(body, key, QCryptographicHash::Sha256).toHex());
}

// Loads the ICD, PIL and MBR of an imported CSA submission into the
// regulator's accountancy tables, where the Code 10 ICR, PIR and MBR read
// them. Lines imported earlier for the same facility, MBA and period are
// replaced.
void loadCsaIntoTables(const Submission &s) {
    const QString tag = QString("IMPORT:%1:%2").arg(s.installation, s.mba);
    QSqlDatabase d = db();
    d.transaction();
    QSqlQuery del(d);
    del.prepare("DELETE FROM history WHERE origin = ? AND record_date BETWEEN ? AND ?");
    del.addBindValue(tag); del.addBindValue(s.periodFrom); del.addBindValue(s.periodTo);
    del.exec();
    del.prepare("DELETE FROM lii_manual WHERE source = ?");
    del.addBindValue(tag);
    del.exec();
    del.prepare("DELETE FROM mbr_entries WHERE source = ? AND COALESCE(period_from, '') = ?");
    del.addBindValue(tag); del.addBindValue(s.periodFrom);
    del.exec();

    for (int i = 0; i < s.items.size(); ++i) {
        const Item &it = s.items.at(i);
        const QVariantMap p = s.merged(i);
        const QString mba = DatabaseManager::isExternalMba(str(p, "mba")) ? s.mba : str(p, "mba");
        if (it.kind == "ICD") {
            QSqlQuery b(d);
            b.prepare("INSERT OR IGNORE INTO batches (batch_number, mba, kmp, physical_form, element, status) "
                      "VALUES (?, ?, ?, ?, ?, 'Active')");
            b.addBindValue(str(p, "batch")); b.addBindValue(mba); b.addBindValue(str(p, "kmp"));
            b.addBindValue(str(p, "desc")); b.addBindValue(str(p, "element"));
            b.exec();
            b.prepare("SELECT id FROM batches WHERE batch_number = ?");
            b.addBindValue(str(p, "batch"));
            if (!b.exec() || !b.next()) continue;
            const int batchId = b.value(0).toInt();
            const QString code = str(p, "code").left(2).toUpper();
            const bool decrease = DatabaseManager::isDecreaseCode(code);
            const double w = p.value("weight").toDouble();
            // The operator's line id: a correction replaces the copy imported before.
            const QString ref = it.recordId > 0 ? QString("%1:%2").arg(s.installation).arg(it.recordId) : QString();
            if (!ref.isEmpty()) {
                QSqlQuery old(d);
                old.prepare("DELETE FROM history WHERE origin = ? AND source_ref = ?");
                old.addBindValue(tag); old.addBindValue(ref);
                old.exec();
            }
            QSqlQuery h(d);
            h.prepare("INSERT INTO history (batch_id, change_type, element_code, items_count, increase_u, decrease_u, "
                      "weight_iso, record_date, description, mba, kmp, to_mba, from_mba, report_no, recorded_by, origin, "
                      "source_ref) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
            h.addBindValue(batchId); h.addBindValue(code); h.addBindValue(str(p, "element").left(1).toUpper());
            h.addBindValue(p.value("items").toInt());
            h.addBindValue(decrease ? 0.0 : w); h.addBindValue(decrease ? w : 0.0);
            h.addBindValue(p.value("fissile").toDouble()); h.addBindValue(str(p, "date"));
            h.addBindValue(decrease ? "To " + str(p, "to_mba") : "From " + str(p, "from_mba"));
            h.addBindValue(mba); h.addBindValue(str(p, "kmp")); h.addBindValue(str(p, "to_mba"));
            h.addBindValue(str(p, "from_mba")); h.addBindValue(str(p, "report_no"));
            h.addBindValue(s.submittedBy); h.addBindValue(tag); h.addBindValue(ref);
            if (!h.exec()) qWarning() << "Import ICD line:" << h.lastError().text();
        } else if (it.kind == "PIL") {
            QSqlQuery l(d);
            l.prepare("INSERT INTO lii_manual (kmp, mba, position, batch, desc, element, weight_elem, weight_fissile, "
                      "weight_pu, source) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
            l.addBindValue(str(p, "kmp")); l.addBindValue(mba); l.addBindValue(str(p, "position"));
            l.addBindValue(str(p, "batch")); l.addBindValue(str(p, "desc")); l.addBindValue(str(p, "element"));
            l.addBindValue(p.value("weight").toDouble()); l.addBindValue(p.value("fissile").toDouble());
            l.addBindValue(p.value("weight_pu").toDouble()); l.addBindValue(tag);
            if (!l.exec()) qWarning() << "Import PIL item:" << l.lastError().text();
        } else if (it.kind == "MBR") {
            QSqlQuery m(d);
            m.prepare("INSERT INTO mbr_entries (continuation, entry_name, element, weight, unit, fissile, isotope, "
                      "report_no, signature, source, mba, period_from, period_to) "
                      "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
            const QString name = str(p, "code"), element = str(p, "element"), unit = str(p, "unit");
            const QString iso = str(p, "isotope"), no = str(p, "report_no");
            const double w = p.value("weight").toDouble(), f = p.value("fissile").toDouble();
            m.addBindValue(QString()); m.addBindValue(name); m.addBindValue(element); m.addBindValue(w);
            m.addBindValue(unit); m.addBindValue(f); m.addBindValue(iso); m.addBindValue(no);
            m.addBindValue(DatabaseManager::mbrSignature(QString(), name, element, w, unit, f, iso, no));
            m.addBindValue(tag); m.addBindValue(mba);
            m.addBindValue(str(p, "period_from").isEmpty() ? s.periodFrom : str(p, "period_from"));
            m.addBindValue(str(p, "period_to").isEmpty() ? s.periodTo : str(p, "period_to"));
            if (!m.exec()) qWarning() << "Import MBR entry:" << m.lastError().text();
        }
    }
    d.commit();
}

} // namespace

// ── Submission ─────────────────────────────────────────────────────────────

int Submission::issueCount() const {
    int n = 0;
    for (int i = 0; i < items.size(); ++i) {
        // An issue counts until the regulatory body has completed the line.
        const QStringList now = completeness(module, merged(i), items.at(i).kind);
        n += now.size();
    }
    return n;
}

QVariantMap Submission::merged(int index) const {
    if (index < 0 || index >= items.size()) return QVariantMap();
    QVariantMap p = items.at(index).payload;
    const QVariantMap &sup = items.at(index).supplement;
    for (auto it = sup.constBegin(); it != sup.constEnd(); ++it) p.insert(it.key(), it.value());
    return p;
}

// ── Module descriptions ────────────────────────────────────────────────────

QString moduleTitle(const QString &module) {
    if (module == CsaAccountancy) return QStringLiteral("ICD, PIL and MBR (CSA accountancy)");
    const ModuleSpec s = ModuleCatalog::spec(module);
    return s.title.isEmpty() ? module : s.title;
}

QString moduleCode(const QString &module) {
    if (module == CsaAccountancy) return QStringLiteral("2.3–2.5");
    return ModuleCatalog::spec(module).code;
}

QList<QPair<QString, QString>> columns(const QString &module) {
    if (module == CsaAccountancy)
        return {{"kind", "Document"}, {"date", "Date"}, {"code", "Code / entry"}, {"mba", "MBA"}, {"kmp", "KMP"},
                {"batch", "Batch"}, {"items", "Items"}, {"desc", "Description"}, {"element", "Element"},
                {"weight", "Weight"}, {"unit", "Unit"}, {"fissile", "Fissile weight"}, {"from_mba", "From"},
                {"to_mba", "To"}, {"period_from", "Period from"}, {"period_to", "Period to"},
                {"report_no", "Report no."}, {"correction", "Correction"}};
    QList<QPair<QString, QString>> out;
    for (const FieldSpec &f : ModuleCatalog::spec(module).fields) out.append({f.key, f.label});
    return out;
}

QStringList completeness(const QString &module, const QVariantMap &p, const QString &kind) {
    QStringList out;
    if (module == CsaAccountancy) {
        auto need = [&](const QString &key, const QString &label) {
            if (str(p, key).isEmpty()) out << QString("%1 missing").arg(label);
        };
        const QString element = str(p, "element").left(1).toUpper();
        if (kind == "ICD") {
            need("date", "Date of the inventory change");
            need("code", "Type of inventory change");
            need("batch", "Batch");
            need("element", "Element");
            need("kmp", "KMP code");
            if (DatabaseManager::isExternalMba(str(p, "mba"))) out << "MBA of the facility missing";
            if (p.value("weight").toDouble() <= 0) out << "Weight of element missing";
            if (element == "E" && p.value("fissile").toDouble() <= 0) out << "Fissile weight (U-235) missing";
            const QString code = str(p, "code").left(2).toUpper();
            if ((code == "RF" || code == "RD") && str(p, "from_mba").isEmpty()) out << "Shipper (FROM) missing";
            if ((code == "SF" || code == "SD") && str(p, "to_mba").isEmpty()) out << "Receiver (TO) missing";
        } else if (kind == "PIL") {
            need("kmp", "KMP code");
            need("batch", "Batch");
            need("element", "Element");
            if (p.value("weight").toDouble() <= 0) out << "Weight of element missing";
            if (element == "E" && p.value("fissile").toDouble() <= 0) out << "Fissile weight (U-235) missing";
        } else if (kind == "MBR") {
            need("code", "Entry name");
            need("element", "Element");
            need("unit", "Unit");
        }
        return out;
    }
    const ModuleSpec spec = ModuleCatalog::spec(module);
    for (const FieldSpec &f : spec.fields)
        if (f.required && emptyValue(p.value(f.key), f.type)) out << QString("%1 missing").arg(f.label);
    if (spec.check) out << spec.check(p);
    return out;
}

// ── Operator ───────────────────────────────────────────────────────────────

QString recordState(const QString &module, int recordId, const QString &lastChange) {
    ensureTable();
    QSqlQuery q(db());
    q.prepare("SELECT * FROM submissions WHERE module = ? AND origin = 'local' ORDER BY id DESC");
    q.addBindValue(module);
    q.exec();
    while (q.next()) {
        const Submission s = fromQuery(q);
        for (const Item &i : s.items) {
            if (i.recordId != recordId) continue;
            QString state = s.status;
            if (!lastChange.isEmpty() && lastChange > s.submittedAt) state += QStringLiteral(" — changed since");
            return state;
        }
    }
    return QStringLiteral("Not submitted");
}

bool isLocked(const QString &module, int recordId) {
    ensureTable();
    QSqlQuery q(db());
    q.prepare("SELECT * FROM submissions WHERE module = ? AND origin = 'local' AND status IN (?, ?)");
    q.addBindValue(module);
    q.addBindValue(Status::Submitted);
    q.addBindValue(Status::UnderReview);
    q.exec();
    while (q.next())
        for (const Item &i : fromQuery(q).items)
            if (i.recordId == recordId) return true;
    return false;
}

Submission csaSubmissionOf(const QString &kind, int recordId) {
    ensureTable();
    QSqlQuery q(db());
    q.prepare("SELECT * FROM submissions WHERE module = ? AND origin = 'local' ORDER BY id DESC");
    q.addBindValue(CsaAccountancy);
    q.exec();
    while (q.next()) {
        const Submission s = fromQuery(q);
        for (const Item &i : s.items)
            if (i.recordId == recordId && i.kind == kind) return s;
    }
    return Submission();
}

bool csaLineLocked(const QString &kind, int recordId) {
    const Submission s = csaSubmissionOf(kind, recordId);
    return s.id > 0 && s.inReview();
}

QList<int> pendingRecords(const QString &module) {
    QList<int> out;
    for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords(module)) {
        const QString st = recordState(module, r.id, r.updatedAt.isEmpty() ? r.createdAt : r.updatedAt);
        if (st == "Not submitted" || st.startsWith(Status::Returned) || st.endsWith("changed since")) {
            if (!isLocked(module, r.id)) out << r.id;
        }
    }
    return out;
}

int submitRecords(const QString &module, const QList<int> &recordIds, const QString &facility,
                  const QString &comment, const QDate &from, const QDate &to) {
    const ModuleSpec spec = ModuleCatalog::spec(module);
    const Session &session = Session::instance();
    if (spec.agreement.isEmpty() || session.isSsi() || !session.canWrite()
        || !session.canWriteAgreement(spec.agreement)) {
        denied(module, "Submission refused for this account");
        return -1;
    }
    const QSet<int> wanted(recordIds.begin(), recordIds.end());
    Submission s;
    for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords(module)) {
        if (!wanted.contains(r.id) || isLocked(module, r.id)) continue;
        Item i;
        i.recordId = r.id;
        i.payload = r.payload;
        i.issues = completeness(module, r.payload);
        s.items << i;
    }
    if (s.items.isEmpty()) return -1;
    s.uid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    s.agreement = spec.agreement;
    s.module = module;
    s.title = QString("%1 %2").arg(spec.code, spec.title);
    s.facility = facility.trimmed();
    s.periodFrom = from.isValid() ? from.toString("yyyy-MM-dd") : QString();
    s.periodTo = to.isValid() ? to.toString("yyyy-MM-dd") : QString();
    s.status = Status::Submitted;
    s.operatorComment = comment.trimmed();
    s.submittedBy = session.username();
    s.submittedAt = now();
    s.origin = QStringLiteral("local");
    s.installation = installationId();
    if (store(s) < 0) return -1;
    DatabaseManager::instance().logAudit("SUBMIT", module, QString("Submission #%1 to the regulatory body: %2 line(s)")
                                         .arg(s.id).arg(s.items.size()));
    return s.id;
}

int submitCsaAccountancy(const QString &mba, const QDate &from, const QDate &to,
                         const QString &facility, const QString &comment) {
    const Session &session = Session::instance();
    if (session.isSsi() || !session.canWrite() || !session.canWriteAgreement(Agreements::CSA)) {
        denied(CsaAccountancy, "Submission refused for this account");
        return -1;
    }
    Submission s;
    const QString f = from.toString("yyyy-MM-dd"), t = to.toString("yyyy-MM-dd");
    QSqlQuery q(db());
    q.prepare("SELECT h.id, h.record_date, h.change_type, h.items_count, h.increase_u, h.decrease_u, "
              "COALESCE(h.weight_iso, 0) AS iso, COALESCE(NULLIF(h.mba, ''), b.mba) AS mba, "
              "COALESCE(NULLIF(h.kmp, ''), b.kmp) AS kmp, h.to_mba, h.from_mba, h.report_no, b.batch_number, "
              "COALESCE(NULLIF(h.element_code, ''), b.element) AS element, b.physical_form, "
              "h.changed_at FROM history h JOIN batches b ON b.id = h.batch_id "
              "WHERE COALESCE(h.origin, '') = '' ORDER BY h.record_date, h.id");
    q.exec();
    while (q.next()) {
        if (!mbaMatches(q.value("mba").toString(), mba)) continue;
        // A line accepted or sent to the IAEA before and changed since goes to the
        // regulatory body again as a correction, whatever its date.
        QString correction;
        const Submission prior = csaSubmissionOf("ICD", q.value("id").toInt());
        if ((prior.status == Status::Accepted || prior.status == Status::Sent)
            && q.value("changed_at").toString() > prior.submittedAt) {
            correction = QString("Corrects the line in submission #%1 (%2%3)").arg(prior.id).arg(prior.status,
                         prior.iaeaRef.isEmpty() ? QString() : ", IAEA ref. " + prior.iaeaRef);
        }
        const QString date = q.value("record_date").toString();
        if (correction.isEmpty() && (date < f || date > t)) continue;
        QVariantMap p;
        if (!correction.isEmpty()) p["correction"] = correction;
        p["date"] = q.value("record_date"); p["code"] = q.value("change_type");
        p["mba"] = DatabaseManager::isExternalMba(q.value("mba").toString()) ? mba : q.value("mba").toString();
        p["kmp"] = q.value("kmp"); p["batch"] = q.value("batch_number"); p["items"] = q.value("items_count");
        p["desc"] = q.value("physical_form"); p["element"] = q.value("element");
        p["weight"] = q.value("increase_u").toDouble() + q.value("decrease_u").toDouble();
        p["unit"] = "g"; p["fissile"] = q.value("iso");
        p["from_mba"] = q.value("from_mba"); p["to_mba"] = q.value("to_mba"); p["report_no"] = q.value("report_no");
        p["kind"] = "ICD";
        Item i; i.recordId = q.value("id").toInt(); i.kind = "ICD"; i.payload = p;
        i.issues = completeness(CsaAccountancy, p, i.kind);
        s.items << i;
    }
    q.prepare("SELECT l.*, b.mba AS bmba FROM lii_manual l LEFT JOIN batches b ON b.batch_number = l.batch "
              "WHERE COALESCE(l.source, '') NOT LIKE 'IMPORT:%' ORDER BY l.kmp, l.batch, l.id");
    q.exec();
    while (q.next()) {
        const QString m = q.value("mba").toString().trimmed().isEmpty() ? q.value("bmba").toString()
                                                                        : q.value("mba").toString();
        if (!mbaMatches(m, mba)) continue;
        QVariantMap p;
        p["kmp"] = q.value("kmp"); p["mba"] = DatabaseManager::isExternalMba(m) ? mba : m;
        p["position"] = q.value("position"); p["batch"] = q.value("batch"); p["desc"] = q.value("desc");
        p["element"] = q.value("element"); p["weight"] = q.value("weight_elem"); p["unit"] = "g";
        p["fissile"] = q.value("weight_fissile"); p["weight_pu"] = q.value("weight_pu"); p["date"] = t;
        p["kind"] = "PIL";
        Item i; i.recordId = q.value("id").toInt(); i.kind = "PIL"; i.payload = p;
        i.issues = completeness(CsaAccountancy, p, i.kind);
        s.items << i;
    }
    q.prepare("SELECT * FROM mbr_entries WHERE COALESCE(source, '') NOT LIKE 'ICR:%' "
              "AND COALESCE(source, '') NOT LIKE 'IMPORT:%' ORDER BY id");
    q.exec();
    while (q.next()) {
        if (!mbaMatches(q.value("mba").toString(), mba)) continue;
        const QString pf = q.value("period_from").toString();
        if (!pf.isEmpty() && (pf < f || pf > t)) continue;
        QVariantMap p;
        p["code"] = q.value("entry_name"); p["element"] = q.value("element"); p["weight"] = q.value("weight");
        p["unit"] = q.value("unit"); p["fissile"] = q.value("fissile"); p["isotope"] = q.value("isotope");
        p["report_no"] = q.value("report_no"); p["mba"] = mba;
        p["period_from"] = pf.isEmpty() ? f : pf;
        p["period_to"] = q.value("period_to").toString().isEmpty() ? t : q.value("period_to").toString();
        p["kind"] = "MBR";
        Item i; i.recordId = q.value("id").toInt(); i.kind = "MBR"; i.payload = p;
        i.issues = completeness(CsaAccountancy, p, i.kind);
        s.items << i;
    }
    if (s.items.isEmpty()) return -1;
    s.uid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    s.agreement = Agreements::CSA;
    s.module = CsaAccountancy;
    s.title = QStringLiteral("2.3–2.5 ICD, PIL and MBR");
    s.facility = facility.trimmed();
    s.mba = mba.trimmed();
    s.periodFrom = f; s.periodTo = t;
    s.status = Status::Submitted;
    s.operatorComment = comment.trimmed();
    s.submittedBy = session.username();
    s.submittedAt = now();
    s.origin = QStringLiteral("local");
    s.installation = installationId();
    if (store(s) < 0) return -1;
    DatabaseManager::instance().logAudit("SUBMIT", CsaAccountancy,
        QString("Submission #%1: ICD, PIL and MBR of MBA %2, %3 to %4 (%5 line(s))")
            .arg(s.id).arg(s.mba, f, t).arg(s.items.size()));
    return s.id;
}

// ── Regulatory body ────────────────────────────────────────────────────────

namespace {
bool review(int id, const QStringList &from, const std::function<void(Submission &)> &change,
            const QString &action) {
    if (!Session::instance().canReview()) return denied(QString::number(id), action + " refused: not a reviewer");
    Submission s = get(id);
    if (s.id <= 0 || !from.contains(s.status)) return false;
    change(s);
    s.reviewedBy = Session::instance().username();
    s.reviewedAt = now();
    if (store(s) < 0) return false;
    DatabaseManager::instance().logAudit(action.toUpper(), "submissions",
                                         QString("Submission #%1 (%2): %3").arg(s.id).arg(s.title, s.status));
    return true;
}
}

bool startReview(int id) {
    return review(id, {Status::Submitted}, [](Submission &s) { s.status = Status::UnderReview; }, "Review");
}

bool returnToOperator(int id, const QString &comment) {
    if (comment.trimmed().isEmpty()) return false;
    return review(id, {Status::Submitted, Status::UnderReview}, [&](Submission &s) {
        s.status = Status::Returned;
        s.regulatorComment = comment.trimmed();
    }, "Return");
}

bool accept(int id, const QString &comment) {
    return review(id, {Status::Submitted, Status::UnderReview}, [&](Submission &s) {
        s.status = Status::Accepted;
        if (!comment.trimmed().isEmpty()) s.regulatorComment = comment.trimmed();
    }, "Accept");
}

bool markSent(int id, const QDate &date, const QString &iaeaRef) {
    return review(id, {Status::Accepted}, [&](Submission &s) {
        s.status = Status::Sent;
        s.sentAt = date.toString("yyyy-MM-dd");
        s.iaeaRef = iaeaRef.trimmed();
    }, "Sent to IAEA");
}

bool setSupplement(int id, int index, const QString &field, const QString &value) {
    if (!Session::instance().canReview()) return denied(QString::number(id), "Completion refused: not a reviewer");
    Submission s = get(id);
    if (s.id <= 0 || !s.inReview() || index < 0 || index >= s.items.size()) return false;
    Item &it = s.items[index];
    const QString v = value.trimmed();
    if (v.isEmpty() || v == it.payload.value(field).toString()) it.supplement.remove(field);
    else it.supplement.insert(field, v);
    if (s.status == Status::Submitted) s.status = Status::UnderReview;
    s.reviewedBy = Session::instance().username();
    s.reviewedAt = now();
    if (store(s) < 0) return false;
    DatabaseManager::instance().logAudit("COMPLETE", "submissions",
        QString("Submission #%1 line %2: %3 = %4 (regulatory body)").arg(id).arg(index + 1).arg(field, v));
    return true;
}

// ── Queries ───────────────────────────────────────────────────────────────

QList<Submission> list(const QString &agreement) {
    ensureTable();
    QList<Submission> out;
    QSqlQuery q(db());
    if (agreement.isEmpty()) q.prepare("SELECT * FROM submissions ORDER BY id DESC");
    else { q.prepare("SELECT * FROM submissions WHERE agreement = ? ORDER BY id DESC"); q.addBindValue(agreement); }
    q.exec();
    while (q.next()) out << fromQuery(q);
    return out;
}

Submission get(int id) {
    ensureTable();
    QSqlQuery q(db());
    q.prepare("SELECT * FROM submissions WHERE id = ?");
    q.addBindValue(id);
    if (q.exec() && q.next()) return fromQuery(q);
    return Submission();
}

int countWithStatus(const QStringList &statuses, const QString &agreement) {
    int n = 0;
    for (const Submission &s : list(agreement)) if (statuses.contains(s.status)) ++n;
    return n;
}

// ── Exchange files ─────────────────────────────────────────────────────────

QString installationId() {
    QSettings st;
    QString id = st.value("Exchange/installationId").toString();
    if (id.isEmpty()) {
        id = QUuid::createUuid().toString(QUuid::WithoutBraces).left(8).toUpper();
        st.setValue("Exchange/installationId", id);
    }
    return id;
}

bool exportFile(int id, const QString &fileName, QString *error) {
    const Submission s = get(id);
    if (s.id <= 0) { if (error) *error = "Submission not found."; return false; }
    const bool decision = s.origin == "imported";
    if (decision && !Session::instance().canReview()) { if (error) *error = "Only the regulatory body sends decisions."; return false; }
    QJsonObject sub;
    sub["uid"] = s.uid; sub["agreement"] = s.agreement; sub["module"] = s.module; sub["title"] = s.title;
    sub["facility"] = s.facility; sub["mba"] = s.mba; sub["period_from"] = s.periodFrom; sub["period_to"] = s.periodTo;
    sub["status"] = s.status; sub["operator_comment"] = s.operatorComment; sub["regulator_comment"] = s.regulatorComment;
    sub["submitted_by"] = s.submittedBy; sub["submitted_at"] = s.submittedAt; sub["reviewed_by"] = s.reviewedBy;
    sub["reviewed_at"] = s.reviewedAt; sub["sent_at"] = s.sentAt; sub["iaea_ref"] = s.iaeaRef;
    sub["installation"] = s.installation; sub["items"] = itemsToJson(s.items);
    QJsonObject body;
    body["format"] = "AIR-EXCHANGE";
    body["version"] = 1;
    body["kind"] = decision ? "decision" : "submission";
    body["created_at"] = now();
    body["created_by"] = Session::instance().username();
    body["from_installation"] = installationId();
    body["state"] = QSettings().value("Org/stateCode").toString();
    body["submission"] = sub;
    const QByteArray bytes = QJsonDocument(body).toJson(QJsonDocument::Compact);
    const QByteArray key = exchangeKey();
    QJsonObject file;
    file["body"] = QString::fromUtf8(bytes);
    file["sealed"] = !key.isEmpty();
    file["mac"] = macOf(bytes, key);
    QFile f(fileName);
    if (!f.open(QIODevice::WriteOnly)) { if (error) *error = "The file could not be written."; return false; }
    f.write(QJsonDocument(file).toJson(QJsonDocument::Indented));
    f.close();
    DatabaseManager::instance().logAudit("EXPORT", "submissions",
        QString("Submission #%1 %2 file%3").arg(s.id).arg(decision ? "decision" : "submission",
                                                          key.isEmpty() ? " (not sealed: no exchange key)" : ""));
    return true;
}

bool importFile(const QString &fileName, QString *message) {
    auto fail = [message](const QString &m) { if (message) *message = m; return false; };
    QFile f(fileName);
    if (!f.open(QIODevice::ReadOnly)) return fail("The file could not be read.");
    const QJsonObject file = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    const QByteArray bytes = file["body"].toString().toUtf8();
    const QJsonObject body = QJsonDocument::fromJson(bytes).object();
    if (body["format"].toString() != "AIR-EXCHANGE") return fail("This is not an AIR exchange file.");
    const QByteArray key = exchangeKey();
    const bool sealed = file["sealed"].toBool();
    if (sealed && key.isEmpty())
        return fail("The file is sealed with an exchange key, but no key is set on this computer "
                    "(Administration → System Settings → Data exchange).");
    if (!sealed && !key.isEmpty())
        return fail("The file is not sealed with the exchange key: it is refused.");
    if (file["mac"].toString() != macOf(bytes, key))
        return fail("The file was changed after it was made, or it was sealed with another exchange key: it is refused.");

    const QJsonObject j = body["submission"].toObject();
    Submission in;
    in.uid = j["uid"].toString();
    in.agreement = j["agreement"].toString(); in.module = j["module"].toString(); in.title = j["title"].toString();
    in.facility = j["facility"].toString(); in.mba = j["mba"].toString();
    in.periodFrom = j["period_from"].toString(); in.periodTo = j["period_to"].toString();
    in.status = j["status"].toString(); in.operatorComment = j["operator_comment"].toString();
    in.regulatorComment = j["regulator_comment"].toString(); in.submittedBy = j["submitted_by"].toString();
    in.submittedAt = j["submitted_at"].toString(); in.reviewedBy = j["reviewed_by"].toString();
    in.reviewedAt = j["reviewed_at"].toString(); in.sentAt = j["sent_at"].toString(); in.iaeaRef = j["iaea_ref"].toString();
    in.installation = j["installation"].toString();
    in.items = itemsFromJson(j["items"].toArray());
    if (in.uid.isEmpty()) return fail("The file holds no submission.");
    const QString note = sealed ? QString() : QStringLiteral("\n\nNote: no exchange key is set, so the file was checked "
                                                             "for damage but not for its origin.");

    Submission existing = byUid(in.uid);
    if (body["kind"].toString() == "submission") {
        if (!Session::instance().canReview())
            return fail("Submissions are imported by the regulatory body (State Safeguards Inspector or Admin).");
        if (existing.id > 0 && existing.origin == "local")
            return fail("This submission was made on this computer: it is already here.");
        if (existing.id > 0 && (existing.status == Status::Accepted || existing.status == Status::Sent))
            return fail(QString("This submission was already %1.").arg(existing.status.toLower()));
        in.id = existing.id;
        in.status = Status::Submitted;
        in.regulatorComment.clear(); in.reviewedBy.clear(); in.reviewedAt.clear();
        in.origin = QStringLiteral("imported");
        if (store(in) < 0) return fail("The submission could not be stored.");
        if (in.module == CsaAccountancy) loadCsaIntoTables(in);
        DatabaseManager::instance().logAudit("IMPORT", "submissions",
            QString("Submission #%1 from %2 (%3), %4 line(s)").arg(in.id).arg(in.facility, in.installation)
                .arg(in.items.size()));
        if (message)
            *message = QString("Submission \"%1\" from %2 imported for review (%3 line(s)).%4")
                           .arg(in.title, in.facility.isEmpty() ? in.installation : in.facility)
                           .arg(in.items.size()).arg(note);
        return true;
    }
    if (body["kind"].toString() == "decision") {
        if (existing.id <= 0 || existing.origin != "local")
            return fail("This decision is for a submission that was not made on this computer.");
        const Session &session = Session::instance();
        if (!session.canReview() && !session.canWriteAgreement(existing.agreement))
            return fail("This account cannot receive decisions for this agreement.");
        existing.status = in.status;
        existing.regulatorComment = in.regulatorComment;
        existing.reviewedBy = in.reviewedBy;
        existing.reviewedAt = in.reviewedAt;
        existing.sentAt = in.sentAt;
        existing.iaeaRef = in.iaeaRef;
        for (int i = 0; i < existing.items.size() && i < in.items.size(); ++i)
            existing.items[i].supplement = in.items.at(i).supplement;
        if (store(existing) < 0) return fail("The decision could not be stored.");
        DatabaseManager::instance().logAudit("IMPORT", "submissions",
            QString("Decision on submission #%1: %2").arg(existing.id).arg(existing.status));
        if (message)
            *message = QString("The regulatory body's decision on \"%1\": %2.%3%4")
                           .arg(existing.title, existing.status,
                                existing.regulatorComment.isEmpty() ? QString()
                                    : QString("\n\nComment: %1").arg(existing.regulatorComment), note);
        return true;
    }
    return fail("Unknown exchange file.");
}

} // namespace Submissions
