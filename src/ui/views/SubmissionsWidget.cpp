#include "SubmissionsWidget.h"
#include "../Theme.h"
#include "../UiHelpers.h"
#include "../dialogs/ReauthDialog.h"
#include "../../core/Session.h"
#include "../../core/Code10Forms.h"
#include "../../core/IaeaForms.h"
#include "../../modules/ModuleSpec.h"
#include "../../utils/ReportGenerator.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QScrollArea>
#include <QSplitter>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDateEdit>
#include <QPlainTextEdit>
#include <QInputDialog>
#include <QMessageBox>
#include <QFileDialog>
#include <QSettings>
#include <QShowEvent>
#include <QRegularExpression>

using namespace Submissions;

namespace {
QString agreementName(const QString &a) {
    if (a == Agreements::SQP) return QStringLiteral("Small Quantities Protocol (SQP)");
    if (a == Agreements::CSA) return QStringLiteral("Comprehensive Safeguards Agreement (CSA)");
    if (a == Agreements::AP)  return QStringLiteral("Additional Protocol (AP)");
    if (a == Agreements::RS)  return QStringLiteral("Radioactive Sources");
    return QStringLiteral("All agreements");
}

QString statusColour(const QString &s) {
    if (s == Status::Returned) return Theme::RED;
    if (s == Status::Accepted || s == Status::Sent) return Theme::GREEN;
    if (s == Status::UnderReview) return Theme::ORANGE;
    return Theme::BLUE;
}

QString period(const Submission &s) {
    if (s.periodFrom.isEmpty() && s.periodTo.isEmpty()) return QStringLiteral("—");
    return QString("%1 to %2").arg(s.periodFrom, s.periodTo);
}

QPushButton *button(const QString &text, const QString &style, const QString &tip, bool write = false) {
    QPushButton *b = new QPushButton(text);
    b->setStyleSheet(style);
    b->setToolTip(tip);
    b->setMinimumHeight(30);
    b->setCursor(Qt::PointingHandCursor);
    if (write) b->setProperty(Theme::WRITE_PROPERTY, true);
    return b;
}
}

SubmissionsWidget::SubmissionsWidget(const QString &agreement, bool review, QWidget *parent)
    : QWidget(parent), m_agreement(agreement), m_review(review) {
    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    QScrollArea *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    outer->addWidget(scroll);
    QWidget *content = new QWidget;
    scroll->setWidget(content);
    QVBoxLayout *main = new QVBoxLayout(content);
    main->setContentsMargins(15, 15, 15, 15);
    main->setSpacing(8);

    QLabel *title = new QLabel(review
        ? QStringLiteral("<h2>Regulatory Review</h2>")
        : QString("<h2>Submissions to the Regulatory Body &nbsp;<span style='font-size:11pt;'>%1</span></h2>")
              .arg(agreementName(agreement)));
    title->setStyleSheet(Theme::TITLE_STYLE);
    main->addWidget(title);
    QLabel *desc = new QLabel(review
        ? QStringLiteral("The operators' submissions under every agreement and for radioactive sources. Open one to see "
                         "its lines and what the IAEA format still lacks. Double-click a cell to complete or correct "
                         "it: your additions are kept apart from the operator's values and shaded green. Return the "
                         "submission with comments, or accept it and mark it as sent to the IAEA. Operators on other "
                         "computers send exchange files: <b>Import Submission File</b> reads them, and <b>Save Decision "
                         "File</b> writes your decision for the operator.")
        : QStringLiteral("What you have sent to the regulatory body and its decision. Submit the lines of a page with "
                         "<b>Submit to Regulator</b> on that page (CSA: the ICD, PIL and MBR of an MBA with the button "
                         "below). Lines under review are locked; a returned submission can be corrected and submitted "
                         "again. If the regulatory body works on another computer, <b>Save Exchange File</b> and send "
                         "it, then <b>Import Decision File</b> when the answer comes back."));
    desc->setWordWrap(true);
    desc->setStyleSheet(Theme::SUBTITLE_STYLE);
    main->addWidget(desc);

    // ── Filters and file exchange ─────────────────────────────────────────
    QHBoxLayout *bar = new QHBoxLayout;
    if (review) {
        comboAgreement = new QComboBox;
        comboAgreement->addItem("All agreements", QString());
        for (const QString &a : {Agreements::SQP, Agreements::CSA, Agreements::AP, Agreements::RS})
            comboAgreement->addItem(agreementName(a), a);
        bar->addWidget(new QLabel("Agreement:"));
        bar->addWidget(comboAgreement);
        connect(comboAgreement, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { refresh(); });
    }
    comboStatus = new QComboBox;
    comboStatus->addItem("All");
    if (review) comboStatus->addItem("To review");
    comboStatus->addItems(Status::all());
    if (review) comboStatus->setCurrentText("To review");
    bar->addWidget(new QLabel("Status:"));
    bar->addWidget(comboStatus);
    connect(comboStatus, &QComboBox::currentTextChanged, this, [this]() { refresh(); });
    txtSearch = new QLineEdit;
    txtSearch->setPlaceholderText("Search…");
    txtSearch->setClearButtonEnabled(true);
    txtSearch->setFixedWidth(180);
    connect(txtSearch, &QLineEdit::textChanged, this, [this]() { refresh(); });
    bar->addWidget(txtSearch);
    bar->addStretch();
    if (review) {
        QPushButton *imp = button("Import Submission File", Theme::BTN_DARK,
                                  "Read an exchange file (.airx) sent by an operator");
        connect(imp, &QPushButton::clicked, this, &SubmissionsWidget::importFile);
        bar->addWidget(imp);
    } else {
        if (agreement == Agreements::CSA) {
            QPushButton *csa = button("Submit ICD, PIL and MBR…", Theme::BTN_PRIMARY,
                                      "Send the ICD lines, PIL items and MBR entries of an MBA for a period", true);
            connect(csa, &QPushButton::clicked, this, &SubmissionsWidget::submitCsa);
            bar->addWidget(csa);
        }
        QPushButton *imp = button("Import Decision File", Theme::BTN_DARK,
                                  "Read the regulatory body's decision file (.airx)", true);
        connect(imp, &QPushButton::clicked, this, &SubmissionsWidget::importFile);
        bar->addWidget(imp);
    }
    main->addLayout(bar);

    table = new QTableWidget(0, 10);
    table->setHorizontalHeaderLabels({"No.", "Submitted", "Agreement", "Report", "Facility / MBA", "Period",
                                      "Lines", "To complete", "Status", "Reviewed / IAEA"});
    table->verticalHeader()->setVisible(false);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setStyleSheet(Theme::TABLE_STYLE);
    table->setMinimumHeight(170);
    UiHelpers::fitColumns(table, 300);
    connect(table, &QTableWidget::itemSelectionChanged, this, &SubmissionsWidget::showSelected);
    main->addWidget(table);

    // ── The selected submission ───────────────────────────────────────────
    QGroupBox *grp = new QGroupBox("Submission");
    grp->setStyleSheet(Theme::GB_STYLE);
    QVBoxLayout *g = new QVBoxLayout(grp);
    lblInfo = new QLabel("Select a submission above.");
    lblInfo->setWordWrap(true);
    lblInfo->setTextFormat(Qt::RichText);
    g->addWidget(lblInfo);

    QHBoxLayout *actions = new QHBoxLayout;
    if (review) {
        btnStart = button("Start Review", Theme::BTN_NEUTRAL, "Mark the submission as under review");
        btnReturn = button("Return to Operator", Theme::BTN_DANGER, "Send it back with your comments for correction");
        btnAccept = button("Accept", Theme::BTN_PRIMARY, "Accept the submission for reporting to the IAEA");
        btnSent = button("Mark Sent to IAEA", Theme::BTN_DARK, "Record the date and IAEA reference of the report");
        connect(btnStart, &QPushButton::clicked, this, &SubmissionsWidget::startReview);
        connect(btnReturn, &QPushButton::clicked, this, &SubmissionsWidget::returnSubmission);
        connect(btnAccept, &QPushButton::clicked, this, &SubmissionsWidget::acceptSubmission);
        connect(btnSent, &QPushButton::clicked, this, &SubmissionsWidget::markSent);
        for (QPushButton *b : {btnStart, btnReturn, btnAccept, btnSent}) actions->addWidget(b);
    }
    actions->addStretch();
    btnSave = button(review ? "Save Decision File" : "Save Exchange File", Theme::BTN_NEUTRAL,
                     review ? "Write your decision for the operator (.airx)"
                            : "Write the submission for a regulatory body on another computer (.airx)", !review);
    btnPdf = button("Export Report (PDF)", Theme::BTN_DARK, "The submission with every line, the completions and status");
    btnForm = button("Export IAEA Form", Theme::BTN_DARK, "The lines in the layout of the IAEA reporting form");
    connect(btnSave, &QPushButton::clicked, this, &SubmissionsWidget::saveFile);
    connect(btnPdf, &QPushButton::clicked, this, &SubmissionsWidget::exportPdf);
    connect(btnForm, &QPushButton::clicked, this, &SubmissionsWidget::exportIaeaForm);
    for (QPushButton *b : {btnSave, btnPdf, btnForm}) actions->addWidget(b);
    g->addLayout(actions);

    lblLinesHelp = new QLabel;
    lblLinesHelp->setWordWrap(true);
    lblLinesHelp->setStyleSheet("color: #666666; font-size: 9pt;");
    g->addWidget(lblLinesHelp);
    lines = new QTableWidget;
    lines->verticalHeader()->setVisible(false);
    lines->setSelectionBehavior(QAbstractItemView::SelectItems);
    lines->setSelectionMode(QAbstractItemView::SingleSelection);
    lines->setEditTriggers(QAbstractItemView::NoEditTriggers);
    lines->setStyleSheet(Theme::TABLE_STYLE);
    lines->setMinimumHeight(260);
    UiHelpers::fitColumns(lines, 260);
    connect(lines, &QTableWidget::cellDoubleClicked, this, &SubmissionsWidget::editCell);
    g->addWidget(lines, 1);
    main->addWidget(grp, 1);

    refresh();
}

void SubmissionsWidget::showEvent(QShowEvent *e) {
    QWidget::showEvent(e);
    refresh();
}

int SubmissionsWidget::selectedId() const {
    const QList<QTableWidgetItem*> sel = table->selectedItems();
    if (sel.isEmpty()) return 0;
    return table->item(sel.first()->row(), 0)->data(Qt::UserRole).toInt();
}

void SubmissionsWidget::selectId(int id) {
    for (int r = 0; r < table->rowCount(); ++r)
        if (table->item(r, 0)->data(Qt::UserRole).toInt() == id) { table->selectRow(r); return; }
}

void SubmissionsWidget::refresh() {
    const int keep = selectedId();
    const QString agreement = comboAgreement ? comboAgreement->currentData().toString() : m_agreement;
    const QString status = comboStatus->currentText();
    const QString search = txtSearch->text().trimmed();
    subs.clear();
    for (const Submission &s : Submissions::list(agreement)) {
        if (status == "To review" && !s.inReview()) continue;
        if (status != "All" && status != "To review" && s.status != status) continue;
        if (!search.isEmpty() && !QStringList{s.title, s.facility, s.mba, s.submittedBy, s.operatorComment,
                                               s.regulatorComment, s.iaeaRef}.join(' ').contains(search, Qt::CaseInsensitive))
            continue;
        subs << s;
    }
    table->setRowCount(0);
    for (const Submission &s : subs) {
        const int r = table->rowCount();
        table->insertRow(r);
        const int toComplete = s.issueCount();
        QString where = s.facility;
        if (!s.mba.isEmpty()) where += (where.isEmpty() ? "" : " / ") + s.mba;
        if (s.origin == "imported") where += QString(" (file from %1)").arg(s.installation);
        QString reviewed = s.reviewedBy.isEmpty() ? QStringLiteral("—") : QString("%1, %2").arg(s.reviewedBy, s.reviewedAt.left(10));
        if (!s.iaeaRef.isEmpty() || !s.sentAt.isEmpty()) reviewed += QString(" · IAEA %1 %2").arg(s.sentAt, s.iaeaRef);
        const QStringList cells = {QString::number(s.id), s.submittedAt.left(16) + " · " + s.submittedBy, s.agreement,
                                   s.title, where.isEmpty() ? QStringLiteral("—") : where, period(s),
                                   QString::number(s.items.size()), QString::number(toComplete), s.status, reviewed};
        for (int c = 0; c < cells.size(); ++c) {
            QTableWidgetItem *it = new QTableWidgetItem(cells[c]);
            it->setToolTip(cells[c]);
            table->setItem(r, c, it);
        }
        table->item(r, 0)->setData(Qt::UserRole, s.id);
        table->item(r, 8)->setForeground(QColor(statusColour(s.status)));
        QFont f = table->item(r, 8)->font(); f.setBold(true); table->item(r, 8)->setFont(f);
        if (toComplete > 0) table->item(r, 7)->setBackground(QColor(Theme::ALERT_BG));
        if (!s.intact)
            for (int c = 0; c < table->columnCount(); ++c) {
                table->item(r, c)->setBackground(QColor(Theme::ALERT_BG));
                table->item(r, c)->setToolTip("SECURITY ALERT: the submission was altered outside AIR.");
            }
    }
    if (keep > 0) selectId(keep);
    if (selectedId() == 0) { current = Submission(); showSelected(); }
}

void SubmissionsWidget::showSelected() {
    const int id = selectedId();
    current = id > 0 ? Submissions::get(id) : Submission();
    const bool has = current.id > 0;
    const Session &session = Session::instance();
    const bool reviewer = m_review && session.canReview();
    if (btnStart) {
        btnStart->setVisible(reviewer && has && current.status == Status::Submitted);
        btnReturn->setVisible(reviewer && has && current.inReview());
        btnAccept->setVisible(reviewer && has && current.inReview());
        btnSent->setVisible(reviewer && has && current.status == Status::Accepted);
    }
    btnSave->setEnabled(has && (m_review ? current.origin == "imported" : current.origin == "local"));
    btnPdf->setEnabled(has);
    const ModuleSpec spec = ModuleCatalog::spec(current.module);
    btnForm->setVisible(has && !spec.formExport.isEmpty());
    btnForm->setText(spec.formExport.isEmpty() ? QStringLiteral("Export IAEA Form") : spec.formExport);

    lines->clear();
    lines->setRowCount(0);
    lines->setColumnCount(0);
    if (!has) {
        lblInfo->setText("Select a submission above.");
        lblLinesHelp->clear();
        return;
    }
    QString info = QString("<b>%1</b> &nbsp;·&nbsp; %2 &nbsp;·&nbsp; <span style='color:%3; font-weight:bold;'>%4</span><br>")
                       .arg(current.title.toHtmlEscaped(), current.agreement, statusColour(current.status), current.status);
    info += QString("<b>Facility:</b> %1 &nbsp; <b>MBA:</b> %2 &nbsp; <b>Period:</b> %3 &nbsp; "
                    "<b>Submitted:</b> %4 by %5%6<br>")
                .arg(current.facility.isEmpty() ? "—" : current.facility.toHtmlEscaped(),
                     current.mba.isEmpty() ? "—" : current.mba.toHtmlEscaped(), period(current),
                     current.submittedAt, current.submittedBy.toHtmlEscaped(),
                     current.origin == "imported" ? QString(" (exchange file from computer %1)").arg(current.installation)
                                                  : QString());
    if (!current.operatorComment.isEmpty())
        info += QString("<b>Operator's comment:</b> %1<br>").arg(current.operatorComment.toHtmlEscaped());
    if (!current.regulatorComment.isEmpty())
        info += QString("<b>Regulatory body's comment:</b> <span style='color:%1;'>%2</span><br>")
                    .arg(current.status == Status::Returned ? Theme::RED : Theme::NAVY,
                         current.regulatorComment.toHtmlEscaped());
    if (!current.reviewedBy.isEmpty())
        info += QString("<b>Reviewed by:</b> %1 on %2").arg(current.reviewedBy.toHtmlEscaped(), current.reviewedAt);
    if (!current.sentAt.isEmpty())
        info += QString(" &nbsp; <b>Sent to the IAEA:</b> %1 %2").arg(current.sentAt, current.iaeaRef.toHtmlEscaped());
    const int toComplete = current.issueCount();
    info += QString("<br><b>IAEA format:</b> %1")
                .arg(toComplete == 0 ? QString("<span style='color:%1;'>&#10004; every line complete</span>").arg(Theme::GREEN)
                                     : QString("<span style='color:%1;'>%2 item(s) to complete or check</span>")
                                           .arg(Theme::RED).arg(toComplete));
    if (!current.intact)
        info += QString("<br><span style='color:%1; font-weight:bold;'>&#10008; The submission was altered outside AIR.</span>")
                    .arg(Theme::RED);
    lblInfo->setText(info);
    lblLinesHelp->setText(reviewer && current.inReview()
        ? QStringLiteral("Double-click a cell to complete or correct it (your values are shaded green; the operator's "
                         "value stays in the tooltip). Cells the IAEA format needs and the line lacks are shaded red.")
        : QStringLiteral("Green cells were completed or corrected by the regulatory body; red cells are still missing."));

    cols = Submissions::columns(current.module);
    QStringList headers = {"No."};
    for (const auto &c : cols) headers << c.second;
    headers << "To complete";
    lines->setColumnCount(headers.size());
    lines->setHorizontalHeaderLabels(headers);
    const ModuleSpec ms = ModuleCatalog::spec(current.module);
    for (int i = 0; i < current.items.size(); ++i) {
        const Item &it = current.items.at(i);
        const QVariantMap p = current.merged(i);
        const QStringList issues = Submissions::completeness(current.module, p, it.kind);
        lines->insertRow(i);
        QTableWidgetItem *no = new QTableWidgetItem(QString::number(i + 1));
        no->setData(Qt::UserRole, i);
        lines->setItem(i, 0, no);
        for (int c = 0; c < cols.size(); ++c) {
            const QString key = cols[c].first;
            QString v = p.value(key).toString();
            for (const FieldSpec &f : ms.fields)
                if (f.key == key && f.type == FieldType::Decimal && !v.isEmpty())
                    v = QString::number(p.value(key).toDouble(), 'f', f.decimals);
            QTableWidgetItem *cell = new QTableWidgetItem(v);
            cell->setToolTip(v);
            if (it.supplement.contains(key)) {
                cell->setBackground(QColor(Theme::OK_BG));
                cell->setToolTip(QString("Completed by the regulatory body. Operator's value: %1")
                                     .arg(it.payload.value(key).toString().isEmpty() ? "(empty)" : it.payload.value(key).toString()));
            } else {
                for (const QString &iss : issues)
                    if (iss.startsWith(cols[c].second) || (key == "mba" && iss.startsWith("MBA"))) {
                        cell->setBackground(QColor(Theme::ALERT_BG));
                        cell->setToolTip(iss);
                    }
            }
            lines->setItem(i, c + 1, cell);
        }
        QTableWidgetItem *iss = new QTableWidgetItem(issues.isEmpty() ? QStringLiteral("OK") : issues.join("; "));
        iss->setToolTip(issues.join("\n"));
        iss->setForeground(QColor(issues.isEmpty() ? Theme::GREEN : Theme::RED));
        lines->setItem(i, headers.size() - 1, iss);
    }
}

void SubmissionsWidget::changed(int keepId) {
    refresh();
    selectId(keepId);
    showSelected();
    emit dataChanged();
}

void SubmissionsWidget::editCell(int row, int column) {
    if (!m_review || !Session::instance().canReview() || current.id <= 0 || !current.inReview()) return;
    if (column <= 0 || column > cols.size()) return;
    const QString key = cols[column - 1].first, label = cols[column - 1].second;
    const QVariantMap p = current.merged(row);
    bool ok = false;
    const QString v = QInputDialog::getText(this, "Complete or Correct",
        QString("Line %1 — %2\nOperator's value: %3\n\nValue for the report (empty restores the operator's value):")
            .arg(row + 1).arg(label, current.items.at(row).payload.value(key).toString().isEmpty()
                                         ? QStringLiteral("(empty)") : current.items.at(row).payload.value(key).toString()),
        QLineEdit::Normal, p.value(key).toString(), &ok);
    if (!ok) return;
    if (!Submissions::setSupplement(current.id, row, key, v))
        QMessageBox::warning(this, "Complete or Correct", "The value could not be saved.");
    changed(current.id);
}

void SubmissionsWidget::startReview() {
    if (current.id > 0 && Submissions::startReview(current.id)) changed(current.id);
}

void SubmissionsWidget::returnSubmission() {
    if (current.id <= 0) return;
    bool ok = false;
    const QString c = QInputDialog::getMultiLineText(this, "Return to Operator",
        "What must the operator correct or complete? (required)", current.regulatorComment, &ok);
    if (!ok) return;
    if (c.trimmed().isEmpty()) { QMessageBox::warning(this, "Return to Operator", "Please enter your comments."); return; }
    if (!ReauthDialog::confirm(this, QString("Return submission #%1 to the operator").arg(current.id))) return;
    if (Submissions::returnToOperator(current.id, c)) changed(current.id);
}

void SubmissionsWidget::acceptSubmission() {
    if (current.id <= 0) return;
    const int open = current.issueCount();
    if (open > 0 && QMessageBox::question(this, "Accept",
            QString("%1 item(s) the IAEA format needs are still missing or to check. Accept anyway?").arg(open),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    bool ok = false;
    const QString c = QInputDialog::getMultiLineText(this, "Accept", "Comment for the operator (optional):",
                                                     QString(), &ok);
    if (!ok) return;
    if (!ReauthDialog::confirm(this, QString("Accept submission #%1").arg(current.id))) return;
    if (Submissions::accept(current.id, c)) changed(current.id);
}

void SubmissionsWidget::markSent() {
    if (current.id <= 0) return;
    QDialog dlg(this);
    dlg.setWindowTitle("Mark Sent to IAEA");
    QFormLayout *f = new QFormLayout(&dlg);
    QDateEdit *date = new QDateEdit(QDate::currentDate());
    date->setCalendarPopup(true);
    date->setDisplayFormat("yyyy-MM-dd");
    QLineEdit *ref = new QLineEdit;
    ref->setPlaceholderText("e.g. the State Declarations Portal or letter reference");
    f->addRow("Sent on:", date);
    f->addRow("IAEA / dispatch reference:", ref);
    QDialogButtonBox *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    f->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    if (Submissions::markSent(current.id, date->date(), ref->text())) changed(current.id);
}

void SubmissionsWidget::submitCsa() {
    QDialog dlg(this);
    dlg.setWindowTitle("Submit ICD, PIL and MBR");
    QFormLayout *f = new QFormLayout(&dlg);
    QComboBox *mba = new QComboBox;
    mba->setEditable(true);
    mba->addItems(Code10::reportMbas());
    const QString latest = Code10::latestMba();
    if (!latest.isEmpty()) mba->setCurrentText(latest);
    const QDate today = QDate::currentDate();
    QDateEdit *from = new QDateEdit(QDate(today.year(), today.month(), 1).addMonths(-1));
    QDateEdit *to = new QDateEdit(QDate(today.year(), today.month(), 1).addDays(-1));
    for (QDateEdit *d : {from, to}) { d->setCalendarPopup(true); d->setDisplayFormat("yyyy-MM-dd"); }
    QLineEdit *facility = new QLineEdit(QSettings().value("Org/facility").toString());
    QPlainTextEdit *comment = new QPlainTextEdit;
    comment->setFixedHeight(60);
    f->addRow("MBA:", mba);
    f->addRow("Period from:", from);
    f->addRow("Period to:", to);
    f->addRow("Facility:", facility);
    f->addRow("Comment:", comment);
    QDialogButtonBox *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    bb->button(QDialogButtonBox::Ok)->setText("Submit");
    f->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    if (!ReauthDialog::confirm(this, "Submit the ICD, PIL and MBR to the regulatory body")) return;
    const int id = Submissions::submitCsaAccountancy(mba->currentText(), from->date(), to->date(),
                                                     facility->text(), comment->toPlainText());
    if (id < 0) {
        QMessageBox::warning(this, "Submit", "There is nothing to submit for this MBA and period.");
        return;
    }
    changed(id);
    const Submission s = Submissions::get(id);
    QMessageBox::information(this, "Submit",
        QString("Submission #%1 sent to the regulatory body: %2 line(s), %3 item(s) to complete.\n\n"
                "If the regulatory body works on another computer, use Save Exchange File and send it the file.")
            .arg(id).arg(s.items.size()).arg(s.issueCount()));
}

void SubmissionsWidget::saveFile() {
    if (current.id <= 0) return;
    const QString name = QString("AIR_%1_%2_%3.airx").arg(current.agreement, m_review ? "decision" : "submission")
                             .arg(current.id);
    const QString file = QFileDialog::getSaveFileName(this, btnSave->text(), name, "AIR exchange files (*.airx)");
    if (file.isEmpty()) return;
    QString error;
    if (Submissions::exportFile(current.id, file, &error))
        QMessageBox::information(this, btnSave->text(),
            QSettings().value("Exchange/key").toString().isEmpty()
                ? QStringLiteral("The file was saved. No exchange key is set in System Settings, so the file is "
                                 "protected against damage but not sealed.")
                : QStringLiteral("The file was saved and sealed with the exchange key."));
    else
        QMessageBox::critical(this, btnSave->text(), error);
}

void SubmissionsWidget::importFile() {
    const QString file = QFileDialog::getOpenFileName(this, "Import Exchange File", QString(),
                                                      "AIR exchange files (*.airx);;All files (*)");
    if (file.isEmpty()) return;
    QString msg;
    const bool ok = Submissions::importFile(file, &msg);
    if (ok) { refresh(); emit dataChanged(); QMessageBox::information(this, "Import", msg); }
    else QMessageBox::warning(this, "Import", msg);
}

void SubmissionsWidget::exportPdf() {
    if (current.id <= 0) return;
    const QString name = QString("%1_%2_submission_%3.pdf").arg(current.agreement, moduleCode(current.module))
                             .arg(current.id).replace(QRegularExpression("[^A-Za-z0-9_.-]+"), "_");
    const QString file = QFileDialog::getSaveFileName(this, "Export Report (PDF)", name, "PDF Files (*.pdf)");
    if (file.isEmpty()) return;
    ReportGenerator::RegisterReport rep;
    rep.title = current.title;
    rep.subtitle = QString("%1 — submission #%2 — %3").arg(current.agreement).arg(current.id).arg(current.status);
    rep.meta = {{"Facility", current.facility}, {"MBA", current.mba}, {"Period", period(current)},
                {"Submitted", QString("%1 by %2").arg(current.submittedAt, current.submittedBy)},
                {"Reviewed", current.reviewedBy.isEmpty() ? QString("—") : QString("%1 by %2").arg(current.reviewedAt, current.reviewedBy)},
                {"Sent to the IAEA", current.sentAt.isEmpty() ? QString("—") : QString("%1 %2").arg(current.sentAt, current.iaeaRef)}};
    if (!current.regulatorComment.isEmpty()) rep.meta.append({"Regulatory body", current.regulatorComment});
    rep.columns = QStringList{QStringLiteral("No.")};
    for (const auto &c : cols) rep.columns << c.second;
    rep.columns << "To complete";
    int added = 0;
    for (int i = 0; i < current.items.size(); ++i) {
        const QVariantMap p = current.merged(i);
        QStringList row = {QString::number(i + 1)};
        for (const auto &c : cols) {
            QString v = p.value(c.first).toString();
            if (current.items.at(i).supplement.contains(c.first)) { v += " *"; ++added; }
            row << v;
        }
        const QStringList iss = Submissions::completeness(current.module, p, current.items.at(i).kind);
        row << (iss.isEmpty() ? QStringLiteral("OK") : iss.join("; "));
        rep.rows << row;
    }
    if (added) rep.footnote = "* value completed or corrected by the regulatory body.";
    if (ReportGenerator::generateRegister_PDF(file, rep)) {
        DatabaseManager::instance().logAudit("EXPORT", "submissions", QString("Submission #%1 PDF").arg(current.id));
        QMessageBox::information(this, "Export", "The report was generated successfully.");
    } else {
        QMessageBox::critical(this, "Export", "The PDF could not be generated.");
    }
}

void SubmissionsWidget::exportIaeaForm() {
    if (current.id <= 0) return;
    const ModuleSpec spec = ModuleCatalog::spec(current.module);
    if (spec.formExport.isEmpty()) return;
    const QString name = QString("IAEA_%1_%2_submission_%3.pdf").arg(spec.code, spec.title).arg(current.id)
                             .replace(QRegularExpression("[^A-Za-z0-9_.-]+"), "_");
    const QString file = QFileDialog::getSaveFileName(this, spec.formExport, name, "PDF Files (*.pdf)");
    if (file.isEmpty()) return;
    QList<SafeguardsRecord> recs;
    for (int i = 0; i < current.items.size(); ++i) {
        SafeguardsRecord r;
        r.id = current.items.at(i).recordId;
        r.module = current.module;
        r.payload = current.merged(i);
        r.createdBy = current.submittedBy;
        r.createdAt = current.submittedAt;
        recs << r;
    }
    if (IaeaForms::exportForm(current.module, file, recs)) {
        DatabaseManager::instance().logAudit("EXPORT", "submissions", QString("Submission #%1 IAEA form").arg(current.id));
        QMessageBox::information(this, "Export", "The IAEA form was generated successfully.");
    } else {
        QMessageBox::critical(this, "Export", "The form could not be generated.");
    }
}
