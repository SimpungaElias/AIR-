#ifndef REAUTHDIALOG_H
#define REAUTHDIALOG_H

#include <QDialog>
#include <QLineEdit>
#include <QLabel>

// Zero Trust identity re-verification: the signed-in user must enter their own
// password again before a sensitive action (deletions, restores, role changes)
// is carried out. Failed attempts are written to the audit trail.
class ReauthDialog : public QDialog {
    Q_OBJECT
public:
    explicit ReauthDialog(const QString &actionDescription, QWidget *parent = nullptr);

    // Convenience: shows the dialog and returns true when identity was verified.
    static bool confirm(QWidget *parent, const QString &actionDescription);

private slots:
    void verify();

private:
    QLineEdit *txtPassword;
    QLabel *lblError;
    QString action;
    int failures = 0;
};

#endif // REAUTHDIALOG_H
