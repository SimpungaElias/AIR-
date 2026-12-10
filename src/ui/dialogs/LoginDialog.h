#ifndef LOGINDIALOG_H
#define LOGINDIALOG_H

#include <QDialog>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>

class LoginDialog : public QDialog {
    Q_OBJECT

public:
    explicit LoginDialog(QWidget *parent = nullptr);
    
    QString getRole() const { return userRole; }
    int getUserId() const { return userId; }
    QString getUsername() const { return username; }

    QStringList getAssignedMBAs() const { return assignedMBAs; }

private slots:
    void attemptLogin();

private:
    void setupUI();
    void generateCaptcha();
    
    QLineEdit *txtUser;
    QLineEdit *txtPass;
    QLineEdit *txtCaptcha;
    QLabel *lblCaptchaDisplay;
    QLabel *lblError;
    QWidget *captchaContainer;

    int failedAttempts;
    QString currentCaptcha;
    
    // Result Data
    int userId = 0;
    QString username;
    QString userRole;
    QStringList assignedMBAs;
};

#endif // LOGINDIALOG_H
