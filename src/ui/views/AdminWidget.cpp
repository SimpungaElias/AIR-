#include "AdminWidget.h"
#include "../Theme.h"
#include "../dialogs/ReauthDialog.h"
#include "../../core/Session.h"
#include "../../db/UserDatabaseManager.h"
#include "../../db/DatabaseManager.h"
#include <QHeaderView>
#include <QRegularExpression>
#include <QMessageBox>
#include <QInputDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QDialog>
#include <QDialogButtonBox>
#include <QShowEvent>

AdminWidget::AdminWidget(QWidget *parent) : QWidget(parent) {
    setupUI();
    refreshList();
}

void AdminWidget::showEvent(QShowEvent *e) {
    QWidget::showEvent(e);
    refreshList();
    refreshMBAChoices();
}

void AdminWidget::setupUI() {
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(10, 10, 10, 10);

    QLabel *title = new QLabel("<h2>User Management</h2>");
    title->setStyleSheet(Theme::TITLE_STYLE);
    mainLayout->addWidget(title);

    QLabel *roles = new QLabel(
        "<b>Admin</b> — full access, including users, backup/restore and settings &nbsp;·&nbsp; "
        "<b>SQP / CSA / AP Operator</b> — read-write, limited to the records, declarations and reports "
        "of that one agreement &nbsp;·&nbsp; "
        "<b>Inspector</b> — read-only: view all records, export reports");
    roles->setWordWrap(true);
    roles->setStyleSheet(Theme::SUBTITLE_STYLE);
    mainLayout->addWidget(roles);

    btnAdd = new QPushButton("+ Add new user");
    btnAdd->setStyleSheet("background-color: #ecf0f1; border: 1px solid #ccc; padding: 6px; font-weight: bold; color: #333;");
    btnAdd->setCursor(Qt::PointingHandCursor);
    connect(btnAdd, &QPushButton::clicked, this, &AdminWidget::toggleAddForm);
    mainLayout->addWidget(btnAdd);

    setupFormSection(mainLayout);
    setupListSection(mainLayout);
}

void AdminWidget::setupListSection(QVBoxLayout *layout) {
    userTable = new QTableWidget();
    userTable->setColumnCount(7);
    userTable->setHorizontalHeaderLabels({"ID", "Username", "Firstname", "Lastname", "Email", "Role", "Assigned MBAs"});
    userTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    userTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    userTable->setSelectionMode(QAbstractItemView::SingleSelection);
    userTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    userTable->setAlternatingRowColors(true);
    userTable->verticalHeader()->setVisible(false);

    QHBoxLayout *actions = new QHBoxLayout;
    QPushButton *btnRole = new QPushButton("Change Role");
    btnRole->setStyleSheet("background-color: #074282; color: white; font-weight: bold; padding: 6px 15px; border-radius: 4px; border: none;");
    QPushButton *btnMbas = new QPushButton("Assign MBAs");
    btnMbas->setStyleSheet("background-color: #074282; color: white; font-weight: bold; padding: 6px 15px; border-radius: 4px; border: none;");
    QPushButton *btnReset = new QPushButton("Reset Password");
    btnReset->setStyleSheet("background-color: #ecf0f1; color: #003366; font-weight: bold; padding: 6px 15px; border-radius: 4px; border: 1px solid #003366;");
    QPushButton *btnDel = new QPushButton("Delete Selected");
    btnDel->setStyleSheet("background-color: #c0392b; color: white; font-weight: bold; padding: 6px 15px; border-radius: 4px; border: none;");
    for (QPushButton *b : {btnRole, btnMbas, btnReset, btnDel}) { b->setCursor(Qt::PointingHandCursor); actions->addWidget(b); }
    actions->addStretch();
    connect(btnRole, &QPushButton::clicked, this, &AdminWidget::changeRole);
    connect(btnMbas, &QPushButton::clicked, this, &AdminWidget::editMBAs);
    connect(btnReset, &QPushButton::clicked, this, &AdminWidget::resetPassword);
    connect(btnDel, &QPushButton::clicked, this, &AdminWidget::deleteUser);

    layout->addWidget(userTable);
    layout->addLayout(actions);
}

void AdminWidget::setupFormSection(QVBoxLayout *layout) {
    formGroup = new QGroupBox("User Details");
    formGroup->setVisible(false);
    formGroup->setStyleSheet("QGroupBox { background-color: #f9f9f9; border: 1px solid #ccc; margin-top: 10px; padding: 10px; }");

    QGridLayout *grid = new QGridLayout(formGroup);
    grid->setSpacing(10);

    txtUser = new QLineEdit; grid->addWidget(new QLabel("Username:*"), 0, 0); grid->addWidget(txtUser, 0, 1);

    comboRole = new QComboBox;
    comboRole->addItems(Roles::all());
    comboRole->setCurrentText(Roles::CsaOperator);
    grid->addWidget(new QLabel("Role:*"), 0, 2); grid->addWidget(comboRole, 0, 3);
    lblRoleInfo = new QLabel(Roles::describe(Roles::CsaOperator));
    lblRoleInfo->setStyleSheet("font-size: 9pt; color: #666;");
    grid->addWidget(lblRoleInfo, 1, 3);
    connect(comboRole, &QComboBox::currentTextChanged, [this](const QString &r) { lblRoleInfo->setText(Roles::describe(r)); });

    txtFirst = new QLineEdit; grid->addWidget(new QLabel("Firstname:"), 2, 0); grid->addWidget(txtFirst, 2, 1);
    txtLast = new QLineEdit;  grid->addWidget(new QLabel("Lastname:"), 2, 2);  grid->addWidget(txtLast, 2, 3);
    txtEmail = new QLineEdit; grid->addWidget(new QLabel("Email:"), 3, 0);     grid->addWidget(txtEmail, 3, 1);

    txtPass = new QLineEdit; txtPass->setEchoMode(QLineEdit::Password);
    connect(txtPass, &QLineEdit::textChanged, this, &AdminWidget::validatePassword);
    grid->addWidget(new QLabel("Password:*"), 4, 0);
    grid->addWidget(txtPass, 4, 1);

    passStrength = new QProgressBar;
    passStrength->setRange(0, 100);
    passStrength->setValue(0);
    passStrength->setTextVisible(false);
    passStrength->setFixedHeight(5);
    lblStrengthMsg = new QLabel(UserDatabaseManager::passwordPolicyText());
    lblStrengthMsg->setWordWrap(true);
    lblStrengthMsg->setStyleSheet("font-size: 9px; color: #666;");
    QVBoxLayout *passLay = new QVBoxLayout;
    passLay->setSpacing(2);
    passLay->addWidget(passStrength);
    passLay->addWidget(lblStrengthMsg);
    grid->addLayout(passLay, 4, 2, 1, 2);

    listMBAs = new QListWidget;
    listMBAs->setSelectionMode(QAbstractItemView::MultiSelection);
    listMBAs->setMaximumHeight(90);
    grid->addWidget(new QLabel("Assign MBA(s):"), 5, 0);
    grid->addWidget(listMBAs, 5, 1, 1, 3);

    QPushButton *btnSave = new QPushButton("Save User");
    btnSave->setStyleSheet("background-color: #27ae60; color: white; font-weight: bold; padding: 8px;");
    connect(btnSave, &QPushButton::clicked, this, &AdminWidget::saveUser);
    grid->addWidget(btnSave, 6, 0, 1, 4, Qt::AlignRight);

    layout->addWidget(formGroup);
}

void AdminWidget::refreshMBAChoices() {
    const QStringList codes = DatabaseManager::instance().registeredMBAs();
    listMBAs->clear();
    listMBAs->addItems(codes);
    if (codes.isEmpty()) {
        QListWidgetItem *it = new QListWidgetItem("No MBAs registered — add them in CSA → 2.1 Facility & MBA Setup");
        it->setFlags(Qt::NoItemFlags);
        listMBAs->addItem(it);
    }
}

void AdminWidget::toggleAddForm() {
    formGroup->setVisible(!formGroup->isVisible());
    if (formGroup->isVisible()) refreshMBAChoices();
}

void AdminWidget::validatePassword(const QString &pass) {
    int score = 0;
    if (pass.length() >= 8) score += 20;
    if (pass.contains(QRegularExpression("[A-Z]"))) score += 20;
    if (pass.contains(QRegularExpression("[a-z]"))) score += 20;
    if (pass.contains(QRegularExpression("[0-9]"))) score += 20;
    if (pass.contains(QRegularExpression("[^a-zA-Z0-9]"))) score += 20;
    passStrength->setValue(score);
    QString color = "red";
    if (score >= 60) color = "orange";
    if (score == 100) color = "#27ae60";
    passStrength->setStyleSheet(QString("QProgressBar::chunk { background-color: %1; border-radius: 2px; }").arg(color));
}

void AdminWidget::saveUser() {
    if (txtUser->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, "Validation", "Username is required.");
        return;
    }
    if (!UserDatabaseManager::meetsPasswordPolicy(txtPass->text())) {
        QMessageBox::warning(this, "Weak Password", "Password does not meet the policy:\n" +
                             UserDatabaseManager::passwordPolicyText());
        return;
    }

    QMap<QString, QVariant> data;
    data["username"] = txtUser->text().trimmed();
    data["password"] = txtPass->text();
    data["firstname"] = txtFirst->text();
    data["lastname"] = txtLast->text();
    data["email"] = txtEmail->text();
    data["role"] = comboRole->currentText();

    QStringList mbas;
    for (auto *item : listMBAs->selectedItems()) mbas << item->text();

    if (UserDatabaseManager::instance().createUser(data, mbas)) {
        DatabaseManager::instance().logAudit("USER CREATE", "User management",
            QString("%1 (%2)").arg(data["username"].toString(), data["role"].toString()));
        QMessageBox::information(this, "Success", "User created successfully.");
        txtUser->clear(); txtPass->clear(); txtFirst->clear(); txtLast->clear(); txtEmail->clear();
        formGroup->setVisible(false);
        refreshList();
    } else {
        QMessageBox::critical(this, "Error", "Failed to create user. The username might already exist.");
    }
}

void AdminWidget::refreshList() {
    userTable->setRowCount(0);
    QSqlQuery q = UserDatabaseManager::instance().getAllUsers();
    while (q.next()) {
        int row = userTable->rowCount();
        userTable->insertRow(row);
        const int id = q.value("id").toInt();
        userTable->setItem(row, 0, new QTableWidgetItem(QString::number(id)));
        userTable->setItem(row, 1, new QTableWidgetItem(q.value("username").toString()));
        userTable->setItem(row, 2, new QTableWidgetItem(q.value("firstname").toString()));
        userTable->setItem(row, 3, new QTableWidgetItem(q.value("lastname").toString()));
        userTable->setItem(row, 4, new QTableWidgetItem(q.value("email").toString()));
        userTable->setItem(row, 5, new QTableWidgetItem(q.value("role").toString()));
        userTable->setItem(row, 6, new QTableWidgetItem(UserDatabaseManager::instance().getUserMBAs(id).join(", ")));
    }
}

bool AdminWidget::selectedUser(int &id, QString &username, QString &role) {
    const int row = userTable->currentRow();
    if (row < 0) {
        QMessageBox::warning(this, "Select User", "Please select a user first.");
        return false;
    }
    id = userTable->item(row, 0)->text().toInt();
    username = userTable->item(row, 1)->text();
    role = userTable->item(row, 5)->text();
    return true;
}

void AdminWidget::deleteUser() {
    int id; QString username, role;
    if (!selectedUser(id, username, role)) return;
    if (username == "admin") {
        QMessageBox::warning(this, "Action Denied", "The default administrator account cannot be deleted.");
        return;
    }
    if (username == Session::instance().username()) {
        QMessageBox::warning(this, "Action Denied", "You cannot delete your own account.");
        return;
    }
    if (QMessageBox::question(this, "Confirm", "Delete user " + username + "?") != QMessageBox::Yes) return;
    if (!ReauthDialog::confirm(this, "Delete user " + username)) return;
    if (UserDatabaseManager::instance().deleteUser(id)) {
        DatabaseManager::instance().logAudit("USER DELETE", "User management", username);
        refreshList();
    }
}

void AdminWidget::changeRole() {
    int id; QString username, role;
    if (!selectedUser(id, username, role)) return;
    bool ok = false;
    const QString newRole = QInputDialog::getItem(this, "Change Role",
        QString("New role for %1:").arg(username), Roles::all(), Roles::all().indexOf(role), false, &ok);
    if (!ok || newRole == role) return;
    if (role == Roles::Admin && UserDatabaseManager::instance().countUsersWithRole(Roles::Admin) <= 1) {
        QMessageBox::warning(this, "Action Denied", "At least one Admin account must remain.");
        return;
    }
    if (!ReauthDialog::confirm(this, QString("Change role of %1 from %2 to %3").arg(username, role, newRole))) return;
    if (UserDatabaseManager::instance().updateUserRole(id, newRole)) {
        DatabaseManager::instance().logAudit("ROLE CHANGE", "User management",
                                             QString("%1: %2 → %3").arg(username, role, newRole));
        refreshList();
        if (username == Session::instance().username())
            QMessageBox::information(this, "Role Changed", "Your new role applies at your next sign-in.");
    }
}

void AdminWidget::resetPassword() {
    int id; QString username, role;
    if (!selectedUser(id, username, role)) return;
    bool ok = false;
    const QString pass = QInputDialog::getText(this, "Reset Password",
        QString("New password for %1:\n%2").arg(username, UserDatabaseManager::passwordPolicyText()),
        QLineEdit::Password, QString(), &ok);
    if (!ok) return;
    if (!UserDatabaseManager::meetsPasswordPolicy(pass)) {
        QMessageBox::warning(this, "Weak Password", "Password does not meet the policy:\n" +
                             UserDatabaseManager::passwordPolicyText());
        return;
    }
    if (!ReauthDialog::confirm(this, "Reset password of " + username)) return;
    if (UserDatabaseManager::instance().changePassword(username, pass)) {
        DatabaseManager::instance().logAudit("PASSWORD RESET", "User management", username);
        QMessageBox::information(this, "Password Reset", "The password has been reset.");
    }
}

void AdminWidget::editMBAs() {
    int id; QString username, role;
    if (!selectedUser(id, username, role)) return;

    QDialog dlg(this);
    dlg.setWindowTitle("Assign MBAs");
    QVBoxLayout *l = new QVBoxLayout(&dlg);
    l->addWidget(new QLabel(QString("MBAs assigned to <b>%1</b>:").arg(username.toHtmlEscaped())));
    QListWidget *list = new QListWidget;
    const QStringList current = UserDatabaseManager::instance().getUserMBAs(id);
    QStringList codes = DatabaseManager::instance().registeredMBAs();
    for (const QString &c : current) if (!codes.contains(c)) codes << c;
    for (const QString &c : codes) {
        QListWidgetItem *it = new QListWidgetItem(c);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(current.contains(c) ? Qt::Checked : Qt::Unchecked);
        list->addItem(it);
    }
    l->addWidget(list);
    QDialogButtonBox *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    l->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    QStringList chosen;
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->checkState() == Qt::Checked) chosen << list->item(i)->text();
    if (UserDatabaseManager::instance().setUserMBAs(id, chosen)) {
        DatabaseManager::instance().logAudit("MBA ASSIGNMENT", "User management",
                                             QString("%1: %2").arg(username, chosen.join(", ")));
        refreshList();
    }
}
