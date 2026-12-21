#ifndef SESSION_H
#define SESSION_H

#include <QString>
#include <QStringList>

// =============================================================================
// Session — the authenticated user for the lifetime of a login.
//
// Role-Based Access Control (RBAC):
//   Admin         — full access: every agreement, user management, audit trail,
//                   backup/restore and system settings.
//   SQP Operator  — read-write on the Small Quantities Protocol pages only.
//   CSA Operator  — read-write on the Comprehensive Safeguards Agreement pages only.
//   AP Operator   — read-write on the Additional Protocol pages only.
//   Source Licensee — read-write on the Radioactive Sources pages only.
//   Inspector     — read-only on every agreement; exports reports.
//   State Safeguards Inspector (SSI) — the regulatory body's inspector:
//                   reviews the operators' submissions under every agreement
//                   and for radioactive sources (accept, return with comments,
//                   complete missing information, mark as sent to the IAEA),
//                   and the State's ICR, PIR and MBR (Code 10) built from the
//                   operators' records. Never changes operator data.
//
// An operator does not see the menus, records or deadlines of the other
// agreements. The audit trail is visible to Admin only.
// =============================================================================
namespace Agreements {
    inline const QString SQP = QStringLiteral("SQP");
    inline const QString CSA = QStringLiteral("CSA");
    inline const QString AP  = QStringLiteral("AP");
    // Radioactive sources: national regulatory control (not safeguards).
    inline const QString RS  = QStringLiteral("RS");

    // The agreement a stored module belongs to. Module keys of the record
    // catalogue start with the agreement ("sqp_", "csa_", "ap_"); the CSA
    // accountancy tables use their report names. Returns an empty string for
    // modules shared by all agreements.
    inline QString forModule(const QString &module) {
        const QString m = module.toLower();
        if (m.startsWith("sqp_")) return SQP;
        if (m.startsWith("csa_")) return CSA;
        if (m.startsWith("ap_"))  return AP;
        if (m.startsWith("rs_"))  return RS;
        static const QStringList csaTables = {"icr", "lii", "nli", "mbr", "general ledger"};
        if (csaTables.contains(m)) return CSA;
        return QString();
    }

    // The agreement of a declaration-calendar obligation id (e.g. "AP-Q1-2026").
    inline QString forObligation(const QString &obligationId) {
        if (obligationId.startsWith("SQP-")) return SQP;
        if (obligationId.startsWith("CSA-")) return CSA;
        if (obligationId.startsWith("AP-"))  return AP;
        if (obligationId.startsWith("RS-"))  return RS;
        return QString();
    }
}

namespace Roles {
    inline const QString Admin       = QStringLiteral("Admin");
    inline const QString SqpOperator = QStringLiteral("SQP Operator");
    inline const QString CsaOperator = QStringLiteral("CSA Operator");
    inline const QString ApOperator  = QStringLiteral("AP Operator");
    inline const QString SourceLicensee = QStringLiteral("Source Licensee");
    inline const QString Inspector   = QStringLiteral("Inspector");
    inline const QString Ssi         = QStringLiteral("State Safeguards Inspector");

    inline QStringList all() { return {Admin, SqpOperator, CsaOperator, ApOperator, SourceLicensee, Inspector, Ssi}; }

    // Maps stored role names to the current ones. Legacy names: Administrator →
    // Admin; Operator / Read-Write → CSA Operator (the accountancy role);
    // Read-Only → Inspector. Unknown values fall back to the least privileged role.
    inline QString normalize(const QString &role) {
        const QString r = role.trimmed().toLower();
        if (r == "admin" || r == "administrator")   return Admin;
        if (r == "sqp operator")                    return SqpOperator;
        if (r == "ap operator")                     return ApOperator;
        if (r == "source licensee")                 return SourceLicensee;
        if (r == "state safeguards inspector" || r == "ssi") return Ssi;
        if (r == "csa operator" || r == "operator" || r == "read-write" || r == "readwrite")
            return CsaOperator;
        return Inspector;
    }

    // The agreement an operator role works on; empty for Admin and Inspector.
    inline QString agreementOf(const QString &role) {
        if (role == SqpOperator) return Agreements::SQP;
        if (role == CsaOperator) return Agreements::CSA;
        if (role == ApOperator)  return Agreements::AP;
        if (role == SourceLicensee) return Agreements::RS;
        return QString();
    }

    inline QString describe(const QString &role) {
        if (role == Admin)       return QStringLiteral("Full access: all agreements, users, audit trail, backup/restore and settings");
        if (role == SqpOperator) return QStringLiteral("Read-write on the Small Quantities Protocol (SQP) pages only");
        if (role == CsaOperator) return QStringLiteral("Read-write on the Comprehensive Safeguards Agreement (CSA) pages only");
        if (role == ApOperator)  return QStringLiteral("Read-write on the Additional Protocol (AP) pages only");
        if (role == SourceLicensee) return QStringLiteral("Read-write on the Radioactive Sources pages only (licensee)");
        if (role == Ssi)         return QStringLiteral("Regulatory body: reviews, completes, accepts or returns the operators' "
                                                       "submissions under every agreement and for radioactive sources, and "
                                                       "sends them to the IAEA; the State's ICR, PIR and MBR (Code 10); "
                                                       "no changes to operator data");
        return QStringLiteral("Read-only on all agreements; can export reports");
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
    bool isInspector() const { return m_role == Roles::Inspector; }
    bool isOperator() const  { return !Roles::agreementOf(m_role).isEmpty(); }
    bool isSsi() const       { return m_role == Roles::Ssi; }
    // The regulator's Code 10 reports (ICR, PIR, MBR): Admin and SSI.
    bool canViewRegulatorReports() const { return isAdmin() || isSsi(); }
    // The regulatory review of the operators' submissions: Admin and SSI.
    bool canReview() const   { return isAdmin() || isSsi(); }
    // The agreement of an operator; empty for Admin and Inspector.
    QString operatorAgreement() const { return Roles::agreementOf(m_role); }

    // Write access to some part of the application (Admin or any operator).
    bool canWrite() const    { return isAdmin() || isOperator(); }
    bool isReadOnly() const  { return !canWrite(); }
    bool canExport() const   { return isActive(); }  // every role may export reports
    bool canViewAudit() const { return isAdmin(); }

    // Whether the user may see / change the pages and records of an agreement.
    // An empty agreement means data shared by all agreements.
    bool canView(const QString &agreement) const {
        if (isSsi()) return agreement.isEmpty() || agreement == Agreements::CSA;
        if (!isOperator() || agreement.isEmpty()) return isActive();
        return agreement == operatorAgreement();
    }
    bool canWriteAgreement(const QString &agreement) const {
        if (isAdmin()) return true;
        if (!isOperator()) return false;
        return agreement.isEmpty() || agreement == operatorAgreement();
    }

private:
    Session() = default;
    int m_userId = 0;
    QString m_username;
    QString m_role;
    QStringList m_mbas;
};

#endif // SESSION_H
