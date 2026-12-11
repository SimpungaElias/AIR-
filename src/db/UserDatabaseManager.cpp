#include "UserDatabaseManager.h"
#include "../core/Session.h"
#include <QStandardPaths>
#include <QDir>
#include <QCryptographicHash>
#include <QRandomGenerator>
#include <QRegularExpression>

namespace {
const QString kDefaultAdminUser     = QStringLiteral("admin");
const QString kDefaultAdminPassword = QStringLiteral("Admin@123");
const QString kHashScheme           = QStringLiteral("sha256i");
const int     kHashIterations       = 50000;
}

UserDatabaseManager& UserDatabaseManager::instance() {
    static UserDatabaseManager _instance;
    return _instance;
}

bool UserDatabaseManager::connect() {
    // A dedicated connection name keeps the user store separate from the
    // accountancy database.
    if (QSqlDatabase::contains("UserDBConnection")) {
        db = QSqlDatabase::database("UserDBConnection");
    } else {
        db = QSqlDatabase::addDatabase("QSQLITE", "UserDBConnection");
        QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        QDir().mkpath(dir);
        db.setDatabaseName(dir + "/air_users.db");
    }

    if (!db.isOpen() && !db.open()) {
        qCritical() << "User DB Connection Error:" << db.lastError().text();
        return false;
    }
    initTables();
    return true;
}

void UserDatabaseManager::initTables() {
    QSqlQuery query(db);

    query.exec("CREATE TABLE IF NOT EXISTS users ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT, "
               "username TEXT UNIQUE, password TEXT, "
               "firstname TEXT, lastname TEXT, email TEXT, "
               "role TEXT, phone TEXT, description TEXT, "
               "security_q TEXT, security_a TEXT)");

    query.exec("CREATE TABLE IF NOT EXISTS user_mbas ("
               "user_id INTEGER, mba_code TEXT, "
               "FOREIGN KEY(user_id) REFERENCES users(id))");

    // Default administrator account (must change password at first login).
    query.exec("SELECT id FROM users WHERE username='admin'");
    if (!query.next()) {
        QSqlQuery ins(db);
        ins.prepare("INSERT INTO users (username, password, role, firstname, lastname) "
                    "VALUES (:u, :p, :r, :fn, :ln)");
        ins.bindValue(":u", kDefaultAdminUser);
        ins.bindValue(":p", hashPassword(kDefaultAdminPassword));
        ins.bindValue(":r", Roles::Admin);
        ins.bindValue(":fn", "System");
        ins.bindValue(":ln", "Administrator");
        if (!ins.exec())
            qCritical() << "Failed to create default Admin:" << ins.lastError().text();
    }

    migrateLegacyData();
}

// Converts databases created by earlier versions:
//   - role names Administrator / Read-Write (or Operator) / Read-Only → Admin / CSA Operator / Inspector
//   - plaintext passwords → salted, iterated SHA-256 hashes
void UserDatabaseManager::migrateLegacyData() {
    QSqlQuery q(db);
    q.exec("SELECT id, role, password FROM users");
    QList<QPair<int, QPair<QString, QString>>> updates;
    while (q.next()) {
        const int id = q.value(0).toInt();
        const QString role = q.value(1).toString();
        const QString pass = q.value(2).toString();
        const QString newRole = Roles::normalize(role);
        const QString newPass = pass.startsWith(kHashScheme + "$") ? pass : hashPassword(pass);
        if (newRole != role || newPass != pass)
            updates.append({id, {newRole, newPass}});
    }
    for (const auto &u : updates) {
        QSqlQuery up(db);
        up.prepare("UPDATE users SET role = ?, password = ? WHERE id = ?");
        up.addBindValue(u.second.first);
        up.addBindValue(u.second.second);
        up.addBindValue(u.first);
        up.exec();
    }
}

QString UserDatabaseManager::hashPassword(const QString &password, const QByteArray &saltIn) {
    QByteArray salt = saltIn;
    if (salt.isEmpty()) {
        salt.resize(16);
        for (int i = 0; i < salt.size(); ++i)
            salt[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));
    }
    QByteArray digest = salt + password.toUtf8();
    for (int i = 0; i < kHashIterations; ++i)
        digest = QCryptographicHash::hash(digest + salt, QCryptographicHash::Sha256);
    return QString("%1$%2$%3$%4").arg(kHashScheme).arg(kHashIterations)
            .arg(QString::fromLatin1(salt.toHex()), QString::fromLatin1(digest.toHex()));
}

bool UserDatabaseManager::checkPassword(const QString &password, const QString &stored) {
    const QStringList parts = stored.split('$');
    if (parts.size() != 4 || parts[0] != kHashScheme) return false;
    const QByteArray salt = QByteArray::fromHex(parts[2].toLatin1());
    return hashPassword(password, salt) == stored;
}

bool UserDatabaseManager::authenticateUser(const QString &username, const QString &password,
                                           int &userId, QString &role, QStringList &assignedMBAs) {
    QSqlQuery query(db);
    query.prepare("SELECT id, role, password FROM users WHERE username = ?");
    query.addBindValue(username);
    if (!query.exec() || !query.next()) return false;
    if (!checkPassword(password, query.value(2).toString())) return false;

    userId = query.value(0).toInt();
    role = Roles::normalize(query.value(1).toString());
    assignedMBAs = getUserMBAs(userId);
    return true;
}

bool UserDatabaseManager::verifyPassword(const QString &username, const QString &password) {
    QSqlQuery query(db);
    query.prepare("SELECT password FROM users WHERE username = ?");
    query.addBindValue(username);
    if (!query.exec() || !query.next()) return false;
    return checkPassword(password, query.value(0).toString());
}

bool UserDatabaseManager::changePassword(const QString &username, const QString &newPassword) {
    QSqlQuery q(db);
    q.prepare("UPDATE users SET password = ? WHERE username = ?");
    q.addBindValue(hashPassword(newPassword));
    q.addBindValue(username);
    return q.exec() && q.numRowsAffected() > 0;
}

bool UserDatabaseManager::isUsingDefaultPassword(const QString &username) {
    return username == kDefaultAdminUser && verifyPassword(username, kDefaultAdminPassword);
}

bool UserDatabaseManager::meetsPasswordPolicy(const QString &pass) {
    return pass.length() >= 8
        && pass.contains(QRegularExpression("[A-Z]"))
        && pass.contains(QRegularExpression("[a-z]"))
        && pass.contains(QRegularExpression("[0-9]"))
        && pass.contains(QRegularExpression("[^a-zA-Z0-9]"));
}

QString UserDatabaseManager::passwordPolicyText() {
    return QStringLiteral("At least 8 characters, with an uppercase letter, a lowercase letter, "
                          "a number and a symbol.");
}

bool UserDatabaseManager::createUser(const QMap<QString, QVariant> &data, const QStringList &mbas) {
    db.transaction();
    QSqlQuery query(db);
    query.prepare("INSERT INTO users (username, password, firstname, lastname, email, role, phone, description, security_q, security_a) "
                  "VALUES (:u, :p, :fn, :ln, :em, :r, :ph, :desc, :sq, :sa)");

    query.bindValue(":u", data["username"]);
    query.bindValue(":p", hashPassword(data["password"].toString()));
    query.bindValue(":fn", data["firstname"]);
    query.bindValue(":ln", data["lastname"]);
    query.bindValue(":em", data["email"]);
    query.bindValue(":r", Roles::normalize(data["role"].toString()));
    query.bindValue(":ph", data["phone"]);
    query.bindValue(":desc", data["description"]);
    query.bindValue(":sq", data["security_q"]);
    query.bindValue(":sa", data["security_a"]);

    if (!query.exec()) { db.rollback(); return false; }

    int uid = query.lastInsertId().toInt();
    QSqlQuery mbaQ(db);
    mbaQ.prepare("INSERT INTO user_mbas (user_id, mba_code) VALUES (?, ?)");
    for (const QString &m : mbas) {
        mbaQ.bindValue(0, uid); mbaQ.bindValue(1, m);
        if (!mbaQ.exec()) { db.rollback(); return false; }
    }

    db.commit();
    return true;
}

QSqlQuery UserDatabaseManager::getAllUsers() {
    return QSqlQuery("SELECT id, username, firstname, lastname, email, role FROM users ORDER BY id", db);
}

bool UserDatabaseManager::deleteUser(int userId) {
    db.transaction();
    QSqlQuery m(db);
    m.prepare("DELETE FROM user_mbas WHERE user_id = ?");
    m.addBindValue(userId);
    m.exec();
    QSqlQuery q(db);
    q.prepare("DELETE FROM users WHERE id = ?");
    q.addBindValue(userId);
    if (!q.exec()) { db.rollback(); return false; }
    db.commit();
    return true;
}

bool UserDatabaseManager::updateUserRole(int userId, const QString &role) {
    QSqlQuery q(db);
    q.prepare("UPDATE users SET role = ? WHERE id = ?");
    q.addBindValue(Roles::normalize(role));
    q.addBindValue(userId);
    return q.exec();
}

bool UserDatabaseManager::setUserMBAs(int userId, const QStringList &mbas) {
    db.transaction();
    QSqlQuery del(db);
    del.prepare("DELETE FROM user_mbas WHERE user_id = ?");
    del.addBindValue(userId);
    if (!del.exec()) { db.rollback(); return false; }
    QSqlQuery ins(db);
    ins.prepare("INSERT INTO user_mbas (user_id, mba_code) VALUES (?, ?)");
    for (const QString &m : mbas) {
        ins.bindValue(0, userId); ins.bindValue(1, m);
        if (!ins.exec()) { db.rollback(); return false; }
    }
    db.commit();
    return true;
}

QStringList UserDatabaseManager::getUserMBAs(int userId) {
    QStringList list;
    QSqlQuery q(db);
    q.prepare("SELECT mba_code FROM user_mbas WHERE user_id = ?");
    q.addBindValue(userId);
    q.exec();
    while (q.next()) list << q.value(0).toString();
    return list;
}

int UserDatabaseManager::countUsersWithRole(const QString &role) {
    QSqlQuery q(db);
    q.prepare("SELECT COUNT(*) FROM users WHERE role = ?");
    q.addBindValue(role);
    if (q.exec() && q.next()) return q.value(0).toInt();
    return 0;
}
