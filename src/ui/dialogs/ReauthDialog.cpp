#include "ReauthDialog.h"
#include "../Theme.h"
#include "../../core/Session.h"
#include "../../db/UserDatabaseManager.h"
#include "../../db/DatabaseManager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>

ReauthDialog::ReauthDialog(const QString &actionDescription, QWidget *parent)
    : QDialog(parent), action(actionDescription) {
    setWindowTitle("Identity Re-verification");
    setModal(true);
    setMinimumWidth(380);
    setStyleSheet("QDialog { background-color: #f8f9fa; }");

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setSpacing(10);

    QLabel *lbl = new QLabel(QString("<b>Security verification required</b><br>"
                                     "Re-enter the password for <b>%1</b> to authorise:<br><i>%2</i>")
                             .arg(Session::instance().username().toHtmlEscaped(),
                                  actionDescription.toHtmlEscaped()));
    lbl->setWordWrap(true);
    lbl->setStyleSheet("color: #c0392b; font-size: 13px;");
    layout->addWidget(lbl);

    txtPassword = new QLineEdit(this);
    txtPassword->setEchoMode(QLineEdit::Password);
    txtPassword->setPlaceholderText("Your password");
    txtPassword->setStyleSheet("padding: 5px; font-size: 13px;");
    layout->addWidget(txtPassword);

    lblError = new QLabel;
    lblError->setStyleSheet("color: #c0392b; font-weight: bold;");
    layout->addWidget(lblError);

    QHBoxLayout *btnLayout = new QHBoxLayout();
    QPushButton *btnVerify = new QPushButton("Verify Identity");
    btnVerify->setStyleSheet("background-color: #003366; color: white; font-weight: bold; padding: 6px 12px;");
    btnVerify->setDefault(true);
    QPushButton *btnCancel = new QPushButton("Cancel");
    btnCancel->setStyleSheet("padding: 6px 12px;");
    btnLayout->addStretch();
    btnLayout->addWidget(btnCancel);
    btnLayout->addWidget(btnVerify);
    layout->addLayout(btnLayout);

    connect(btnVerify, &QPushButton::clicked, this, &ReauthDialog::verify);
    connect(txtPassword, &QLineEdit::returnPressed, this, &ReauthDialog::verify);
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
}

void ReauthDialog::verify() {
    if (UserDatabaseManager::instance().verifyPassword(Session::instance().username(), txtPassword->text())) {
        accept();
        return;
    }
    ++failures;
    txtPassword->clear();
    DatabaseManager::instance().logAudit("REAUTH FAILED", "Security", action);
    if (failures >= 3) {
        lblError->setText("Too many failed attempts. Action blocked.");
        reject();
        return;
    }
    lblError->setText(QString("Incorrect password (%1 of 3 attempts).").arg(failures));
}

bool ReauthDialog::confirm(QWidget *parent, const QString &actionDescription) {
    ReauthDialog dlg(actionDescription, parent);
    return dlg.exec() == QDialog::Accepted;
}
