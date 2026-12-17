#include "DeclarationCalendarWidget.h"
#include "../Theme.h"
#include "../dialogs/ReauthDialog.h"
#include "../../db/DatabaseManager.h"
#include "../../core/Session.h"
#include "../../utils/ReportGenerator.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QDialog>
#include <QDateEdit>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QFileDialog>
#include <QSettings>
#include <QShowEvent>

using namespace Safeguards;

DeclarationCalendarWidget::DeclarationCalendarWidget(QWidget *parent) : QWidget(parent) {
    QVBoxLayout *lay = new QVBoxLayout(this);
    lay->setContentsMargins(15, 15, 15, 15);
    lay->setSpacing(10);

    QLabel *title = new QLabel("<h2>3.13 &nbsp;Declaration Calendar</h2>");
    title->setStyleSheet(Theme::TITLE_STYLE);
    lay->addWidget(title);
    QLabel *legal = new QLabel("<b>AP</b> &nbsp;·&nbsp; INFCIRC/540 Art. 3, with the SQP / CSA reports that apply");
    legal->setStyleSheet("color: #003366; font-size: 9pt;");
    lay->addWidget(legal);
    QLabel *desc = new QLabel("Deadlines are generated from the agreements in force (Administration → System Settings) "
                              "and from the records in AIR: inventory changes, special reports, transfers and planned "
                              "waste processing. Mark each obligation as submitted once it has been sent to the IAEA.");
    desc->setWordWrap(true);
    desc->setStyleSheet(Theme::SUBTITLE_STYLE);
    lay->addWidget(desc);

    QHBoxLayout *bar = new QHBoxLayout;
    bar->addWidget(new QLabel("<b>Year:</b>"));
    spinYear = new QSpinBox;
    spinYear->setRange(2000, 2100);
    spinYear->setValue(QDate::currentDate().year());
    bar->addWidget(spinYear);
    lblRegime = new QLabel;
    lblRegime->setStyleSheet("color: #555; font-size: 9pt; margin-left: 12px;");
    bar->addWidget(lblRegime);
    bar->addStretch();

    QPushButton *btnMark = new QPushButton("Mark as Submitted");
    btnMark->setStyleSheet(Theme::BTN_PRIMARY);
    btnMark->setProperty(Theme::WRITE_PROPERTY, true);
    QPushButton *btnUndo = new QPushButton("Undo Submission");
    btnUndo->setStyleSheet(Theme::BTN_NEUTRAL);
    btnUndo->setProperty(Theme::WRITE_PROPERTY, true);
    QPushButton *btnPdf = new QPushButton("Export PDF");
    btnPdf->setStyleSheet(Theme::BTN_DARK);
    for (QPushButton *b : {btnMark, btnUndo, btnPdf}) { b->setMinimumHeight(32); b->setCursor(Qt::PointingHandCursor); bar->addWidget(b); }
    lay->addLayout(bar);

    connect(spinYear, QOverload<int>::of(&QSpinBox::valueChanged), this, &DeclarationCalendarWidget::refresh);
    connect(btnMark, &QPushButton::clicked, this, &DeclarationCalendarWidget::markSubmitted);
    connect(btnUndo, &QPushButton::clicked, this, &DeclarationCalendarWidget::undoSubmission);
    connect(btnPdf, &QPushButton::clicked, this, &DeclarationCalendarWidget::exportPDF);

    lblCounts = new QLabel;
    lblCounts->setStyleSheet("color: #003366; font-weight: bold;");
    lay->addWidget(lblCounts);

    table = new QTableWidget(0, 8);
    table->setHorizontalHeaderLabels({"Due date", "Agreement", "Obligation", "Period", "Legal basis",
                                      "Status", "Submitted on", "Reference"});
    table->verticalHeader()->setVisible(false);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->setStyleSheet(Theme::TABLE_STYLE);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    lay->addWidget(table, 1);
}

void DeclarationCalendarWidget::showEvent(QShowEvent *e) {
    QWidget::showEvent(e);
    refresh();
}

void DeclarationCalendarWidget::refresh() {
    QSettings s;
    const QString regime = Safeguards::regimeText(Safeguards::regime());
    const bool ap = s.value("Org/apInForce", true).toBool();
    lblRegime->setText(QString("Regime: %1%2").arg(regime, ap ? " + Additional Protocol" : ""));

    obligations.clear();
    // Operators see only the obligations of their own agreement.
    for (const Obligation &o : obligationsForYear(spinYear->value()))
        if (Session::instance().canView(o.agreement)) obligations << o;
    table->setRowCount(0);
    int overdue = 0, soon = 0, done = 0;
    for (const Obligation &o : obligations) {
        const int r = table->rowCount();
        table->insertRow(r);
        const ObligationStatus st = statusOf(o);
        QStringList cells = {o.due.toString("yyyy-MM-dd"), o.agreement, o.title, o.period, o.basis,
                             statusText(st), o.submittedOn, o.reference};
        for (int c = 0; c < cells.size(); ++c) {
            QTableWidgetItem *it = new QTableWidgetItem(cells[c]);
            it->setToolTip(cells[c]);
            table->setItem(r, c, it);
        }
        QTableWidgetItem *stItem = table->item(r, 5);
        stItem->setForeground(Qt::white);
        QFont f = stItem->font(); f.setBold(true); stItem->setFont(f);
        switch (st) {
        case ObligationStatus::Submitted: stItem->setBackground(QColor(Theme::GREEN)); ++done; break;
        case ObligationStatus::Overdue:   stItem->setBackground(QColor(Theme::RED)); ++overdue; break;
        case ObligationStatus::DueSoon:   stItem->setBackground(QColor(Theme::ORANGE)); ++soon; break;
        case ObligationStatus::Upcoming:  stItem->setBackground(QColor(Theme::BLUE)); break;
        }
    }
    table->resizeColumnToContents(0);
    table->resizeColumnToContents(1);
    table->resizeColumnToContents(3);
    table->resizeColumnToContents(5);
    lblCounts->setText(QString("%1 obligation(s): %2 submitted, %3 overdue, %4 due within 30 days")
                       .arg(obligations.size()).arg(done).arg(overdue).arg(soon));
}

void DeclarationCalendarWidget::markSubmitted() {
    const int row = table->currentRow();
    if (row < 0 || row >= obligations.size()) {
        QMessageBox::warning(this, "Select Obligation", "Please select an obligation first.");
        return;
    }
    const Obligation o = obligations[row];
    if (o.submitted) {
        QMessageBox::information(this, "Already Submitted", "This obligation is already marked as submitted.");
        return;
    }
    if (o.id.startsWith("CSA-SR-") || o.id.startsWith("CSA-TR-")) {
        QMessageBox::information(this, "Update the Record",
            "Special reports and transfer notifications are tracked from their own records.\n"
            "Enter the reporting / notification date in CSA 2.6 or CSA 2.8.");
        return;
    }

    QDialog dlg(this);
    dlg.setWindowTitle("Mark as Submitted");
    QFormLayout *form = new QFormLayout(&dlg);
    QLabel *what = new QLabel("<b>" + o.title.toHtmlEscaped() + "</b>");
    what->setWordWrap(true);
    form->addRow(what);
    QDateEdit *date = new QDateEdit(QDate::currentDate());
    date->setCalendarPopup(true);
    date->setDisplayFormat("yyyy-MM-dd");
    QLineEdit *ref = new QLineEdit;
    ref->setPlaceholderText("e.g. transmittal letter or IAEA acknowledgement");
    form->addRow("Submitted on:", date);
    form->addRow("Reference:", ref);
    QDialogButtonBox *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    QVariantMap p;
    p["obligation_id"] = o.id;
    p["title"] = o.title;
    p["due"] = o.due.toString("yyyy-MM-dd");
    p["submitted_on"] = date->date().toString("yyyy-MM-dd");
    p["reference"] = ref->text().trimmed();
    if (DatabaseManager::instance().addRecord("calendar_submission", p) < 0) {
        QMessageBox::critical(this, "Error", "The submission could not be recorded.");
        return;
    }
    refresh();
    emit dataChanged();
}

void DeclarationCalendarWidget::undoSubmission() {
    const int row = table->currentRow();
    if (row < 0 || row >= obligations.size()) return;
    const Obligation o = obligations[row];
    int recId = 0;
    for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("calendar_submission"))
        if (r.payload.value("obligation_id").toString() == o.id) recId = r.id;
    if (recId == 0) {
        QMessageBox::information(this, "Not Recorded", "No submission is recorded for this obligation here.");
        return;
    }
    if (!ReauthDialog::confirm(this, "Undo submission of " + o.title)) return;
    if (DatabaseManager::instance().deleteRecord(recId)) {
        refresh();
        emit dataChanged();
    }
}

void DeclarationCalendarWidget::exportPDF() {
    const QString fileName = QFileDialog::getSaveFileName(this, "Export Declaration Calendar",
        QString("Declaration_Calendar_%1.pdf").arg(spinYear->value()), "PDF Files (*.pdf)");
    if (fileName.isEmpty()) return;
    ReportGenerator::RegisterReport rep;
    rep.title = QString("Declaration Calendar %1").arg(spinYear->value());
    rep.subtitle = lblRegime->text();
    rep.columns = QStringList{"Due date", "Agreement", "Obligation", "Period", "Legal basis", "Status", "Submitted on", "Reference"};
    for (const Obligation &o : obligations)
        rep.rows << QStringList{o.due.toString("yyyy-MM-dd"), o.agreement, o.title, o.period, o.basis,
                                statusText(statusOf(o)), o.submittedOn, o.reference};
    if (ReportGenerator::generateRegister_PDF(fileName, rep)) {
        DatabaseManager::instance().logAudit("EXPORT", "Declaration calendar", QString::number(spinYear->value()));
        QMessageBox::information(this, "Export", "The calendar was exported successfully.");
    } else {
        QMessageBox::critical(this, "Export", "The PDF could not be generated.");
    }
}
