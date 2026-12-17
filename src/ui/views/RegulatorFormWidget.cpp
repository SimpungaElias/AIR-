#include "RegulatorFormWidget.h"
#include "../UiHelpers.h"
#include "../Theme.h"
#include "../dialogs/ReauthDialog.h"
#include "../../db/DatabaseManager.h"
#include "../../db/UserDatabaseManager.h"
#include "../../core/Session.h"

#include <QComboBox>
#include <QDateEdit>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QSqlQuery>
#include <QVBoxLayout>

using Code10::Form;

// ── Canvas ───────────────────────────────────────────────────────────────────

Code10Canvas::Code10Canvas(QWidget *parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void Code10Canvas::setReport(const Code10::Report &r, int p) {
    report = r;
    page = p;
    setMinimumHeight(heightForWidth(width()));
    update();
}

int Code10Canvas::heightForWidth(int w) const {
    const QSizeF s = Code10::pageSize(report.form);
    return qRound((w - 12) * s.height() / s.width()) + 12;
}

QSize Code10Canvas::sizeHint() const { return QSize(1100, heightForWidth(1100)); }

void Code10Canvas::resizeEvent(QResizeEvent *) {
    const int h = heightForWidth(width());
    if (minimumHeight() != h) setMinimumHeight(h);
}

void Code10Canvas::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), QColor("#ecf0f1"));
    Code10::paintPage(p, QRectF(rect()).adjusted(6, 6, -6, -6), report, page);
}

// ── Form page ────────────────────────────────────────────────────────────────

namespace {

QString settingsKey(Form f, const QString &name) {
    return QString("Regulator/%1/%2").arg(Code10::shortName(f), name);
}

// The month of the latest change in the operator's ICD, so the ICR opens on data.
QDate latestChangeDate() {
    QSqlQuery q(QSqlDatabase::database());
    q.exec("SELECT MAX(record_date) FROM history");
    if (q.next()) {
        const QDate d = QDate::fromString(q.value(0).toString().left(10), "yyyy-MM-dd");
        if (d.isValid()) return d;
    }
    return QDate::currentDate();
}

QString signatoryName() {
    const QString user = Session::instance().username();
    QSqlQuery q = UserDatabaseManager::instance().getAllUsers();
    while (q.next()) {
        if (q.value("username").toString() != user) continue;
        const QString name = QString("%1 %2").arg(q.value("firstname").toString().trimmed(),
                                                  q.value("lastname").toString().trimmed()).trimmed();
        if (!name.isEmpty()) return name;
    }
    return user;
}

} // namespace

RegulatorFormWidget::RegulatorFormWidget(Form form, bool compact, QWidget *parent)
    : QWidget(parent), kind(form) {
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(compact ? 0 : 10, compact ? 6 : 10, compact ? 0 : 10, compact ? 0 : 10);
    layout->setSpacing(8);

    if (!compact) {
        const QString code = form == Form::ICR ? "R.1" : form == Form::PIR ? "R.2" : "R.3";
        QLabel *title = new QLabel(QString("<h2>%1 &nbsp;%2 (%3)</h2>")
                                   .arg(code, Code10::longName(form), Code10::shortName(form)));
        title->setStyleSheet("color: #003366;");
        layout->addWidget(title);
        QString what;
        if (form == Form::ICR)
            what = "The State's Inventory Change Report to the IAEA (Code 10 form R.01.1/c). Its lines are the "
                   "facility's Inventory Change Document (ICD, CSA 2.3) for the MBA and period chosen.";
        else if (form == Form::PIR)
            what = "The State's Physical Inventory Report to the IAEA (Code 10 form R.02/c, Physical Inventory "
                   "Listing). Its lines are the facility's Physical Inventory Listing (PIL, CSA 2.4) for the MBA.";
        else
            what = "The State's Material Balance Report to the IAEA (Code 10 form R.03). It is the facility's MBR "
                   "(CSA 2.5) for the same MBA and period, or else the balance worked out from the facility's ICD.";
        QLabel *info = new QLabel(what + " Nothing is typed in here: the form follows the operator's records.");
        info->setWordWrap(true);
        info->setStyleSheet("color: #555;");
        layout->addWidget(info);
    }

    // Report header choices
    QHBoxLayout *bar = new QHBoxLayout;
    bar->setSpacing(8);
    bar->addWidget(new QLabel("MBA:"));
    comboMBA = new QComboBox;
    comboMBA->setEditable(true);
    comboMBA->setMinimumWidth(110);
    comboMBA->setToolTip("Material balance area of the report");
    bar->addWidget(comboMBA);

    QSettings s;
    if (form == Form::PIR) {
        bar->addWidget(new QLabel("Date:"));
        const QDate saved = QDate::fromString(s.value(settingsKey(form, "date")).toString(), "yyyy-MM-dd");
        dateInventory = new QDateEdit(saved.isValid() ? saved : QDate::currentDate());
        dateInventory->setCalendarPopup(true);
        dateInventory->setDisplayFormat("yyyy-MM-dd");
        dateInventory->setToolTip("Date of the physical inventory taking");
        bar->addWidget(dateInventory);
    } else {
        QDate from, to;
        if (form == Form::MBR && s.contains("MBR/periodFrom")) {
            from = QDate::fromString(s.value("MBR/periodFrom").toString(), "yyyy-MM-dd");
            to = QDate::fromString(s.value("MBR/periodTo").toString(), "yyyy-MM-dd");
        }
        if (s.contains(settingsKey(form, "from"))) {
            from = QDate::fromString(s.value(settingsKey(form, "from")).toString(), "yyyy-MM-dd");
            to = QDate::fromString(s.value(settingsKey(form, "to")).toString(), "yyyy-MM-dd");
        }
        if (!from.isValid() || !to.isValid()) {
            const QDate last = latestChangeDate();
            if (form == Form::ICR) {
                from = QDate(last.year(), last.month(), 1);
                to = from.addMonths(1).addDays(-1);
            } else {
                from = QDate(last.year(), 1, 1);
                to = QDate::currentDate();
            }
        }
        bar->addWidget(new QLabel(form == Form::ICR ? "Period from:" : "Reporting period from:"));
        dateFrom = new QDateEdit(from);
        bar->addWidget(dateFrom);
        bar->addWidget(new QLabel("to:"));
        dateTo = new QDateEdit(to);
        bar->addWidget(dateTo);
        for (QDateEdit *d : {dateFrom, dateTo}) {
            d->setCalendarPopup(true);
            d->setDisplayFormat("yyyy-MM-dd");
        }
    }
    bar->addWidget(new QLabel("Report No.:"));
    spinReportNo = new QSpinBox;
    spinReportNo->setRange(1, 999999);
    QString defaultNo = form == Form::MBR ? s.value("MBR/reportNo", "1").toString() : QStringLiteral("1");
    spinReportNo->setValue(s.value(settingsKey(form, "reportNo"), defaultNo).toInt());
    bar->addWidget(spinReportNo);
    bar->addStretch();

    btnPrev = UiHelpers::styledButton("◀", "#ecf0f1", "#003366", "#003366", "1px solid #003366");
    btnNext = UiHelpers::styledButton("▶", "#ecf0f1", "#003366", "#003366", "1px solid #003366");
    btnPrev->setToolTip("Previous page");
    btnNext->setToolTip("Next page");
    lblPage = new QLabel;
    lblPage->setStyleSheet("color: #003366; font-weight: bold;");
    bar->addWidget(btnPrev);
    bar->addWidget(lblPage);
    bar->addWidget(btnNext);

    btnSign = UiHelpers::styledButton("Sign Report", "#27ae60", "white", "#003366");
    btnSign->setToolTip("Sign the report as State Safeguards Inspector (password required). The signature "
                        "is cleared automatically if the operator's records change afterwards.");
    btnSign->setVisible(Session::instance().canViewRegulatorReports());
    QPushButton *btnExport = UiHelpers::styledButton("Export PDF", "#074282", "white", "#003366");
    btnExport->setToolTip("Save every page of the form as a PDF (A4 landscape)");
    bar->addWidget(btnSign);
    bar->addWidget(btnExport);
    layout->addLayout(bar);

    lblNote = new QLabel;
    lblNote->setWordWrap(true);
    lblNote->setStyleSheet("color: #0056b3;");
    layout->addWidget(lblNote);

    canvas = new Code10Canvas;
    QScrollArea *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(canvas);
    layout->addWidget(scroll, 1);

    connect(comboMBA, &QComboBox::currentTextChanged, this, [this]() { rebuild(); });
    for (QDateEdit *d : {dateFrom, dateTo, dateInventory})
        if (d) connect(d, &QDateEdit::dateChanged, this, [this]() { rebuild(); });
    connect(spinReportNo, QOverload<int>::of(&QSpinBox::valueChanged), this, [this]() { rebuild(); });
    connect(btnPrev, &QPushButton::clicked, this, [this]() { showPage(page - 1); });
    connect(btnNext, &QPushButton::clicked, this, [this]() { showPage(page + 1); });
    connect(btnSign, &QPushButton::clicked, this, &RegulatorFormWidget::signReport);
    connect(btnExport, &QPushButton::clicked, this, &RegulatorFormWidget::exportPdf);

    refresh();
}

void RegulatorFormWidget::refresh() {
    QSettings s;
    const QString saved = s.value(settingsKey(kind, "mba"), kind == Form::MBR ? s.value("MBR/mba").toString()
                                                                              : QString()).toString();
    QStringList extra;
    QSqlQuery q(QSqlDatabase::database());
    q.exec("SELECT DISTINCT mba FROM batches WHERE COALESCE(mba, '') <> '' ORDER BY mba");
    while (q.next()) extra << q.value(0).toString();
    comboMBA->blockSignals(true);
    UiHelpers::fillMbaCombo(comboMBA, QString(), extra);
    // An SSI with assigned MBAs reports on those only.
    const QStringList assigned = Session::instance().isSsi() ? Session::instance().assignedMBAs() : QStringList();
    if (!assigned.isEmpty()) {
        comboMBA->clear();
        comboMBA->addItems(assigned);
        comboMBA->setEditable(false);
    }
    if (!saved.isEmpty() && comboMBA->findText(saved) >= 0) comboMBA->setCurrentText(saved);
    else if (comboMBA->currentText().isEmpty() && comboMBA->count() > 0) comboMBA->setCurrentIndex(0);
    comboMBA->blockSignals(false);
    rebuild();
}

void RegulatorFormWidget::saveChoices() {
    QSettings s;
    s.setValue(settingsKey(kind, "mba"), comboMBA->currentText().trimmed());
    s.setValue(settingsKey(kind, "reportNo"), spinReportNo->value());
    if (dateInventory) s.setValue(settingsKey(kind, "date"), dateInventory->date().toString("yyyy-MM-dd"));
    if (dateFrom) {
        s.setValue(settingsKey(kind, "from"), dateFrom->date().toString("yyyy-MM-dd"));
        s.setValue(settingsKey(kind, "to"), dateTo->date().toString("yyyy-MM-dd"));
    }
}

void RegulatorFormWidget::rebuild() {
    const QString mba = comboMBA->currentText().trimmed();
    const QString no = QString::number(spinReportNo->value());
    if (kind == Form::ICR) current = Code10::buildIcr(mba, dateFrom->date(), dateTo->date(), no);
    else if (kind == Form::PIR) current = Code10::buildPir(mba, dateInventory->date(), no);
    else current = Code10::buildMbr(mba, dateFrom->date(), dateTo->date(), no);
    saveChoices();

    QString note = current.note;
    if (!current.signature.isEmpty())
        note += QString(" <span style='color:#27ae60; font-weight:bold;'>&#10004; Signed by %1 on %2.</span>")
                .arg(current.signature.toHtmlEscaped(), current.signedAt);
    else if (current.signatureStale)
        note += " <span style='color:#c0392b; font-weight:bold;'>&#10008; The operator's records changed after "
                "this report was signed: check it and sign it again.</span>";
    lblNote->setText(note);
    showPage(qMin(page, Code10::pageCount(current) - 1));
}

void RegulatorFormWidget::showPage(int p) {
    const int pages = Code10::pageCount(current);
    page = qBound(0, p, pages - 1);
    lblPage->setText(QString("Page %1 of %2").arg(page + 1).arg(pages));
    btnPrev->setEnabled(page > 0);
    btnNext->setEnabled(page + 1 < pages);
    canvas->setReport(current, page);
}

void RegulatorFormWidget::signReport() {
    if (!Session::instance().canViewRegulatorReports()) return;
    if (current.lines.isEmpty() &&
        QMessageBox::question(this, "Sign Report", "The report has no lines. Sign it as a nil report?",
                              QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
        return;
    if (!ReauthDialog::confirm(this, QString("Sign the %1 of MBA %2 (report no. %3)")
                                     .arg(Code10::shortName(kind), current.mba, current.reportNo)))
        return;
    if (!DatabaseManager::instance().signRegulatorReport(Code10::signatureKey(current), Code10::digest(current),
                                                         signatoryName())) {
        QMessageBox::warning(this, "Sign Report", "The signature could not be recorded.");
        return;
    }
    rebuild();
}

void RegulatorFormWidget::exportPdf() {
    const QString period = kind == Form::PIR ? Code10::yymmdd(current.date)
                                             : Code10::yymmdd(current.from) + "-" + Code10::yymmdd(current.to);
    QString mba = current.mba;
    mba.replace(QRegularExpression("[^A-Za-z0-9_-]"), "_");
    const QString name = QFileDialog::getSaveFileName(this, "Save " + Code10::longName(kind),
        QString("%1_%2_%3_No%4.pdf").arg(Code10::shortName(kind), mba, period, current.reportNo),
        "PDF Files (*.pdf)");
    if (name.isEmpty()) return;
    if (!Code10::exportPdf(current, name)) {
        QMessageBox::warning(this, "Export PDF", "The PDF could not be written.");
        return;
    }
    DatabaseManager::instance().logAudit("EXPORT", "Regulator reports",
        QString("%1 %2 (%3 line(s))").arg(Code10::shortName(kind), Code10::signatureKey(current))
                                      .arg(current.lines.size()));
    QMessageBox::information(this, "Export PDF", QString("%1 saved.").arg(Code10::longName(kind)));
}
