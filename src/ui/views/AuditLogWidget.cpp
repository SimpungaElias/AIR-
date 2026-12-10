#include "AuditLogWidget.h"
#include "../Theme.h"
#include "../../utils/ReportGenerator.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QFileDialog>
#include <QMessageBox>
#include <QShowEvent>

AuditLogWidget::AuditLogWidget(QWidget *parent) : QWidget(parent) {
    QVBoxLayout *lay = new QVBoxLayout(this);
    lay->setContentsMargins(15, 15, 15, 15);
    lay->setSpacing(10);

    QLabel *title = new QLabel("<h2>Audit Trail</h2>");
    title->setStyleSheet(Theme::TITLE_STYLE);
    lay->addWidget(title);
    QLabel *desc = new QLabel("Every sign-in, change, deletion, export, backup and denied action is recorded here. "
                              "Each entry is chained to the previous one with SHA-256, so any edit or deletion made "
                              "outside AIR breaks the chain and is reported.");
    desc->setWordWrap(true);
    desc->setStyleSheet(Theme::SUBTITLE_STYLE);
    lay->addWidget(desc);

    lblChain = new QLabel;
    lblChain->setAlignment(Qt::AlignCenter);
    lblChain->setMinimumHeight(36);
    lay->addWidget(lblChain);

    QHBoxLayout *bar = new QHBoxLayout;
    txtSearch = new QLineEdit;
    txtSearch->setPlaceholderText("Search by user, action, module or details…");
    txtSearch->setClearButtonEnabled(true);
    bar->addWidget(txtSearch, 1);
    QPushButton *btnRefresh = new QPushButton("Refresh");
    btnRefresh->setStyleSheet(Theme::BTN_NEUTRAL);
    QPushButton *btnPdf = new QPushButton("Export PDF");
    btnPdf->setStyleSheet(Theme::BTN_DARK);
    for (QPushButton *b : {btnRefresh, btnPdf}) { b->setMinimumHeight(32); b->setCursor(Qt::PointingHandCursor); bar->addWidget(b); }
    lay->addLayout(bar);
    connect(txtSearch, &QLineEdit::textChanged, this, &AuditLogWidget::applyFilter);
    connect(btnRefresh, &QPushButton::clicked, this, &AuditLogWidget::refresh);
    connect(btnPdf, &QPushButton::clicked, this, &AuditLogWidget::exportPDF);

    table = new QTableWidget(0, 8);
    table->setHorizontalHeaderLabels({"No.", "Timestamp", "User", "Role", "Action", "Module", "Details", "Chain"});
    table->verticalHeader()->setVisible(false);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setAlternatingRowColors(true);
    table->setStyleSheet(Theme::TABLE_STYLE);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
    lay->addWidget(table, 1);
}

void AuditLogWidget::showEvent(QShowEvent *e) {
    QWidget::showEvent(e);
    refresh();
}

void AuditLogWidget::refresh() {
    entries = DatabaseManager::instance().getAuditEntries();
    const AuditChainStatus st = DatabaseManager::instance().verifyAuditChain();
    if (st.intact) {
        lblChain->setText(QString("AUDIT CHAIN VERIFIED — %1 entries intact").arg(st.entries));
        lblChain->setStyleSheet("background-color: #27ae60; color: white; font-weight: bold; border-radius: 4px;");
    } else {
        lblChain->setText(QString("AUDIT CHAIN BROKEN at entry #%1 — the log was modified outside AIR").arg(st.firstBrokenId));
        lblChain->setStyleSheet("background-color: #c0392b; color: white; font-weight: bold; border-radius: 4px;");
    }

    table->setRowCount(0);
    // Newest first
    for (int i = entries.size() - 1; i >= 0; --i) {
        const AuditEntry &e = entries[i];
        const int r = table->rowCount();
        table->insertRow(r);
        const QStringList cells = {QString::number(e.id), e.timestamp, e.username, e.role, e.action,
                                   e.module, e.details, e.intact ? "OK" : "BROKEN"};
        for (int c = 0; c < cells.size(); ++c) {
            QTableWidgetItem *it = new QTableWidgetItem(cells[c]);
            if (!e.intact) { it->setBackground(QColor(Theme::ALERT_BG)); it->setForeground(QColor("red")); }
            else if (e.action.contains("DENIED") || e.action.contains("FAILED"))
                it->setForeground(QColor(Theme::RED));
            table->setItem(r, c, it);
        }
    }
    table->resizeColumnsToContents();
    table->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
    applyFilter(txtSearch->text());
}

void AuditLogWidget::applyFilter(const QString &text) {
    for (int r = 0; r < table->rowCount(); ++r) {
        bool match = text.trimmed().isEmpty();
        for (int c = 1; !match && c < table->columnCount(); ++c)
            if (table->item(r, c)->text().contains(text.trimmed(), Qt::CaseInsensitive)) match = true;
        table->setRowHidden(r, !match);
    }
}

void AuditLogWidget::exportPDF() {
    const QString fileName = QFileDialog::getSaveFileName(this, "Export Audit Trail", "AIR_Audit_Trail.pdf", "PDF Files (*.pdf)");
    if (fileName.isEmpty()) return;
    ReportGenerator::RegisterReport rep;
    rep.title = "Audit Trail";
    rep.subtitle = lblChain->text();
    rep.columns = QStringList{"No.", "Timestamp", "User", "Role", "Action", "Module", "Details", "Chain"};
    for (int r = 0; r < table->rowCount(); ++r) {
        if (table->isRowHidden(r)) continue;
        QStringList row;
        for (int c = 0; c < table->columnCount(); ++c) row << table->item(r, c)->text();
        rep.rows << row;
    }
    if (ReportGenerator::generateRegister_PDF(fileName, rep)) {
        DatabaseManager::instance().logAudit("EXPORT", "Audit trail", QString("%1 entries").arg(rep.rows.size()));
        QMessageBox::information(this, "Export", "The audit trail was exported successfully.");
    } else {
        QMessageBox::critical(this, "Export", "The PDF could not be generated.");
    }
}
