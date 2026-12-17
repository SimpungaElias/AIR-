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
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLineEdit>
#include <QSplitter>
#include <QTableWidget>
#include <QDoubleValidator>
#include <QEvent>
#include <QShowEvent>
#include <QScrollBar>

using Code10::Form;

// ── Canvas ───────────────────────────────────────────────────────────────────

Code10Canvas::Code10Canvas(QWidget *parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void Code10Canvas::setReport(const Code10::Report &r, int p) {
    report = r;
    page = p;
    update();
}

int Code10Canvas::heightFor(int w) const {
    const QSizeF s = Code10::pageSize(report.form);
    return qRound((w - 12) * s.height() / s.width()) + 12;
}

void Code10Canvas::setDisplayWidth(int w) {
    const QSize size(w, heightFor(w));
    if (this->size() != size) setFixedSize(size);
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
    // Everything is on one page that scrolls up and down (and sideways when the
    // window is narrower than the controls), so the page never widens the window.
    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    QWidget *body = new QWidget;
    QVBoxLayout *layout = new QVBoxLayout(body);
    layout->setContentsMargins(compact ? 0 : 10, compact ? 6 : 10, compact ? 4 : 14, compact ? 0 : 10);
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
            what = "The State's Material Balance Report to the IAEA (Code 10 form R.03). PB, PE, BA, MF and other lines "
                   "entered in the facility's MBR (CSA 2.5) for the MBA and period are used; the rest is worked out from "
                   "the facility's ICD and PIL.";
        QLabel *info = new QLabel(what + " The lines follow the operator's records; the State Safeguards Inspector "
                                  "can correct a line, leave it out or add one below, and restore the operator's line at any time.");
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
        // The period opens on the operator's data (see applyDefaultPeriod).
        bar->addWidget(new QLabel(form == Form::ICR ? "Period from:" : "Reporting period from:"));
        dateFrom = new QDateEdit(QDate::currentDate());
        bar->addWidget(dateFrom);
        bar->addWidget(new QLabel("to:"));
        dateTo = new QDateEdit(QDate::currentDate());
        bar->addWidget(dateTo);
        for (QDateEdit *d : {dateFrom, dateTo}) {
            d->setCalendarPopup(true);
            d->setDisplayFormat("yyyy-MM-dd");
        }
        btnPeriod = UiHelpers::styledButton(form == Form::ICR ? "All ICD Lines" : "Operator's MBR Period",
                                            "#ecf0f1", "#003366", "#003366", "1px solid #003366");
        btnPeriod->setToolTip(form == Form::ICR
            ? "Set the period to cover every line of the operator's Inventory Change Document (CSA 2.3) for this MBA"
            : "Set the period to the one of the operator's latest Material Balance Report (CSA 2.5) for this MBA");
        bar->addWidget(btnPeriod);
    }
    bar->addWidget(new QLabel("Report No.:"));
    spinReportNo = new QSpinBox;
    spinReportNo->setRange(1, 999999);
    QString defaultNo = form == Form::MBR ? s.value("MBR/reportNo", "1").toString() : QStringLiteral("1");
    spinReportNo->setValue(s.value(settingsKey(form, "reportNo"), defaultNo).toInt());
    bar->addWidget(spinReportNo);
    bar->addStretch();
    layout->addLayout(bar);

    // Second row: how the form is shown, and what can be done with it.
    bar = new QHBoxLayout;
    bar->setSpacing(8);
    bar->addWidget(new QLabel("Zoom:"));
    comboZoom = new QComboBox;
    comboZoom->addItem("Fit width", 0.0);
    for (int z : {75, 100, 125, 150}) comboZoom->addItem(QString("%1 %").arg(z), z / 100.0);
    comboZoom->setToolTip("Size of the form on the screen; at 100 % and above the form scrolls sideways");
    {
        const int i = comboZoom->findText(s.value("Regulator/zoom", "100 %").toString());
        comboZoom->setCurrentIndex(i >= 0 ? i : 2);
    }
    bar->addWidget(comboZoom);
    bar->addSpacing(12);

    btnPrev = UiHelpers::styledButton("◀", "#ecf0f1", "#003366", "#003366", "1px solid #003366");
    btnNext = UiHelpers::styledButton("▶", "#ecf0f1", "#003366", "#003366", "1px solid #003366");
    btnPrev->setToolTip("Previous page");
    btnNext->setToolTip("Next page");
    lblPage = new QLabel;
    lblPage->setStyleSheet("color: #003366; font-weight: bold;");
    bar->addWidget(btnPrev);
    bar->addWidget(lblPage);
    bar->addWidget(btnNext);
    bar->addStretch();

    btnSign = UiHelpers::styledButton("Sign Report", "#27ae60", "white", "#003366");
    btnSign->setToolTip("Sign the report as State Safeguards Inspector (password required). The signature "
                        "is cleared automatically if the operator's records change afterwards.");
    // On the Home page the report is shown only: lines are corrected, added
    // and signed on the CSA pages R.1-R.3.
    btnSign->setVisible(!compact && Session::instance().canViewRegulatorReports());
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
    canvas->setReport(current, 0);
    // The form at its full height, scrolling sideways when it is wider than
    // the window; the inspector's line editor and the list of lines below it.
    // The page as a whole scrolls up and down.
    scroll = new QScrollArea;
    scroll->setWidgetResizable(false);
    scroll->setFrameShape(QFrame::StyledPanel);
    scroll->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet("QScrollArea { background: #ecf0f1; }");
    scroll->setWidget(canvas);
    scroll->viewport()->installEventFilter(this);

    layout->addWidget(scroll);
    QWidget *editor = buildEditor();
    if (compact) {
        canEdit = false;
        editor->setParent(body);
        editor->hide();
        const QString code = form == Form::ICR ? "R.1" : form == Form::PIR ? "R.2" : "R.3";
        QLabel *hint = new QLabel(QString("Display only: the lines sent automatically from the operator's records and "
                                          "those corrected or added by the inspector. To add or correct lines and sign "
                                          "the report, open <b>CSA &#9656; %1 %2</b>.").arg(code, Code10::shortName(form)));
        hint->setWordWrap(true);
        hint->setStyleSheet("color: #666666;");
        layout->addWidget(hint);
        layout->addStretch(1);
    } else {
        layout->addWidget(editor, 1);
    }
    page_ = new QScrollArea;
    page_->setWidgetResizable(true);
    page_->setFrameShape(QFrame::NoFrame);
    page_->setWidget(body);
    outer->addWidget(page_);

    connect(comboMBA, &QComboBox::currentTextChanged, this, [this]() {
        if (!periodChosen) applyDefaultPeriod();
        rebuild();
    });
    for (QDateEdit *d : {dateFrom, dateTo, dateInventory})
        if (d) connect(d, &QDateEdit::dateChanged, this, [this]() { periodChosen = true; rebuild(); });
    if (btnPeriod) connect(btnPeriod, &QPushButton::clicked, this, &RegulatorFormWidget::usePeriodOfData);
    connect(comboZoom, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        QSettings().setValue("Regulator/zoom", comboZoom->currentText());
        fitCanvas();
    });
    connect(spinReportNo, QOverload<int>::of(&QSpinBox::valueChanged), this, [this]() { rebuild(); });
    connect(btnPrev, &QPushButton::clicked, this, [this]() { showPage(page - 1); });
    connect(btnNext, &QPushButton::clicked, this, [this]() { showPage(page + 1); });
    connect(btnSign, &QPushButton::clicked, this, &RegulatorFormWidget::signReport);
    connect(btnExport, &QPushButton::clicked, this, &RegulatorFormWidget::exportPdf);

    refresh();
    fitCanvas();
}

void RegulatorFormWidget::fitCanvas() {
    const double z = comboZoom->currentData().toDouble();
    const QSizeF ps = Code10::pageSize(kind);
    const int w = z > 0 ? qRound(ps.width() * z) + 12 : qMax(320, scroll->viewport()->width());
    canvas->setDisplayWidth(w);
    // The form area is as high as the form, plus the sideways scroll bar when needed.
    const int bar = w > scroll->viewport()->width() ? scroll->horizontalScrollBar()->sizeHint().height() : 0;
    scroll->setFixedHeight(canvas->height() + bar + 2 * scroll->frameWidth());
}

bool RegulatorFormWidget::eventFilter(QObject *o, QEvent *e) {
    if (scroll && o == scroll->viewport() && e->type() == QEvent::Resize)
        fitCanvas();
    return QWidget::eventFilter(o, e);
}

void RegulatorFormWidget::showEvent(QShowEvent *e) {
    QWidget::showEvent(e);
    // The operator may have changed the ICD, PIL or MBR since: show the latest.
    if (shownOnce) refresh();
    shownOnce = true;
    fitCanvas();
}

// The period the report opens on: ICR — the months of every ICD line of the
// MBA; MBR — the period of the operator's latest MBR for the MBA, else the
// calendar year of the latest ICD line.
void RegulatorFormWidget::applyDefaultPeriod() {
    if (!dateFrom) return;
    const Code10::Coverage c = Code10::coverage(comboMBA->currentText().trimmed());
    const QDate last = c.last.isValid() ? c.last : QDate::currentDate();
    QDate from, to;
    if (kind == Form::ICR) {
        // Every ICD line of the MBA, so no line entered by the operator is
        // left out; the inspector narrows the period to a month as needed.
        const QDate first = c.first.isValid() ? c.first : last;
        from = QDate(first.year(), first.month(), 1);
        to = QDate(last.year(), last.month(), 1).addMonths(1).addDays(-1);
    } else if (c.mbrEntries > 0) {
        from = c.mbrFrom; to = c.mbrTo;
    } else {
        QSettings s;
        from = QDate::fromString(s.value("MBR/periodFrom").toString(), "yyyy-MM-dd");
        to = QDate::fromString(s.value("MBR/periodTo").toString(), "yyyy-MM-dd");
        if (!from.isValid() || !to.isValid() || (c.last.isValid() && (c.last < from || c.last > to))) {
            from = QDate(last.year(), 1, 1);
            to = QDate(last.year(), 12, 31);
        }
    }
    for (QDateEdit *d : {dateFrom, dateTo}) d->blockSignals(true);
    dateFrom->setDate(from);
    dateTo->setDate(to);
    for (QDateEdit *d : {dateFrom, dateTo}) d->blockSignals(false);
}

void RegulatorFormWidget::usePeriodOfData() {
    if (!dateFrom) return;
    const Code10::Coverage c = Code10::coverage(comboMBA->currentText().trimmed());
    if (kind == Form::ICR && c.first.isValid()) {
        for (QDateEdit *d : {dateFrom, dateTo}) d->blockSignals(true);
        dateFrom->setDate(QDate(c.first.year(), c.first.month(), 1));
        dateTo->setDate(QDate(c.last.year(), c.last.month(), 1).addMonths(1).addDays(-1));
        for (QDateEdit *d : {dateFrom, dateTo}) d->blockSignals(false);
    } else {
        applyDefaultPeriod();
    }
    periodChosen = false;
    rebuild();
}

void RegulatorFormWidget::setPeriod(const QDate &from, const QDate &to) {
    if (!dateFrom) return;
    for (QDateEdit *d : {dateFrom, dateTo}) d->blockSignals(true);
    dateFrom->setDate(from);
    dateTo->setDate(to);
    for (QDateEdit *d : {dateFrom, dateTo}) d->blockSignals(false);
    periodChosen = true;
    rebuild();
}

void RegulatorFormWidget::setInventoryDate(const QDate &d) {
    if (dateInventory) dateInventory->setDate(d);
}

void RegulatorFormWidget::setMba(const QString &mba) {
    comboMBA->setCurrentText(mba);
}

void RegulatorFormWidget::refresh() {
    QSettings s;
    const QString saved = s.value(settingsKey(kind, "mba"), kind == Form::MBR ? s.value("MBR/mba").toString()
                                                                              : QString()).toString().trimmed();
    // The MBAs to report on: an SSI with assigned MBAs reports on those only;
    // otherwise every MBA registered or named by the operator's records.
    QStringList mbas = Session::instance().isSsi() ? Session::instance().assignedMBAs() : QStringList();
    const bool restricted = !mbas.isEmpty();
    if (!restricted) mbas = Code10::reportMbas();

    auto indexOf = [&mbas](const QString &m) {
        for (int i = 0; i < mbas.size(); ++i)
            if (mbas.at(i).compare(m, Qt::CaseInsensitive) == 0) return i;
        return -1;
    };
    auto hasData = [](const QString &m) {
        const Code10::Coverage c = Code10::coverage(m);
        return c.icdLines > 0 || c.mbrEntries > 0;
    };
    // Keep the MBA last reported on while it has the operator's data; else
    // open on the MBA of the latest ICD line, so new entries show at once.
    int pick = indexOf(saved);
    if (pick < 0 || !hasData(mbas.at(pick))) {
        const int latest = indexOf(Code10::latestMba());
        if (latest >= 0) pick = latest;
    }
    if (pick < 0 && !mbas.isEmpty()) pick = 0;

    comboMBA->blockSignals(true);
    comboMBA->clear();
    comboMBA->addItems(mbas);
    comboMBA->setEditable(!restricted);
    if (pick >= 0) comboMBA->setCurrentIndex(pick);
    else if (!restricted) comboMBA->setEditText(saved);
    comboMBA->blockSignals(false);
    if (!periodChosen) applyDefaultPeriod();
    rebuild();
}

void RegulatorFormWidget::saveChoices() {
    QSettings s;
    s.setValue(settingsKey(kind, "mba"), comboMBA->currentText().trimmed());
    s.setValue(settingsKey(kind, "reportNo"), spinReportNo->value());
    if (dateInventory) s.setValue(settingsKey(kind, "date"), dateInventory->date().toString("yyyy-MM-dd"));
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
    int edits = 0, conflicts = 0;
    for (const Code10::LineInfo &i : current.info) {
        if (i.origin != Code10::LineInfo::Operator) ++edits;
        if (i.conflict) ++conflicts;
    }
    for (const Code10::LineInfo &i : current.removedInfo) { ++edits; if (i.conflict || i.sourceGone) ++conflicts; }
    if (edits)
        note += QString(" %1 line(s) corrected, added or left out by the inspector.").arg(edits);
    if (conflicts)
        note += QString(" <span style='color:#e67e22; font-weight:bold;'>%1 corrected line(s) changed in the operator's "
                        "records since: check them in the list below.</span>").arg(conflicts);
    lblNote->setText(note);
    showPage(qMin(page, Code10::pageCount(current) - 1));
    fillLinesTable();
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
    if (!canEdit || !Session::instance().canViewRegulatorReports()) return;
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

// ── Inspector's line editor ──────────────────────────────────────────────────

namespace {

QString shortHead(const QString &head) {
    static const QMap<QString, QString> names = {
        {"CONTINUATION", "Cont."}, {"DATE OF INVENTORY CHANGE", "Date (YYMMDD)"}, {"FROM", "From"}, {"TO", "To"},
        {"TYPE OF INVENTORY CHANGE", "Type"}, {"KMP CODE", "KMP"}, {"NAME OR NUMBER OF BATCH", "Batch"},
        {"NUMBER OF ITEMS IN BATCH", "Items"}, {"MATERIAL DESCRIPTION", "Material"}, {"ELEMENT", "Element"},
        {"WEIGHT OF ELEMENT", "Weight"}, {"UNIT kg/g", "Unit"}, {"ISOTOPE CODE", "Isotope"},
        {"MEASUR. BASIS", "Basis"}, {"CONCISE NOTE", "Note"}, {"REPORT NO.", "Corr. report"},
        {"ENTRY NO.", "Corr. entry"}, {"ENTRY NAME", "Entry"}};
    if (head.startsWith("WEIGHT OF FISSILE")) return "Fissile (g)";
    return names.value(head, head);
}

QStringList changeCodes() {
    return {"RD", "RF", "RS", "RN", "NP", "GA", "DU", "DQ", "SD", "SF", "SN", "LN", "LD", "LA", "LE", "EU", "EQ", "TU", "TW"};
}

} // namespace

QWidget *RegulatorFormWidget::buildEditor() {
    canEdit = Session::instance().canViewRegulatorReports();
    columns = Code10::columnNames(kind);

    QWidget *box = new QWidget;
    QVBoxLayout *v = new QVBoxLayout(box);
    v->setContentsMargins(0, 4, 0, 0);

    QGroupBox *grp = new QGroupBox("Line of the report — State Safeguards Inspector");
    grp->setStyleSheet("QGroupBox { font-weight: bold; color: #003366; }");
    QGridLayout *grid = new QGridLayout(grp);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(4);
    QDoubleValidator *number = new QDoubleValidator(this);
    number->setNotation(QDoubleValidator::StandardNotation);
    int slot = 0;
    for (int c = 0; c < columns.size(); ++c) {
        const QString head = columns[c];
        // The entry number is given by the line's place; the MBR's shaded field holds nothing.
        if (c == 0 || head.isEmpty()) { fields << nullptr; continue; }
        // The correction columns share their headings with the entry no.: name them.
        QString label = shortHead(head);
        QStringList choices;
        if (head == "ELEMENT") choices = QStringList{"E", "N", "D", "P", "T"};
        else if (head == "UNIT kg/g") choices = QStringList{"g", "kg"};
        else if (head == "ISOTOPE CODE") choices = QStringList{"", "G"};
        else if (head == "MEASUR. BASIS") choices = QStringList{"M", "N", "T", "L"};
        else if (head == "TYPE OF INVENTORY CHANGE") choices = changeCodes();
        else if (head == "ENTRY NAME") choices = QStringList{"PB"} + changeCodes() + QStringList{"BA", "PE", "MF"};
        QWidget *w;
        if (!choices.isEmpty()) {
            QComboBox *cb = new QComboBox;
            cb->setEditable(true);
            cb->addItems(choices);
            cb->setCurrentIndex(-1);
            cb->setEditText(QString());
            w = cb;
            if (head == "ELEMENT") connect(cb, &QComboBox::currentTextChanged, this, [this]() { elementChanged(); });
            if (head == "TYPE OF INVENTORY CHANGE")
                connect(cb, &QComboBox::currentTextChanged, this, [this, c](const QString &code) {
                    // Receipts are booked on the shipper's data until measured.
                    const int basis = columns.indexOf("MEASUR. BASIS");
                    if (basis < 0 || !fields[basis]) return;
                    auto *b = static_cast<QComboBox*>(fields[basis]);
                    b->setEditText(QStringList{"RD", "RF", "RN", "RS"}.contains(code.trimmed().toUpper()) ? "N" : "M");
                    Q_UNUSED(c);
                });
        } else {
            QLineEdit *le = new QLineEdit;
            if (head.startsWith("WEIGHT")) le->setValidator(number);
            if (head == "DATE OF INVENTORY CHANGE") { le->setInputMask("999999;_"); le->setPlaceholderText("YYMMDD"); }
            w = le;
        }
        w->setToolTip(head);
        w->setMinimumWidth(70);
        fields << w;
        const int row = slot / 6, col = (slot % 6) * 2;
        QLabel *l = new QLabel(label + ":");
        l->setStyleSheet("font-weight: normal; color: #333;");
        grid->addWidget(l, row, col);
        grid->addWidget(w, row, col + 1);
        ++slot;
    }
    v->addWidget(grp);

    QHBoxLayout *buttons = new QHBoxLayout;
    lblEditing = new QLabel;
    lblEditing->setStyleSheet("color: #e67e22; font-weight: bold;");
    lblEditing->setWordWrap(true);
    buttons->addWidget(lblEditing, 1);
    btnAdd = UiHelpers::styledButton("Add Record", "#0056b3", "white", "#003366");
    btnAdd->setToolTip("Add the line in the form to the report");
    btnSave = UiHelpers::styledButton("Save Changes", "#27ae60", "white", "#003366");
    btnSave->setToolTip("Save the form over the line selected in the list. The operator's records are not changed.");
    QPushButton *btnClear = UiHelpers::styledButton("Clear Form", "#ecf0f1", "#003366", "#003366", "1px solid #003366");
    btnClear->setToolTip("Empty the form and stop editing the selected line");
    btnRestore = UiHelpers::styledButton("Restore Operator Line", "#074282", "white", "#003366");
    btnRestore->setToolTip("Undo the inspector's correction: the line follows the operator's records again");
    btnDelete = UiHelpers::styledButton("Delete Selected", "#c0392b", "white", "#003366");
    btnDelete->setToolTip("Leave the selected line out of the report (an added line is deleted)");
    for (QPushButton *b : {btnAdd, btnSave, btnClear, btnRestore, btnDelete}) buttons->addWidget(b);
    v->addLayout(buttons);

    linesTable = new QTableWidget;
    QStringList heads = {"No.", "Source / status"};
    for (int c = 0; c < columns.size(); ++c) if (fields[c]) heads << shortHead(columns[c]);
    linesTable->setColumnCount(heads.size());
    linesTable->setHorizontalHeaderLabels(heads);
    linesTable->verticalHeader()->setVisible(false);
    linesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    linesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    linesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    UiHelpers::fitColumns(linesTable);
    linesTable->setStyleSheet("QHeaderView::section { background-color: #f0f0f0; font-weight: bold; border: 1px solid #ccc; }"
                              "QTableWidget { border: 1px solid #ccc; }");
    linesTable->setMinimumHeight(240);
    v->addWidget(linesTable, 1);

    connect(linesTable, &QTableWidget::itemSelectionChanged, this, [this]() {
        const int row = selectedRow();
        const Code10::LineInfo *info = infoOf(row);
        if (!info) { updateButtons(); return; }
        int idx = -1;
        infoOf(row, &idx);
        setFieldValues(info->origin == Code10::LineInfo::Removed ? current.removed.value(idx) : current.lines.value(idx));
        QString what = QString("Line %1 — %2").arg(row + 1).arg(info->sourceLabel);
        if (info->origin == Code10::LineInfo::Removed) what = "Left out of the report — " + info->sourceLabel;
        lblEditing->setText(what);
        updateButtons();
    });
    connect(btnAdd, &QPushButton::clicked, this, [this]() {
        const QString problem = validate(fieldValues());
        if (!problem.isEmpty()) { QMessageBox::warning(this, "Add Record", problem); return; }
        addLine();
    });
    connect(btnSave, &QPushButton::clicked, this, [this]() {
        const QString problem = validate(fieldValues());
        if (!problem.isEmpty()) { QMessageBox::warning(this, "Save Changes", problem); return; }
        if (!ReauthDialog::confirm(this, QString("Correct line %1 of the %2").arg(selectedRow() + 1).arg(Code10::shortName(kind))))
            return;
        saveLine();
    });
    connect(btnClear, &QPushButton::clicked, this, &RegulatorFormWidget::clearLine);
    connect(btnDelete, &QPushButton::clicked, this, [this]() {
        const Code10::LineInfo *info = infoOf(selectedRow());
        if (!info) return;
        const QString q = info->origin == Code10::LineInfo::Added
            ? QString("Delete line %1, added by the inspector?").arg(selectedRow() + 1)
            : QString("Leave line %1 out of the report? The operator's record (%2) is not changed, and the line can be "
                      "restored later.").arg(selectedRow() + 1).arg(info->sourceLabel);
        if (QMessageBox::question(this, "Delete Selected", q, QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) return;
        if (!ReauthDialog::confirm(this, QString("Delete line %1 of the %2").arg(selectedRow() + 1).arg(Code10::shortName(kind))))
            return;
        deleteLine();
    });
    connect(btnRestore, &QPushButton::clicked, this, [this]() {
        if (QMessageBox::question(this, "Restore Operator Line",
                "Undo the inspector's correction so the line follows the operator's records again?",
                QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) return;
        restoreLine();
    });

    // Only the State Safeguards Inspector and the Admin correct the reports.
    if (!canEdit) grp->setEnabled(false);
    for (QPushButton *b : {btnAdd, btnSave, btnClear, btnRestore, btnDelete}) b->setVisible(canEdit);
    updateButtons();
    return box;
}

void RegulatorFormWidget::elementChanged() {
    const int e = columns.indexOf("ELEMENT"), u = columns.indexOf("UNIT kg/g"), i = columns.indexOf("ISOTOPE CODE");
    if (e < 0 || !fields[e]) return;
    const QString element = static_cast<QComboBox*>(fields[e])->currentText().trimmed().toUpper();
    if (element.isEmpty()) return;
    // Code 10 units: grams for enriched uranium and plutonium, kilograms otherwise;
    // the isotope code G for enriched uranium only.
    if (u >= 0 && fields[u]) static_cast<QComboBox*>(fields[u])->setEditText(Code10::unitFor(element));
    if (i >= 0 && fields[i]) static_cast<QComboBox*>(fields[i])->setEditText(element == "E" ? "G" : "");
}

QStringList RegulatorFormWidget::fieldValues() const {
    QStringList out;
    for (QWidget *w : fields) {
        QString v;
        if (auto *le = qobject_cast<QLineEdit*>(w)) v = le->text();
        else if (auto *cb = qobject_cast<QComboBox*>(w)) v = cb->currentText();
        v = v.trimmed();
        if (auto *le = qobject_cast<QLineEdit*>(w); le && le->inputMask().startsWith("999999")) v.remove('_');
        out << v;
    }
    return out;
}

void RegulatorFormWidget::setFieldValues(const QStringList &cells) {
    for (int c = 0; c < fields.size(); ++c) {
        QWidget *w = fields[c];
        const QString v = cells.value(c);
        if (auto *le = qobject_cast<QLineEdit*>(w)) le->setText(v);
        else if (auto *cb = qobject_cast<QComboBox*>(w)) { cb->blockSignals(true); cb->setEditText(v); cb->blockSignals(false); }
    }
}

QString RegulatorFormWidget::validate(const QStringList &cells) const {
    auto value = [&](const QString &head) { const int i = columns.indexOf(head); return i < 0 ? QString() : cells.value(i); };
    auto isNumber = [](const QString &v) { bool ok = false; v.toDouble(&ok); return v.isEmpty() || ok; };
    const QString element = value("ELEMENT").toUpper();
    if (!QStringList{"E", "N", "D", "P", "T"}.contains(element)) return "Choose the element code: E, N, D, P or T.";
    if (value("WEIGHT OF ELEMENT").isEmpty()) return "Enter the weight of the element.";
    for (int c = 0; c < columns.size(); ++c)
        if (columns[c].startsWith("WEIGHT") && !isNumber(cells.value(c)))
            return QString("%1 must be a number.").arg(shortHead(columns[c]));
    const QString unit = value("UNIT kg/g");
    if (!unit.isEmpty() && unit != "g" && unit != "kg") return "The unit is g or kg.";
    if (kind == Form::ICR) {
        const QString d = value("DATE OF INVENTORY CHANGE");
        if (!QDate::fromString("20" + d, "yyyyMMdd").isValid()) return "Enter the date of the inventory change as YYMMDD.";
        if (value("TYPE OF INVENTORY CHANGE").size() != 2) return "Enter the two-letter type of inventory change (e.g. RF, SD).";
    }
    if (kind == Form::PIR && value("NAME OR NUMBER OF BATCH").isEmpty()) return "Enter the name or number of the batch.";
    if (kind == Form::MBR && value("ENTRY NAME").isEmpty()) return "Enter the entry name (PB, a change code, BA, PE or MF).";
    const QString items = value("NUMBER OF ITEMS IN BATCH");
    if (!items.isEmpty()) { bool ok = false; items.toInt(&ok); if (!ok) return "The number of items must be a whole number."; }
    return QString();
}

const Code10::LineInfo *RegulatorFormWidget::infoOf(int row, int *lineIndex) const {
    if (row < 0) return nullptr;
    if (row < current.info.size()) { if (lineIndex) *lineIndex = row; return &current.info[row]; }
    row -= current.info.size();
    if (row < current.removedInfo.size()) { if (lineIndex) *lineIndex = row; return &current.removedInfo[row]; }
    return nullptr;
}

int RegulatorFormWidget::selectedRow() const {
    const QList<QTableWidgetItem*> sel = linesTable->selectedItems();
    return sel.isEmpty() ? -1 : sel.first()->row();
}

void RegulatorFormWidget::selectRow(int row) {
    linesTable->clearSelection();
    if (row >= 0 && row < linesTable->rowCount()) linesTable->selectRow(row);
}

void RegulatorFormWidget::updateButtons() {
    const Code10::LineInfo *info = infoOf(selectedRow());
    const bool line = info && info->origin != Code10::LineInfo::Removed;
    btnSave->setEnabled(canEdit && line);
    btnDelete->setEnabled(canEdit && line);
    btnRestore->setEnabled(canEdit && info && info->editId > 0 && info->origin != Code10::LineInfo::Added);
    if (!info) lblEditing->clear();
}

void RegulatorFormWidget::clearLine() {
    linesTable->clearSelection();
    setFieldValues(QStringList());
    lblEditing->clear();
    updateButtons();
}

void RegulatorFormWidget::fillLinesTable() {
    if (!linesTable) return;
    linesTable->blockSignals(true);
    linesTable->clearContents();
    const int rows = current.lines.size() + current.removed.size();
    linesTable->setRowCount(rows);
    for (int row = 0; row < rows; ++row) {
        int idx = -1;
        const Code10::LineInfo *info = infoOf(row, &idx);
        const bool removed = info->origin == Code10::LineInfo::Removed;
        const QStringList cells = removed ? current.removed.value(idx) : current.lines.value(idx);
        QString status = info->sourceLabel;
        QColor bg, fg("#333333");
        switch (info->origin) {
        case Code10::LineInfo::Operator: break;
        case Code10::LineInfo::Edited:
            status = "Corrected by the inspector — " + info->sourceLabel;
            bg = QColor("#e8f5e9");
            break;
        case Code10::LineInfo::Added:
            bg = QColor("#e8f5e9");
            break;
        case Code10::LineInfo::Removed:
            status = (info->sourceGone ? "Correction of a deleted operator line — " : "Left out by the inspector — ")
                     + info->sourceLabel;
            fg = QColor("#999999");
            break;
        }
        if (info->conflict) {
            status += " — the operator changed this line since";
            fg = QColor("#e67e22");
        }
        if (!info->intact) {
            status += " — correction altered outside AIR";
            bg = QColor("#ffcdd2");
        }
        auto put = [&](int col, const QString &text) {
            QTableWidgetItem *it = new QTableWidgetItem(text);
            if (bg.isValid()) it->setBackground(bg);
            it->setForeground(fg);
            if (removed) { QFont f = it->font(); f.setStrikeOut(true); it->setFont(f); }
            if (info->conflict) it->setToolTip("Operator's line now: " + info->operatorCells.mid(1).join(" | "));
            linesTable->setItem(row, col, it);
        };
        put(0, removed ? QString("—") : cells.value(0));
        put(1, status);
        int col = 2;
        for (int c = 0; c < columns.size(); ++c) if (fields[c]) put(col++, cells.value(c));
    }
    linesTable->blockSignals(false);
    clearLine();
}

bool RegulatorFormWidget::addLine() {
    QStringList cells = fieldValues();
    if (!canEdit || !validate(cells).isEmpty()) return false;
    cells[0].clear();
    if (DatabaseManager::instance().saveRegulatorEdit(current.editKey, Code10::shortName(kind), QString(), "ADD",
                                                      cells, QStringList()) < 0)
        return false;
    rebuild();
    emit reportChanged();
    return true;
}

bool RegulatorFormWidget::saveLine() {
    int idx = -1;
    const Code10::LineInfo *info = infoOf(selectedRow(), &idx);
    QStringList cells = fieldValues();
    if (!canEdit || !info || info->origin == Code10::LineInfo::Removed || !validate(cells).isEmpty()) return false;
    cells[0].clear();
    DatabaseManager &db = DatabaseManager::instance();
    bool ok;
    if (info->origin == Code10::LineInfo::Added) {
        ok = db.saveRegulatorEdit(current.editKey, Code10::shortName(kind), QString(), "ADD", cells, QStringList(),
                                  info->editId) > 0;
    } else if (cells.mid(1) == info->operatorCells.mid(1)) {
        // Saved back to what the operator's records say: no correction needed.
        ok = info->editId <= 0 || db.removeRegulatorEdit(current.editKey, info->editId);
    } else {
        ok = db.saveRegulatorEdit(current.editKey, Code10::shortName(kind), info->source, "EDIT", cells,
                                  info->operatorCells) > 0;
    }
    if (!ok) return false;
    rebuild();
    emit reportChanged();
    return true;
}

bool RegulatorFormWidget::deleteLine() {
    const Code10::LineInfo *info = infoOf(selectedRow());
    if (!canEdit || !info || info->origin == Code10::LineInfo::Removed) return false;
    DatabaseManager &db = DatabaseManager::instance();
    const bool ok = info->origin == Code10::LineInfo::Added
        ? db.removeRegulatorEdit(current.editKey, info->editId)
        : db.saveRegulatorEdit(current.editKey, Code10::shortName(kind), info->source, "DELETE", QStringList(),
                               info->operatorCells) > 0;
    if (!ok) return false;
    rebuild();
    emit reportChanged();
    return true;
}

bool RegulatorFormWidget::restoreLine() {
    const Code10::LineInfo *info = infoOf(selectedRow());
    if (!canEdit || !info || info->editId <= 0 || info->origin == Code10::LineInfo::Added) return false;
    if (!DatabaseManager::instance().removeRegulatorEdit(current.editKey, info->editId)) return false;
    rebuild();
    emit reportChanged();
    return true;
}
