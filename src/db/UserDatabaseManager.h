#ifndef USERDATABASEMANAGER_H
#define USERDATABASEMANAGER_H

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QStringList>
#include <QMap>
#include <QVariant>
#include <QDebug>

class UserDatabaseManager {
public:
    static UserDatabaseManager& instance();
    bool connect();

    // Authentication. On success fills userId, role (Admin/Operator/Inspector)
    // and the MBAs assigned to the user.
    bool authenticateUser(const QString &username, const QString &password,
                          int &userId, QString &role, QStringList &assignedMBAs);
    bool verifyPassword(const QString &username, const QString &password);
    bool changePassword(const QString &username, const QString &newPassword);
    bool isUsingDefaultPassword(const QString &username);

    // CRUD
    bool createUser(const QMap<QString, QVariant> &data, const QStringList &mbas);
    QSqlQuery getAllUsers();
    bool deleteUser(int userId);
    bool updateUserRole(int userId, const QString &role);
    bool setUserMBAs(int userId, const QStringList &mbas);
    QStringList getUserMBAs(int userId);
    int countUsersWithRole(const QString &role);

    // Password policy shared by user creation and password change.
    static bool meetsPasswordPolicy(const QString &password);
    static QString passwordPolicyText();

private:
    UserDatabaseManager() {}
    void initTables();
    void migrateLegacyData();
    static QString hashPassword(const QString &password, const QByteArray &salt = QByteArray());
    static bool checkPassword(const QString &password, const QString &stored);

    QSqlDatabase db;
};

#endif // USERDATABASEMANAGER_H
