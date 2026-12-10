#include "SqpEligibilityWidget.h"
#include "../Theme.h"
#include "../../db/DatabaseManager.h"
#include "../../utils/ReportGenerator.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QProgressBar>
#include <QPushButton>
#include <QFileDialog>
#include <QMessageBox>
#include <QShowEvent>

SqpEligibilityWidget::SqpEligibilityWidget(QWidget *parent) : QWidget(parent) {
    QVBoxLayout *lay = new QVBoxLayout(this);
    lay->setContentsMargins(15, 15, 15, 15);
    lay->setSpacing(10);

    QLabel *title = new QLabel("<h2>1.1 &nbsp;SQP Eligibility Monitor</h2>");
    title->setStyleSheet(Theme::TITLE_STYLE);
    lay->addWidget(title);
    QLabel *legal = new QLabel("<b>SQP</b> &nbsp;·&nbsp; INFCIRC/153 para. 37; GOV/INF/276/Mod.1");
    legal->setStyleSheet("color: #003366; font-size: 9pt;");
    lay->addWidget(legal);
    QLabel *desc = new QLabel("A State may keep a Small Quantities Protocol only while its nuclear material stays "
                              "within the quantity limits of para. 37 and no nuclear material is in a facility. "
                              "Utilisation of 80% or more is flagged so that action can be taken in time.");
    desc->setWordWrap(true);
    desc->setStyleSheet(Theme::SUBTITLE_STYLE);
    lay->addWidget(desc);

    QHBoxLayout *bar = new QHBoxLayout;
    bar->addWidget(new QLabel("<b>Holdings source:</b>"));
    comboSource = new QComboBox;
    comboSource->addItems({"Physical inventory (List of Inventory Items)", "SQP Initial Report holdings"});
    bar->addWidget(comboSource);
    bar->addStretch();
    QPushButton *btnRefresh = new QPushButton("Recalculate");
    btnRefresh->setStyleSheet(Theme::BTN_NEUTRAL);
    QPushButton *btnPdf = new QPushButton("Export PDF");
    btnPdf->setStyleSheet(Theme::BTN_DARK);
    for (QPushButton *b : {btnRefresh, btnPdf}) { b->setMinimumHeight(32); b->setCursor(Qt::PointingHandCursor); bar->addWidget(b); }
    lay->addLayout(bar);
    connect(comboSource, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SqpEligibilityWidget::refresh);
    connect(btnRefresh, &QPushButton::clicked, this, &SqpEligibilityWidget::refresh);
    connect(btnPdf, &QPushButton::clicked, this, &SqpEligibilityWidget::exportPDF);

    lblStatus = new QLabel;
    lblStatus->setAlignment(Qt::AlignCenter);
    lblStatus->setMinimumHeight(44);
    lay->addWidget(lblStatus);

    lblSummary = new QLabel;
    lblSummary->setStyleSheet("color: #555; font-size: 9pt;");
    lay->addWidget(lblSummary);

    table = new QTableWidget(0, 5);
    table->setHorizontalHeaderLabels({"Para. 37 category", "Counted as", "Holdings", "Limit", "Utilisation"});
    table->verticalHeader()->setVisible(false);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->setStyleSheet(Theme::TABLE_STYLE);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->setColumnWidth(2, 140);
    table->setColumnWidth(3, 90);
    table->setColumnWidth(4, 220);
    table->setFixedHeight(4 * 42 + 34);
    lay->addWidget(table);

    QLabel *wTitle = new QLabel("<b>Facility conditions and data notes</b>");
    wTitle->setStyleSheet("color: #003366; font-size: 10pt; margin-top: 6px;");
    lay->addWidget(wTitle);
    lblWarnings = new QLabel;
    lblWarnings->setWordWrap(true);
    lblWarnings->setTextFormat(Qt::RichText);
    lblWarnings->setStyleSheet("background-color: white; border: 1px solid #ccc; padding: 10px; color: #333;");
    lay->addWidget(lblWarnings);
    lay->addStretch();
}

void SqpEligibilityWidget::showEvent(QShowEvent *e) {
    QWidget::showEvent(e);
    refresh();
}

void SqpEligibilityWidget::refresh() {
    using namespace Safeguards;
    last = evaluateSqpEligibility(comboSource->currentIndex() == 0 ? HoldingsSource::PhysicalInventory
                                                                   : HoldingsSource::SqpInitialReport);
    QString colour = Theme::GREEN;
    if (last.state == EligibilityState::Approaching) colour = Theme::ORANGE;
    if (last.state == EligibilityState::NotEligible) colour = Theme::RED;
    lblStatus->setText(resultText(last).toUpper());
    lblStatus->setStyleSheet(QString("background-color: %1; color: white; font-size: 14pt; font-weight: bold;"
                                     " border-radius: 4px;").arg(colour));
    lblSummary->setText(QString("Source: %1 — %2 holding line(s) evaluated.").arg(last.source).arg(last.holdings));

    table->setRowCount(0);
    for (const EligibilityLine &l : last.lines) {
        const int r = table->rowCount();
        table->insertRow(r);
        table->setRowHeight(r, 42);
        table->setItem(r, 0, new QTableWidgetItem(l.category));
        table->setItem(r, 1, new QTableWidgetItem(l.basis));
        const int dec = l.unit == "kg" ? 4 : 4;
        table->setItem(r, 2, new QTableWidgetItem(QString("%1 %2").arg(QString::number(l.quantity, 'f', dec), l.unit)));
        table->setItem(r, 3, new QTableWidgetItem(QString("%1 %2").arg(l.limit).arg(l.unit)));
        QProgressBar *bar = new QProgressBar;
        bar->setRange(0, 100);
        bar->setValue(qMin(100, qRound(l.percent())));
        bar->setFormat(QString::number(l.percent(), 'f', 1) + " %");
        bar->setAlignment(Qt::AlignCenter);
        const QString c = l.percent() > 100 ? Theme::RED : (l.percent() >= 80 ? Theme::ORANGE : Theme::GREEN);
        bar->setStyleSheet(QString("QProgressBar { border: 1px solid #ccc; border-radius: 3px; background: white;"
                                   " margin: 8px; color: #003366; font-weight: bold; }"
                                   "QProgressBar::chunk { background-color: %1; }").arg(c));
        table->setCellWidget(r, 4, bar);
    }

    if (last.warnings.isEmpty()) {
        lblWarnings->setText("<span style='color:#27ae60; font-weight:bold;'>No facility registered with nuclear "
                             "material and no data issues found.</span>");
    } else {
        QString html = "<ul style='margin:0;'>";
        for (const QString &w : last.warnings) html += "<li>" + w.toHtmlEscaped() + "</li>";
        lblWarnings->setText(html + "</ul>");
    }
}

void SqpEligibilityWidget::exportPDF() {
    const QString fileName = QFileDialog::getSaveFileName(this, "Export Eligibility Assessment",
                                                          "SQP_Eligibility_Assessment.pdf", "PDF Files (*.pdf)");
    if (fileName.isEmpty()) return;
    ReportGenerator::RegisterReport rep;
    rep.title = "SQP Eligibility Assessment";
    rep.subtitle = "INFCIRC/153 para. 37 quantity limits; GOV/INF/276/Mod.1";
    rep.meta = {{"RESULT:", Safeguards::resultText(last)}, {"SOURCE:", last.source}};
    rep.columns = QStringList{"Category", "Counted as", "Holdings", "Limit", "Utilisation"};
    for (const auto &l : last.lines)
        rep.rows << QStringList{l.category, l.basis, QString("%1 %2").arg(QString::number(l.quantity, 'f', 4), l.unit),
                                QString("%1 %2").arg(l.limit).arg(l.unit), QString::number(l.percent(), 'f', 1) + " %"};
    rep.footnote = last.warnings.isEmpty() ? QString("No facility conditions or data issues recorded.")
                                           : "Notes: " + last.warnings.join(" ");
    if (ReportGenerator::generateRegister_PDF(fileName, rep)) {
        DatabaseManager::instance().logAudit("EXPORT", "SQP eligibility", Safeguards::resultText(last));
        QMessageBox::information(this, "Export", "The assessment was exported successfully.");
    } else {
        QMessageBox::critical(this, "Export", "The PDF could not be generated.");
    }
}
