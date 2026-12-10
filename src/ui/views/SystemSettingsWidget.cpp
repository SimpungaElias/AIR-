#include "SystemSettingsWidget.h"
#include "../Theme.h"
#include "../../db/DatabaseManager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QMessageBox>
#include <QSettings>
#include <QRegularExpressionValidator>

SystemSettingsWidget::SystemSettingsWidget(QWidget *parent) : QWidget(parent) {
    QVBoxLayout *lay = new QVBoxLayout(this);
    lay->setContentsMargins(15, 15, 15, 15);
    lay->setSpacing(10);

    QLabel *title = new QLabel("<h2>System Settings</h2>");
    title->setStyleSheet(Theme::TITLE_STYLE);
    lay->addWidget(title);
    QLabel *desc = new QLabel("These settings identify the State and the authority responsible for safeguards, and "
                              "define which agreements are in force. They appear on every report and drive the "
                              "declaration calendar.");
    desc->setWordWrap(true);
    desc->setStyleSheet(Theme::SUBTITLE_STYLE);
    lay->addWidget(desc);

    QGroupBox *org = new QGroupBox("State and Authority");
    org->setStyleSheet(Theme::GB_STYLE);
    QGridLayout *g1 = new QGridLayout(org);
    g1->setHorizontalSpacing(12); g1->setVerticalSpacing(10);
    comboState = new QComboBox;
    Theme::populateCountryCombo(comboState);
    txtAuthority = new QLineEdit;
    txtAuthority->setPlaceholderText("State system of accounting for and control (SSAC) / regulatory body");
    txtFacility = new QLineEdit;
    txtFacility->setPlaceholderText("Pre-filled on ICR, LII, NLI, MBR and GL report headers");
    g1->addWidget(new QLabel("State:"), 0, 0);           g1->addWidget(comboState, 0, 1);
    g1->addWidget(new QLabel("Authority (SSAC):"), 1, 0); g1->addWidget(txtAuthority, 1, 1);
    g1->addWidget(new QLabel("Default facility:"), 2, 0); g1->addWidget(txtFacility, 2, 1);
    g1->setColumnStretch(1, 1);
    lay->addWidget(org);

    QGroupBox *agr = new QGroupBox("Safeguards Agreements in Force");
    agr->setStyleSheet(Theme::GB_STYLE);
    QGridLayout *g2 = new QGridLayout(agr);
    g2->setHorizontalSpacing(12); g2->setVerticalSpacing(10);
    comboRegime = new QComboBox;
    comboRegime->addItems({"CSA", "CSA with SQP"});
    comboRegime->setToolTip("CSA: full INFCIRC/153 reporting (monthly ICRs, MBR, PIL).\n"
                            "CSA with SQP: reporting reduced under the Small Quantities Protocol.");
    txtSqpDue = new QLineEdit;
    txtSqpDue->setPlaceholderText("MM-DD");
    txtSqpDue->setValidator(new QRegularExpressionValidator(QRegularExpression("^(0[1-9]|1[0-2])-(0[1-9]|[12][0-9]|3[01])$"), txtSqpDue));
    txtSqpDue->setMaximumWidth(90);
    chkAP = new QCheckBox("Additional Protocol (INFCIRC/540) in force");
    chkApDate = new QCheckBox("AP entry into force:");
    dateApEif = new QDateEdit(QDate::currentDate());
    dateApEif->setCalendarPopup(true);
    dateApEif->setDisplayFormat("yyyy-MM-dd");
    connect(chkApDate, &QCheckBox::toggled, dateApEif, &QDateEdit::setEnabled);

    g2->addWidget(new QLabel("Comprehensive Safeguards Agreement:"), 0, 0); g2->addWidget(comboRegime, 0, 1);
    g2->addWidget(new QLabel("SQP annual report due (MM-DD):"), 1, 0);
    QHBoxLayout *sqpLay = new QHBoxLayout;
    sqpLay->addWidget(txtSqpDue);
    QLabel *sqpNote = new QLabel("as agreed in the Subsidiary Arrangements");
    sqpNote->setStyleSheet("color: #666; font-size: 9pt;");
    sqpLay->addWidget(sqpNote);
    sqpLay->addStretch();
    g2->addLayout(sqpLay, 1, 1);
    g2->addWidget(chkAP, 2, 0, 1, 2);
    QHBoxLayout *apLay = new QHBoxLayout;
    apLay->addWidget(chkApDate);
    apLay->addWidget(dateApEif);
    apLay->addStretch();
    g2->addLayout(apLay, 3, 0, 1, 2);
    g2->setColumnStretch(1, 1);
    lay->addWidget(agr);

    QHBoxLayout *btns = new QHBoxLayout;
    btns->addStretch();
    QPushButton *btnSave = new QPushButton("Save Settings");
    btnSave->setStyleSheet(Theme::BTN_PRIMARY);
    btnSave->setMinimumHeight(32);
    btnSave->setCursor(Qt::PointingHandCursor);
    connect(btnSave, &QPushButton::clicked, this, &SystemSettingsWidget::save);
    btns->addWidget(btnSave);
    lay->addLayout(btns);
    lay->addStretch();

    load();
}

void SystemSettingsWidget::load() {
    QSettings s;
    const int idx = comboState->findData(s.value("Org/stateCode").toString());
    comboState->setCurrentIndex(idx);
    if (idx < 0) comboState->setEditText(QString());
    txtAuthority->setText(s.value("Org/authority").toString());
    txtFacility->setText(s.value("Org/facility").toString());
    comboRegime->setCurrentText(s.value("Org/regime", "CSA").toString());
    txtSqpDue->setText(s.value("Org/sqpAnnualDue", "01-31").toString());
    chkAP->setChecked(s.value("Org/apInForce", true).toBool());
    const QDate eif = QDate::fromString(s.value("Org/apEntryIntoForce").toString(), "yyyy-MM-dd");
    chkApDate->setChecked(eif.isValid());
    dateApEif->setEnabled(eif.isValid());
    if (eif.isValid()) dateApEif->setDate(eif);
}

void SystemSettingsWidget::save() {
    const int idx = comboState->findText(comboState->currentText());
    if (idx < 0) {
        QMessageBox::warning(this, "State Required", "Select the State from the list.");
        return;
    }
    if (!txtSqpDue->hasAcceptableInput()) {
        QMessageBox::warning(this, "Invalid Date", "Enter the SQP annual report due date as MM-DD, e.g. 01-31.");
        return;
    }
    QSettings s;
    const QString code = comboState->itemData(idx).toString();
    QString name = comboState->itemText(idx);
    name = name.mid(name.indexOf("— ") + 2);
    s.setValue("Org/stateCode", code);
    s.setValue("Org/stateName", name);
    s.setValue("Org/authority", txtAuthority->text().trimmed());
    s.setValue("Org/facility", txtFacility->text().trimmed());
    s.setValue("Org/regime", comboRegime->currentText());
    s.setValue("Org/sqpAnnualDue", txtSqpDue->text());
    s.setValue("Org/apInForce", chkAP->isChecked());
    s.setValue("Org/apEntryIntoForce", chkApDate->isChecked() ? dateApEif->date().toString("yyyy-MM-dd") : QString());
    DatabaseManager::instance().logAudit("SETTINGS", "System settings",
        QString("State %1, regime %2, AP %3").arg(code, comboRegime->currentText(), chkAP->isChecked() ? "yes" : "no"));
    QMessageBox::information(this, "Settings Saved", "The system settings have been saved.");
    emit settingsChanged();
}
