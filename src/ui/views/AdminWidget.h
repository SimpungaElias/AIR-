#ifndef ADMINWIDGET_H
#define ADMINWIDGET_H

#include <QWidget>
#include <QTableWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QProgressBar>
#include <QListWidget>
#include <QGroupBox>
#include <QLabel>
#include <QVBoxLayout>
#include <QPushButton>

// Administration → User Management (Admin role only).
class AdminWidget : public QWidget {
    Q_OBJECT
public:
    explicit AdminWidget(QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *e) override;

private slots:
    void toggleAddForm();
    void validatePassword(const QString &pass);
    void saveUser();
    void deleteUser();
    void changeRole();
    void resetPassword();
    void editMBAs();

private:
    void setupUI();
    void setupListSection(QVBoxLayout *layout);
    void setupFormSection(QVBoxLayout *layout);
    void refreshList();
    void refreshMBAChoices();
    bool selectedUser(int &id, QString &username, QString &role);

    QTableWidget *userTable;
    QGroupBox *formGroup;
    QPushButton *btnAdd;

    // Form Fields
    QLineEdit *txtUser, *txtFirst, *txtLast, *txtEmail, *txtPass;
    QComboBox *comboRole;
    QLabel *lblRoleInfo;
    QListWidget *listMBAs;
    QProgressBar *passStrength;
    QLabel *lblStrengthMsg;
};

#endif // ADMINWIDGET_H
