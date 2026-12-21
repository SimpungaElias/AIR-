#ifndef SYSTEMSETTINGSWIDGET_H
#define SYSTEMSETTINGSWIDGET_H

#include <QWidget>
#include <QLabel>
#include <QComboBox>
#include <QLineEdit>
#include <QCheckBox>
#include <QDateEdit>

// Administration → System Settings: the State, the national authority (SSAC)
// and the safeguards agreements in force. Used for report headers and for the
// declaration calendar.
class SystemSettingsWidget : public QWidget {
    Q_OBJECT
public:
    explicit SystemSettingsWidget(QWidget *parent = nullptr);
signals:
    void settingsChanged();
private slots:
    void save();
private:
    void load();
    QComboBox *comboState;
    QLineEdit *txtAuthority, *txtFacility, *txtSqpDue;
    QLineEdit *txtExchangeKey = nullptr;
    QLabel *lblInstallation = nullptr;
    QComboBox *comboRegime;
    QCheckBox *chkAP, *chkApDate, *chkCsaDate;
    QDateEdit *dateApEif, *dateCsaEif;
    QLineEdit *txtVisit, *txtMail, *txtOfficial, *txtPhone, *txtEmail;
};

#endif
