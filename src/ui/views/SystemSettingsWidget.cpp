#include "SystemSettingsWidget.h"
#include "../Theme.h"
#include "../../db/DatabaseManager.h"
#include "../../core/Safeguards.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QCheckBox>
#include "../../core/Submissions.h"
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
    txtFacility->setPlaceholderText("Pre-filled on ICD, PIL, NLI, MBR and GL report headers");
    g1->addWidget(new QLabel("State:"), 0, 0);           g1->addWidget(comboState, 0, 1);
    g1->addWidget(new QLabel("Authority (SSAC):"), 1, 0); g1->addWidget(txtAuthority, 1, 1);
    g1->addWidget(new QLabel("Default facility:"), 2, 0); g1->addWidget(txtFacility, 2, 1);
    g1->setColumnStretch(1, 1);
    lay->addWidget(org);

    // Part 1 of the IAEA reporting forms (IAEA Services Series 22, App. 2 and 3)
    QGroupBox *sra = new QGroupBox("SRA Contact Details (Part 1 of IAEA reports)");
    sra->setStyleSheet(Theme::GB_STYLE);
    QGridLayout *g3 = new QGridLayout(sra);
    g3->setHorizontalSpacing(12); g3->setVerticalSpacing(10);
    txtVisit = new QLineEdit;    txtVisit->setPlaceholderText("Street, building, city");
    txtMail = new QLineEdit;     txtMail->setPlaceholderText("P.O. Box, city, country");
    txtOfficial = new QLineEdit; txtOfficial->setPlaceholderText("Name and title of the responsible official");
    txtPhone = new QLineEdit;    txtPhone->setPlaceholderText("+000 000 000 000");
    txtEmail = new QLineEdit;    txtEmail->setPlaceholderText("safeguards@authority.example");
    g3->addWidget(new QLabel("Visiting address:"), 0, 0);     g3->addWidget(txtVisit, 0, 1);
    g3->addWidget(new QLabel("Mailing address:"), 0, 2);      g3->addWidget(txtMail, 0, 3);
    g3->addWidget(new QLabel("Responsible official:"), 1, 0); g3->addWidget(txtOfficial, 1, 1);
    g3->addWidget(new QLabel("Telephone:"), 1, 2);            g3->addWidget(txtPhone, 1, 3);
    g3->addWidget(new QLabel("Email:"), 2, 0);                g3->addWidget(txtEmail, 2, 1);
    g3->setColumnStretch(1, 1); g3->setColumnStretch(3, 1);
    lay->addWidget(sra);

    QGroupBox *agr = new QGroupBox("Safeguards Agreements in Force");
    agr->setStyleSheet(Theme::GB_STYLE);
    QGridLayout *g2 = new QGridLayout(agr);
    g2->setHorizontalSpacing(12); g2->setVerticalSpacing(10);
    comboRegime = new QComboBox;
    comboRegime->addItems({Safeguards::regimeSetting(Safeguards::Regime::CSA),
                           Safeguards::regimeSetting(Safeguards::Regime::SqpModified),
                           Safeguards::regimeSetting(Safeguards::Regime::SqpOriginal)});
    comboRegime->setToolTip("CSA: full INFCIRC/153 reporting (monthly ICRs, MBR, PIL).\n"
                            "Modified SQP (GOV/INF/276/Mod.1): initial report and annual updates, LOF information,\n"
                            "  notification of a decision to construct a facility, inspections possible.\n"
                            "Original SQP (1974 text): annual export/import reports; design information\n"
                            "  180 days before nuclear material is introduced into a facility.");
    chkCsaDate = new QCheckBox("Entry into force of the CSA / modified SQP:");
    chkCsaDate->setToolTip("Sets the due dates of the initial report (30 days after the end of that month)\n"
                           "and of design and LOF information for existing facilities (60 days).");
    dateCsaEif = new QDateEdit(QDate::currentDate());
    dateCsaEif->setCalendarPopup(true);
    dateCsaEif->setDisplayFormat("yyyy-MM-dd");
    connect(chkCsaDate, &QCheckBox::toggled, dateCsaEif, &QDateEdit::setEnabled);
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
    QHBoxLayout *csaLay = new QHBoxLayout;
    csaLay->addWidget(chkCsaDate);
    csaLay->addWidget(dateCsaEif);
    csaLay->addStretch();
    g2->addLayout(csaLay, 1, 0, 1, 2);
    g2->addWidget(new QLabel("SQP annual reports due (MM-DD):"), 2, 0);
    QHBoxLayout *sqpLay = new QHBoxLayout;
    sqpLay->addWidget(txtSqpDue);
    QLabel *sqpNote = new QLabel("as agreed in the Subsidiary Arrangements");
    sqpNote->setStyleSheet("color: #666; font-size: 9pt;");
    sqpLay->addWidget(sqpNote);
    sqpLay->addStretch();
    g2->addLayout(sqpLay, 2, 1);
    g2->addWidget(chkAP, 3, 0, 1, 2);
    QHBoxLayout *apLay = new QHBoxLayout;
    apLay->addWidget(chkApDate);
    apLay->addWidget(dateApEif);
    apLay->addStretch();
    g2->addLayout(apLay, 4, 0, 1, 2);
    g2->setColumnStretch(1, 1);
    lay->addWidget(agr);

    // Operators and the regulatory body on different computers exchange
    // signed files; the key seals them (HMAC-SHA256).
    QGroupBox *exch = new QGroupBox("Data Exchange with the Regulatory Body");
    exch->setStyleSheet(Theme::GB_STYLE);
    QGridLayout *gx = new QGridLayout(exch);
    txtExchangeKey = new QLineEdit;
    txtExchangeKey->setEchoMode(QLineEdit::Password);
    txtExchangeKey->setPlaceholderText("The same key on the regulatory body's and the operators' computers");
    QCheckBox *showKey = new QCheckBox("Show");
    connect(showKey, &QCheckBox::toggled, this, [this](bool on) {
        txtExchangeKey->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
    });
    gx->addWidget(new QLabel("Exchange key:"), 0, 0);
    gx->addWidget(txtExchangeKey, 0, 1);
    gx->addWidget(showKey, 0, 2);
    lblInstallation = new QLabel;
    lblInstallation->setStyleSheet("color: #666; font-size: 9pt;");
    lblInstallation->setWordWrap(true);
    gx->addWidget(lblInstallation, 1, 0, 1, 3);
    gx->setColumnStretch(1, 1);
    lay->addWidget(exch);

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
    txtExchangeKey->setText(QSettings().value("Exchange/key").toString());
    lblInstallation->setText(QString("This computer: <b>%1</b>. The regulatory body gives the exchange key to each "
                                     "operator; exchange files (.airx) sealed with another key, or changed on the way, "
                                     "are refused. Leave it empty only when everyone works on this computer.")
                                 .arg(Submissions::installationId()));
    QSettings s;
    const int idx = comboState->findData(s.value("Org/stateCode").toString());
    comboState->setCurrentIndex(idx);
    if (idx < 0) comboState->setEditText(QString());
    txtAuthority->setText(s.value("Org/authority").toString());
    txtFacility->setText(s.value("Org/facility").toString());
    comboRegime->setCurrentText(Safeguards::regimeSetting(Safeguards::regime()));
    const QDate csaEif = QDate::fromString(s.value("Org/csaEntryIntoForce").toString(), "yyyy-MM-dd");
    chkCsaDate->setChecked(csaEif.isValid());
    dateCsaEif->setEnabled(csaEif.isValid());
    if (csaEif.isValid()) dateCsaEif->setDate(csaEif);
    txtVisit->setText(s.value("Org/sraVisitAddress").toString());
    txtMail->setText(s.value("Org/sraMailAddress").toString());
    txtOfficial->setText(s.value("Org/sraOfficial").toString());
    txtPhone->setText(s.value("Org/sraPhone").toString());
    txtEmail->setText(s.value("Org/sraEmail").toString());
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
    s.setValue("Org/csaEntryIntoForce", chkCsaDate->isChecked() ? dateCsaEif->date().toString("yyyy-MM-dd") : QString());
    s.setValue("Org/sraVisitAddress", txtVisit->text().trimmed());
    s.setValue("Org/sraMailAddress", txtMail->text().trimmed());
    s.setValue("Org/sraOfficial", txtOfficial->text().trimmed());
    s.setValue("Org/sraPhone", txtPhone->text().trimmed());
    s.setValue("Org/sraEmail", txtEmail->text().trimmed());
    s.setValue("Org/sqpAnnualDue", txtSqpDue->text());
    s.setValue("Org/apInForce", chkAP->isChecked());
    s.setValue("Org/apEntryIntoForce", chkApDate->isChecked() ? dateApEif->date().toString("yyyy-MM-dd") : QString());
    if (s.value("Exchange/key").toString() != txtExchangeKey->text()) {
        s.setValue("Exchange/key", txtExchangeKey->text());
        DatabaseManager::instance().logAudit("SETTINGS", "Data exchange", "Exchange key changed");
    }
    DatabaseManager::instance().logAudit("SETTINGS", "System settings",
        QString("State %1, regime %2, AP %3").arg(code, comboRegime->currentText(), chkAP->isChecked() ? "yes" : "no"));
    QMessageBox::information(this, "Settings Saved", "The system settings have been saved.");
    emit settingsChanged();
}
