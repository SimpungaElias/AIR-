#ifndef CHANGEPASSWORDDIALOG_H
#define CHANGEPASSWORDDIALOG_H

#include <QDialog>
#include <QLineEdit>
#include <QLabel>

class ChangePasswordDialog : public QDialog {
    Q_OBJECT
public:
    // When 'forced' is true the dialog explains that the default password must
    // be replaced before the system can be used.
    explicit ChangePasswordDialog(bool forced, QWidget *parent = nullptr);

private slots:
    void save();

private:
    QLineEdit *txtCurrent, *txtNew, *txtConfirm;
    QLabel *lblError;
};

#endif // CHANGEPASSWORDDIALOG_H
