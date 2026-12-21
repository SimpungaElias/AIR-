#include "HomeWidget.h"
#include "../../db/DatabaseManager.h"
#include <QHeaderView>
#include <QSqlQuery>
#include <QCryptographicHash> // <--- REQUIRED
#include <QColor>
#include <QVBoxLayout>
#include <QLabel>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QtMath>
#include <QFrame>
#include <QSettings>
#include "../Theme.h"
#include "../UiHelpers.h"
#include "../../core/Safeguards.h"
#include "../../core/Session.h"
#include "../../modules/ModuleSpec.h"
#include "RegulatorFormWidget.h"
#include "../../core/Submissions.h"

HomeWidget::HomeWidget(QWidget *parent) : QWidget(parent) {
    setupUI();
    refreshData();
}

void HomeWidget::setupUI() {
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(10, 10, 10, 10);
    mainLayout->setSpacing(15);

    // --- 0. Status cards: integrity, upcoming declarations, agreements ---
    QHBoxLayout *cards = new QHBoxLayout;
    cards->setSpacing(12);
    auto makeCard = [&](const QString &heading, QLabel *&body) -> QLabel* {
        QFrame *card = new QFrame;
        card->setObjectName("HomeCard");
        card->setStyleSheet("QFrame#HomeCard { background-color: white; border: 2px solid #003366; border-radius: 4px; }");
        QVBoxLayout *l = new QVBoxLayout(card);
        l->setContentsMargins(12, 8, 12, 10);
        l->setSpacing(4);
        QLabel *h = new QLabel(heading);
        h->setStyleSheet("color: #003366; font-weight: bold; font-size: 10pt; border: none;");
        body = new QLabel;
        body->setTextFormat(Qt::RichText);
        body->setWordWrap(true);
        body->setStyleSheet("border: none; color: #333;");
        body->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        l->addWidget(h);
        l->addWidget(body, 1);
        cards->addWidget(card, 1);
        return h;
    };
    makeCard("Data Integrity", cardIntegrity);
    makeCard("Upcoming Declarations", cardDeadlines);
    headAgreements = makeCard("Safeguards Agreements", cardAgreements);
    mainLayout->addLayout(cards);

    // --- Register overview, shown to SQP and AP operators ---
    overviewSection = new QWidget;
    QVBoxLayout *ov = new QVBoxLayout(overviewSection);
    ov->setContentsMargins(0, 0, 0, 0);
    overviewHeader = new QLabel;
    overviewHeader->setStyleSheet("color: #003366;");
    overviewHeader->setAlignment(Qt::AlignCenter);
    ov->addWidget(overviewHeader);
    overviewTable = new QTableWidget(0, 4);
    overviewTable->setHorizontalHeaderLabels({"No.", "Register / Declaration", "Records", "Last change"});
    overviewTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    overviewTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    overviewTable->verticalHeader()->setVisible(false);
    overviewTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    overviewTable->setSelectionMode(QAbstractItemView::NoSelection);
    overviewTable->setAlternatingRowColors(true);
    overviewTable->setStyleSheet("QHeaderView::section { background-color: #f0f0f0; font-weight: bold; border: 1px solid #ccc; }"
                                 "QTableWidget { border: 1px solid #ccc; }");
    ov->addWidget(overviewTable, 1);
    mainLayout->addWidget(overviewSection, 1);

    // --- Regulator (State Safeguards Inspector, Admin): ICR, PIR, MBR ---
    regulatorTabs = new QTabWidget;
    const Code10::Form forms[3] = {Code10::Form::ICR, Code10::Form::PIR, Code10::Form::MBR};
    for (int i = 0; i < 3; ++i) {
        regulatorForms[i] = new RegulatorFormWidget(forms[i], true);
        regulatorTabs->addTab(regulatorForms[i], QString("%1 — %2").arg(Code10::shortName(forms[i]),
                                                                        Code10::longName(forms[i])));
    }
    mainLayout->addWidget(regulatorTabs, 1);

    // --- Facility (CSA Operator): ICD, PIL, MBR ---
    facilityTabs = new QTabWidget;
    icdTable = makePreviewTable({"Line", "Date", "MBA", "Code", "Batch", "Items", "Element", "Material",
                                 "Increase (g)", "Decrease (g)", "Fissile (g)", "From / To", "KMP"});
    pilTable = makePreviewTable({"Item", "KMP", "Batch", "Material", "Element", "Element wt (g)",
                                 "Fissile (g)", "Pu (g)"});
    facilityMbrTable = makePreviewTable({"Line", "Entry", "Element", "Weight", "Unit", "Fissile", "Isotope"});
    for (QTableWidget *t : {icdTable, pilTable}) {
        t->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        t->horizontalHeader()->setStretchLastSection(true);
    }
    facilityTabs->addTab(icdTable, "ICD — Inventory Change Document");
    facilityTabs->addTab(pilTable, "PIL — Physical Inventory Listing");
    facilityTabs->addTab(facilityMbrTable, "MBR — Material Balance Report");
    mainLayout->addWidget(facilityTabs, 1);

    // --- CSA previews (Inspector): General Ledger and MBR ---
    csaSection = new QWidget;
    QVBoxLayout *csaLayout = new QVBoxLayout(csaSection);
    csaLayout->setContentsMargins(0, 0, 0, 0);
    csaLayout->setSpacing(15);
    mainLayout->addWidget(csaSection, 1);
    mainLayout = csaLayout;

    // --- 1. General Ledger Section ---
    QLabel *glHeader = new QLabel("<h2>General Ledger Preview</h2>");
    glHeader->setStyleSheet("color: #003366;");
    glHeader->setAlignment(Qt::AlignCenter);
    mainLayout->addWidget(glHeader);

    setupGLPreview(mainLayout);

    // --- 2. MBR Section ---
    QLabel *mbrHeader = new QLabel("<h2>Material Balance Preview</h2>");
    mbrHeader->setStyleSheet("color: #003366; margin-top: 20px;");
    mbrHeader->setAlignment(Qt::AlignCenter);
    mainLayout->addWidget(mbrHeader);

    tableMBR = new QTableWidget();
    tableMBR->setColumnCount(7); 
    tableMBR->setHorizontalHeaderLabels({"Line", "Entry", "Element", "Weight", "Unit", "Fissile", "Isotope"});
    UiHelpers::fitColumns(tableMBR);
    tableMBR->verticalHeader()->setVisible(false);
    tableMBR->setEditTriggers(QAbstractItemView::NoEditTriggers); 
    tableMBR->setAlternatingRowColors(true);
    tableMBR->setStyleSheet("QHeaderView::section { background-color: #f0f0f0; font-weight: bold; border: 1px solid #ccc; }"
                            "QTableWidget { border: 1px solid #ccc; }");
    
    mainLayout->addWidget(tableMBR);
}

QTableWidget *HomeWidget::makePreviewTable(const QStringList &headers) {
    QTableWidget *t = new QTableWidget(0, headers.size());
    t->setHorizontalHeaderLabels(headers);
    UiHelpers::fitColumns(t);
    t->verticalHeader()->setVisible(false);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionMode(QAbstractItemView::NoSelection);
    t->setAlternatingRowColors(true);
    t->setStyleSheet("QHeaderView::section { background-color: #f0f0f0; font-weight: bold; border: 1px solid #ccc; }"
                     "QTableWidget { border: 1px solid #ccc; }");
    return t;
}

void HomeWidget::setupGLPreview(QVBoxLayout *layout) {
    glTable = new QTableWidget;
    glTable->setColumnCount(16);
    glTable->verticalHeader()->setVisible(false);
    glTable->horizontalHeader()->setVisible(false);
    glTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    glTable->setAlternatingRowColors(true);

    glTable->insertRow(0); glTable->insertRow(1); glTable->insertRow(2);

    auto setH = [&](int r, int c, QString txt) {
        QTableWidgetItem *it = new QTableWidgetItem(txt);
        it->setTextAlignment(Qt::AlignCenter);
        it->setBackground(QColor("#e0e0e0")); 
        it->setFont(QFont("Arial", 8, QFont::Bold));
        glTable->setItem(r, c, it);
    };

    setH(0, 0, "Line"); glTable->setSpan(0, 0, 3, 1);
    setH(0, 1, "Date"); glTable->setSpan(0, 1, 3, 1);
    setH(0, 2, "Ref");  glTable->setSpan(0, 2, 3, 1);
    setH(0, 3, "Code"); glTable->setSpan(0, 3, 3, 1);
    setH(0, 4, "Items"); glTable->setSpan(0, 4, 3, 1);

    setH(0, 5, "Increases"); glTable->setSpan(0, 5, 1, 4);
    setH(0, 9, "Decreases"); glTable->setSpan(0, 9, 1, 4);
    setH(0, 13, "Inventory"); glTable->setSpan(0, 13, 1, 2);
    setH(0, 15, "Items"); glTable->setSpan(0, 15, 3, 1);

    setH(1, 5, "Rcpt"); glTable->setSpan(1, 5, 1, 2);
    setH(1, 7, "Oth");  glTable->setSpan(1, 7, 1, 2);
    setH(1, 9, "Ship"); glTable->setSpan(1, 9, 1, 2);
    setH(1, 11, "Oth"); glTable->setSpan(1, 11, 1, 2);
    setH(1, 13, "Bal"); glTable->setSpan(1, 13, 1, 2);

    for(int i : {5, 7, 9, 11, 13}) setH(2, i, "U");
    for(int i : {6, 8, 10, 12, 14}) setH(2, i, "235");

    glTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    glTable->setColumnWidth(0, 30); 

    layout->addWidget(glTable);
}

void HomeWidget::refreshCards() {
    const Session &session = Session::instance();
    // Empty for Admin / Inspector; the State Safeguards Inspector follows the CSA.
    const QString agreement = session.isSsi() ? Agreements::CSA : session.operatorAgreement();

    // Integrity: operators see the records of their agreement; the audit
    // chain status is shown to the administrator only.
    const int tampered = DatabaseManager::instance().countTamperedRecords(agreement);
    QString integ;
    if (session.canViewAudit()) {
        const AuditChainStatus chain = DatabaseManager::instance().verifyAuditChain();
        integ += chain.intact
            ? QString("<span style='color:#27ae60; font-weight:bold;'>&#10004; Audit chain verified</span> (%1 entries)").arg(chain.entries)
            : QString("<span style='color:#c0392b; font-weight:bold;'>&#10008; Audit chain broken at entry #%1</span>").arg(chain.firstBrokenId);
        integ += "<br>";
    }
    if (!agreement.isEmpty()) integ += QString("<b>%1 records</b><br>").arg(agreement);
    integ += tampered == 0
        ? QString("<span style='color:#27ae60; font-weight:bold;'>&#10004; All signed records verified</span>")
        : QString("<span style='color:#c0392b; font-weight:bold;'>&#10008; %1 record(s) altered outside AIR</span>").arg(tampered);
    // Submissions to the regulatory body: what waits for the reviewer, and
    // what came back to the operator.
    if (session.canReview()) {
        const int waiting = Submissions::countWithStatus({Submissions::Status::Submitted, Submissions::Status::UnderReview});
        const int toSend = Submissions::countWithStatus({Submissions::Status::Accepted});
        integ += QString("<br><b>Regulatory review:</b> %1").arg(waiting == 0 && toSend == 0
            ? QString("<span style='color:#27ae60;'>nothing waiting</span>")
            : QString("<span style='color:#e67e22; font-weight:bold;'>%1 to review</span>, %2 accepted to send to the IAEA")
                  .arg(waiting).arg(toSend));
    } else if (session.canWrite()) {
        const QString a = session.operatorAgreement();
        const int returned = Submissions::countWithStatus({Submissions::Status::Returned}, a);
        const int inReview = Submissions::countWithStatus({Submissions::Status::Submitted, Submissions::Status::UnderReview}, a);
        integ += QString("<br><b>Submissions:</b> %1%2 with the regulatory body")
                     .arg(returned ? QString("<span style='color:#c0392b; font-weight:bold;'>%1 returned to you</span>, ")
                                         .arg(returned) : QString())
                     .arg(inReview);
    }
    cardIntegrity->setText(integ);

    // Deadlines
    const QList<Safeguards::Obligation> next = Safeguards::upcomingObligations(QDate::currentDate(), 3, agreement);
    if (next.isEmpty()) {
        cardDeadlines->setText("<span style='color:#27ae60;'>No outstanding declarations.</span>");
    } else {
        QString html;
        for (const Safeguards::Obligation &o : next) {
            const Safeguards::ObligationStatus st = Safeguards::statusOf(o);
            QString colour = "#0056b3";
            if (st == Safeguards::ObligationStatus::Overdue) colour = "#c0392b";
            else if (st == Safeguards::ObligationStatus::DueSoon) colour = "#e67e22";
            html += QString("<span style='color:%1; font-weight:bold;'>%2</span> &nbsp;%3 — %4<br>")
                    .arg(colour, o.due.toString("yyyy-MM-dd"), o.agreement, o.title.toHtmlEscaped());
        }
        cardDeadlines->setText(html);
    }

    // Agreements
    QSettings s;
    const Safeguards::Regime regime = Safeguards::regime();
    const bool ap = s.value("Org/apInForce", true).toBool();
    QString agr = QString("<b>State:</b> %1<br>").arg(Theme::stateName().isEmpty()
                     ? QString("<span style='color:#e67e22;'>not set — see System Settings</span>")
                     : Theme::stateName().toHtmlEscaped());
    headAgreements->setText(agreement.isEmpty() ? QStringLiteral("Safeguards Agreements")
                                                : QString("%1 Status").arg(agreement));
    if (agreement == Agreements::RS) {
        headAgreements->setText(QStringLiteral("Radioactive Sources"));
        agr += "<b>Your role:</b> Source Licensee — licences, sealed sources, movements, import/export, "
               "incidents and the annual inventory (4.1–4.7), submitted to the regulatory body";
        cardAgreements->setText(agr);
        return;
    }
    if (agreement == Agreements::AP) {
        agr += QString("<b>Additional Protocol:</b> %1<br>").arg(ap ? "in force" : "not in force");
        agr += "<b>Your role:</b> AP Operator — Article 2 declarations (3.1–3.12)";
        cardAgreements->setText(agr);
        return;
    }
    if (session.isSsi()) {
        agr += QString("<b>Regime:</b> %1<br>").arg(Safeguards::regimeText(regime));
        agr += "<b>Your role:</b> State Safeguards Inspector (regulatory body) — reviews the operators' submissions "
               "(Regulatory Review) and the State's ICR, PIR and MBR to the IAEA, built from the facilities' ICD, PIL and MBR";
        cardAgreements->setText(agr);
        return;
    }
    if (agreement == Agreements::CSA) {
        agr += QString("<b>Regime:</b> %1<br>").arg(Safeguards::regimeText(regime));
        agr += "<b>Your role:</b> CSA Operator (facility) — nuclear material accountancy: ICD, PIL, MBR and "
               "the other CSA records (2.1–2.10)";
        cardAgreements->setText(agr);
        return;
    }
    if (agreement != Agreements::SQP) {
        agr += QString("<b>Regime:</b> %1<br>").arg(Safeguards::regimeText(regime));
        agr += QString("<b>AP:</b> %1").arg(ap ? "in force" : "not in force");
    } else {
        agr += QString("<b>SQP:</b> %1").arg(Safeguards::sqpInForce() ? Safeguards::regimeText(regime)
                                                                      : QString("not in force (full CSA reporting)"));
    }
    if (Safeguards::sqpInForce() || agreement == Agreements::SQP) {
        const auto res = Safeguards::evaluateSqpEligibility(Safeguards::HoldingsSource::PhysicalInventory);
        QString colour = "#27ae60";
        if (res.state == Safeguards::EligibilityState::Approaching) colour = "#e67e22";
        if (res.state == Safeguards::EligibilityState::NotEligible) colour = "#c0392b";
        agr += QString("<br><span style='color:%1; font-weight:bold;'>%2</span>")
               .arg(colour, Safeguards::resultText(res));
    }
    cardAgreements->setText(agr);
}

void HomeWidget::refreshOverview(const QString &agreement) {
    overviewHeader->setText(QString("<h2>%1 Registers and Declarations</h2>")
                            .arg(agreement == Agreements::SQP ? "Small Quantities Protocol"
                                 : agreement == Agreements::RS ? "Radioactive Sources" : "Additional Protocol"));
    overviewTable->setRowCount(0);
    for (const QString &key : ModuleCatalog::keys()) {
        const ModuleSpec spec = ModuleCatalog::spec(key);
        if (spec.agreement != agreement) continue;
        const QList<SafeguardsRecord> recs = DatabaseManager::instance().getRecords(key);
        QString last;
        for (const SafeguardsRecord &r : recs) {
            const QString t = r.updatedAt.isEmpty() ? r.createdAt : r.updatedAt;
            if (t > last) last = t;
        }
        const int row = overviewTable->rowCount();
        overviewTable->insertRow(row);
        overviewTable->setItem(row, 0, new QTableWidgetItem(spec.code));
        overviewTable->setItem(row, 1, new QTableWidgetItem(spec.title));
        QTableWidgetItem *count = new QTableWidgetItem(QString::number(recs.size()));
        count->setTextAlignment(Qt::AlignCenter);
        if (recs.isEmpty()) count->setForeground(QColor("#e67e22"));
        overviewTable->setItem(row, 2, count);
        overviewTable->setItem(row, 3, new QTableWidgetItem(last.isEmpty() ? QStringLiteral("—") : last));
    }
}

void HomeWidget::refreshData() {
    refreshCards();
    // What the Home page shows below the cards:
    //   SQP / AP operator          — overview of their registers
    //   CSA operator (facility)    — the facility's ICD, PIL and MBR
    //   State Safeguards Inspector — the regulator's ICR, PIR and MBR
    //   Admin                      — the regulator's ICR, PIR and MBR
    //   Inspector (IAEA)           — General Ledger and MBR previews
    const Session &session = Session::instance();
    const QString agreement = session.operatorAgreement();
    const bool regulator = session.canViewRegulatorReports();
    const bool facility = agreement == Agreements::CSA;
    const bool overview = !agreement.isEmpty() && !facility;
    overviewSection->setVisible(overview);
    regulatorTabs->setVisible(regulator);
    facilityTabs->setVisible(facility);
    csaSection->setVisible(!overview && !regulator && !facility && session.canView(Agreements::CSA));
    if (overview) { refreshOverview(agreement); return; }
    if (regulator) {
        for (RegulatorFormWidget *f : regulatorForms) f->refresh();
        return;
    }
    if (facility) { refreshFacility(); return; }
    // ==========================================
    // 1. REFRESH GENERAL LEDGER (WITH TAMPER CHECK)
    // ==========================================
    glTable->setRowCount(3); 
    balU = 0; balU235 = 0; balItems = 0; lineCounter = 1;

    QSqlQuery qGL = DatabaseManager::instance().getManualLedgerEntries();
    while(qGL.next()) {
        int r = glTable->rowCount();
        glTable->insertRow(r);

        QString date = qGL.value("date").toString();
        QString ref = qGL.value("ref").toString();
        QString code = qGL.value("code").toString();
        QString type = qGL.value("type").toString();
        double u = qGL.value("u_weight").toDouble();
        double u235 = qGL.value("u235_weight").toDouble();
        int items = qGL.value("items").toInt();
        QString storedHash = qGL.value("signature").toString();

        // 1A. Security Validation Check
        QString rawGL = QString("%1|%2|%3|%4|%5|%6|%7")
            .arg(date).arg(ref).arg(code).arg(type)
            .arg(u, 0, 'f', 4).arg(u235, 0, 'f', 4).arg(items);
        QString calcHash = QCryptographicHash::hash(rawGL.toUtf8(), QCryptographicHash::Sha256).toHex();
        
        bool isTampered = (!storedHash.isEmpty() && storedHash != calcHash);

        if(type == "Receipt") {
            balU += u; balU235 += u235; balItems += items;
        } else if (type == "Shipment") {
            balU -= u; balU235 -= u235; balItems -= items; 
        } else if (type == "Other Increase") {
            balU += u; balU235 += u235; 
        } else if (type == "Other Decrease" || type == "Nuclear Loss") {
            balU -= u; balU235 -= u235; 
        } else if (type == "PIL (Set Balance)") {
            if(lineCounter == 1 && balU == 0) { 
                balU = u; balU235 = u235; balItems = items;
            }
        }

        auto setC = [&](int c, QString t) {
            QTableWidgetItem *item = new QTableWidgetItem(t);
            // If tampered, color the cell RED
            if (isTampered) {
                item->setBackground(QColor("#ffcdd2")); // Light Red
                item->setForeground(QColor("red"));
                item->setToolTip("SECURITY ALERT: Row data altered outside application!");
            }
            glTable->setItem(r, c, item);
        };

        setC(0, QString::number(lineCounter++));
        setC(1, date);
        setC(2, ref);
        setC(3, isTampered ? "TAMPERED" : code); // Display warning
        
        QString displayItems = "";
        if(type == "Receipt" || type == "Shipment") {
             displayItems = (items > 0 ? QString::number(items) : "");
        }
        setC(4, displayItems);

        if(type == "Receipt") {
            setC(5, QString::number(u)); setC(6, QString::number(u235));
        } else if (type == "Other Increase") {
            setC(7, QString::number(u)); setC(8, QString::number(u235));
        } else if (type == "Shipment") {
            setC(9, QString::number(u)); setC(10, QString::number(u235));
        } else if (type == "Other Decrease" || type == "Nuclear Loss") {
            setC(11, QString::number(u)); setC(12, QString::number(u235));
        }

        QTableWidgetItem *b1 = new QTableWidgetItem(QString::number(balU));
        b1->setBackground(isTampered ? QColor("#ffcdd2") : QColor("#e8f5e9")); 
        glTable->setItem(r, 13, b1);
        
        QTableWidgetItem *b2 = new QTableWidgetItem(QString::number(balU235));
        b2->setBackground(isTampered ? QColor("#ffcdd2") : QColor("#e8f5e9")); 
        glTable->setItem(r, 14, b2);

        QTableWidgetItem *b3 = new QTableWidgetItem(QString::number(balItems));
        b3->setBackground(isTampered ? QColor("#ffcdd2") : QColor("#e8f5e9")); 
        glTable->setItem(r, 15, b3);
    }

    fillMbrPreview(tableMBR, 10);
}

void HomeWidget::fillMbrPreview(QTableWidget *table, int limit) {
    // ==========================================
    // 2. REFRESH MBR DATA (WITH TAMPER CHECK)
    // ==========================================
    if(table) {
        table->setRowCount(0);
        QSqlQuery qMBR = DatabaseManager::instance().getMBREntries(limit); 
        
        int line = 1;
        while(qMBR.next()) {
            int r = table->rowCount();
            table->insertRow(r);
            
            QString cont = qMBR.value("continuation").toString();
            QString name = qMBR.value("entry_name").toString();
            QString elem = qMBR.value("element").toString();
            double w = qMBR.value("weight").toDouble();
            QString unit = qMBR.value("unit").toString();
            double f = qMBR.value("fissile").toDouble();
            QString iso = qMBR.value("isotope").toString();
            QString rep = qMBR.value("report_no").toString();
            QString storedHash = qMBR.value("signature").toString();

            // 2A. Security Validation Check
            QString rawMBR = QString("%1|%2|%3|%4|%5|%6|%7|%8")
                .arg(cont).arg(name).arg(elem)
                .arg(w, 0, 'f', 4).arg(unit).arg(f, 0, 'f', 4).arg(iso).arg(rep);
                
            QString calcHash = QCryptographicHash::hash(rawMBR.toUtf8(), QCryptographicHash::Sha256).toHex();
            
            bool isTampered = (!storedHash.isEmpty() && storedHash != calcHash);

            auto setM = [&](int c, QString t) {
                QTableWidgetItem *item = new QTableWidgetItem(t);
                if (isTampered) {
                    item->setBackground(QColor("#ffcdd2")); 
                    item->setForeground(QColor("red"));
                    item->setToolTip("SECURITY ALERT: Row data altered outside application!");
                }
                table->setItem(r, c, item);
            };

            setM(0, QString::number(line++));
            setM(1, isTampered ? "TAMPER ALERT" : name);
            setM(2, elem);
            setM(3, QString::number(w, 'f', w == qRound(w) ? 0 : 2));
            setM(4, unit);
            setM(5, QString::number(f, 'f', f == qRound(f) ? 0 : 2));
            setM(6, iso);
        }
    }
}

void HomeWidget::refreshFacility() {
    auto put = [](QTableWidget *t, int r, int c, const QString &text, bool number = false) {
        QTableWidgetItem *it = new QTableWidgetItem(text);
        if (number) it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        t->setItem(r, c, it);
    };
    auto num = [](double v, int decimals = 2) {
        return v == 0 ? QString() : QString::number(v, 'f', v == qRound64(v) ? 0 : decimals);
    };

    // ICD: the facility's inventory changes, latest first.
    icdTable->setRowCount(0);
    QSqlQuery q = DatabaseManager::instance().getInventoryChanges();
    QList<QStringList> lines;
    while (q.next()) {
        lines.prepend({q.value("record_date").toString(), q.value("mba").toString(),
                       q.value("change_type").toString(), q.value("batch_number").toString(),
                       q.value("items_count").toInt() > 0 ? q.value("items_count").toString() : QString(),
                       q.value("element").toString().left(1), q.value("physical_form").toString(),
                       num(q.value("increase_u").toDouble()), num(q.value("decrease_u").toDouble()),
                       num(q.value("weight_u235").toDouble(), 3), q.value("description").toString(),
                       q.value("kmp").toString()});
    }
    const int total = lines.size();
    for (int i = 0; i < lines.size() && i < 50; ++i) {
        icdTable->insertRow(i);
        put(icdTable, i, 0, QString::number(total - i), true);
        for (int c = 0; c < lines[i].size(); ++c) put(icdTable, i, c + 1, lines[i][c], c == 4 || (c >= 7 && c <= 9));
    }

    // PIL: items in the physical inventory listing.
    pilTable->setRowCount(0);
    QSqlQuery l = DatabaseManager::instance().getLIIEntries();
    int row = 0;
    while (l.next()) {
        pilTable->insertRow(row);
        put(pilTable, row, 0, QString::number(row + 1), true);
        put(pilTable, row, 1, l.value("kmp").toString());
        put(pilTable, row, 2, l.value("batch").toString());
        put(pilTable, row, 3, l.value("desc").toString());
        put(pilTable, row, 4, l.value("element").toString().left(1));
        put(pilTable, row, 5, num(l.value("weight_elem").toDouble()), true);
        put(pilTable, row, 6, num(l.value("weight_fissile").toDouble(), 3), true);
        put(pilTable, row, 7, num(l.value("weight_pu").toDouble()), true);
        ++row;
    }

    // MBR: the facility's material balance report.
    fillMbrPreview(facilityMbrTable, 0);
}
