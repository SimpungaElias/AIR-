#include "Session.h"

Session& Session::instance() {
    static Session s;
    return s;
}

void Session::begin(int userId, const QString &username, const QString &role, const QStringList &mbas) {
    m_userId = userId;
    m_username = username;
    m_role = Roles::normalize(role);
    m_mbas = mbas;
}

void Session::end() {
    m_userId = 0;
    m_username.clear();
    m_role.clear();
    m_mbas.clear();
}
