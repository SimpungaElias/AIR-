#include "ChangePasswordDialog.h"
#include "../../core/Session.h"
#include "../../db/UserDatabaseManager.h"
#include "../../db/DatabaseManager.h"
#include <QVBoxLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QMessageBox>

ChangePasswordDialog::ChangePasswordDialog(bool forced, QWidget *parent) : QDialog(parent) {
    setWindowTitle("Change Password");
    setModal(true);
    setMinimumWidth(420);

    QVBoxLayout *lay = new QVBoxLayout(this);
    lay->setContentsMargins(24, 20, 24, 20);
    lay->setSpacing(12);

    QLabel *header = new QLabel("<h3>Change Password</h3>");
    header->setStyleSheet("color: #003366;");
    lay->addWidget(header);

    if (forced) {
        QLabel *note = new QLabel("You are signed in with the default administrator password. "
                                  "Set a new password before continuing.");
        note->setWordWrap(true);
        note->setStyleSheet("color: #c0392b; font-weight: bold;");
        lay->addWidget(note);
    }

    QGridLayout *grid = new QGridLayout;
    txtCurrent = new QLineEdit; txtCurrent->setEchoMode(QLineEdit::Password);
    txtNew = new QLineEdit;     txtNew->setEchoMode(QLineEdit::Password);
    txtConfirm = new QLineEdit; txtConfirm->setEchoMode(QLineEdit::Password);
    grid->addWidget(new QLabel("Current password:"), 0, 0); grid->addWidget(txtCurrent, 0, 1);
    grid->addWidget(new QLabel("New password:"), 1, 0);     grid->addWidget(txtNew, 1, 1);
    grid->addWidget(new QLabel("Confirm new password:"), 2, 0); grid->addWidget(txtConfirm, 2, 1);
    lay->addLayout(grid);

    QLabel *policy = new QLabel(UserDatabaseManager::passwordPolicyText());
    policy->setWordWrap(true);
    policy->setStyleSheet("color: #666; font-size: 9pt;");
    lay->addWidget(policy);

    lblError = new QLabel;
    lblError->setWordWrap(true);
    lblError->setStyleSheet("color: #c0392b; font-weight: bold;");
    lay->addWidget(lblError);

    QHBoxLayout *btns = new QHBoxLayout;
    btns->addStretch();
    QPushButton *btnCancel = new QPushButton(forced ? "Sign Out" : "Cancel");
    btnCancel->setStyleSheet("padding: 6px 12px;");
    QPushButton *btnSave = new QPushButton("Save Password");
    btnSave->setStyleSheet("background-color: #0056b3; color: white; font-weight: bold; padding: 6px 14px; border-radius: 4px;");
    btnSave->setDefault(true);
    btns->addWidget(btnCancel);
    btns->addWidget(btnSave);
    lay->addLayout(btns);

    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(btnSave, &QPushButton::clicked, this, &ChangePasswordDialog::save);
}

void ChangePasswordDialog::save() {
    const QString user = Session::instance().username();
    if (!UserDatabaseManager::instance().verifyPassword(user, txtCurrent->text())) {
        lblError->setText("The current password is incorrect.");
        return;
    }
    if (txtNew->text() != txtConfirm->text()) {
        lblError->setText("The new passwords do not match.");
        return;
    }
    if (txtNew->text() == txtCurrent->text()) {
        lblError->setText("The new password must be different from the current one.");
        return;
    }
    if (!UserDatabaseManager::meetsPasswordPolicy(txtNew->text())) {
        lblError->setText("The new password does not meet the password policy.");
        return;
    }
    if (!UserDatabaseManager::instance().changePassword(user, txtNew->text())) {
        lblError->setText("The password could not be saved.");
        return;
    }
    DatabaseManager::instance().logAudit("PASSWORD CHANGE", "Security", "User changed own password");
    QMessageBox::information(this, "Password Changed", "Your password has been updated.");
    accept();
}
