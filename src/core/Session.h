#ifndef SESSION_H
#define SESSION_H

#include <QString>
#include <QStringList>

// =============================================================================
// Session — the authenticated user for the lifetime of a login.
//
// Role-Based Access Control (RBAC):
//   Admin     — full access: all records, user management, backup/restore,
//               system settings.
//   Operator  — read-write: creates, edits and deletes accountancy records and
//               declarations, generates reports.
//   Inspector — read-only: views all records and the audit log, exports reports.
// =============================================================================
namespace Roles {
    inline const QString Admin     = QStringLiteral("Admin");
    inline const QString Operator  = QStringLiteral("Operator");
    inline const QString Inspector = QStringLiteral("Inspector");

    inline QStringList all() { return {Admin, Operator, Inspector}; }

    // Maps legacy role names (Administrator / Read-Write / Read-Only) to the
    // current ones. Unknown values fall back to the least privileged role.
    inline QString normalize(const QString &role) {
        const QString r = role.trimmed().toLower();
        if (r == "admin" || r == "administrator")                    return Admin;
        if (r == "operator" || r == "read-write" || r == "readwrite") return Operator;
        return Inspector;
    }

    inline QString describe(const QString &role) {
        if (role == Admin)    return QStringLiteral("Full access, including users, backup/restore and settings");
        if (role == Operator) return QStringLiteral("Read-write: records, declarations and reports");
        return QStringLiteral("Read-only: view records and audit log, export reports");
    }
}

class Session {
public:
    static Session& instance();

    void begin(int userId, const QString &username, const QString &role, const QStringList &mbas);
    void end();

    bool isActive() const { return m_userId > 0; }
    int userId() const { return m_userId; }
    QString username() const { return m_username; }
    QString role() const { return m_role; }
    QStringList assignedMBAs() const { return m_mbas; }

    bool isAdmin() const     { return m_role == Roles::Admin; }
    bool canWrite() const    { return m_role == Roles::Admin || m_role == Roles::Operator; }
    bool canExport() const   { return isActive(); }  // every role may export reports
    bool isReadOnly() const  { return !canWrite(); }

private:
    Session() = default;
    int m_userId = 0;
    QString m_username;
    QString m_role;
    QStringList m_mbas;
};

#endif // SESSION_H
