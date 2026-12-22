#include "RecordModuleWidget.h"
#include "../Theme.h"
#include "../UiHelpers.h"
#include "../dialogs/ReauthDialog.h"
#include <QIntValidator>
#include <QRegularExpression>
#include "../../core/Session.h"
#include "../../utils/ReportGenerator.h"
#include "../../core/IaeaForms.h"
#include "../../core/Submissions.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QSettings>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QScrollArea>
#include <QHeaderView>
#include <QComboBox>
#include <QDateEdit>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QPlainTextEdit>
#include <QCheckBox>
#include <QMessageBox>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QDate>
#include <QDateTime>
#include <QShowEvent>

namespace {
// A date editor that can be left empty: unchecked means "no date".
class OptionalDate : public QWidget {
public:
    explicit OptionalDate(QWidget *parent = nullptr) : QWidget(parent) {
        QHBoxLayout *l = new QHBoxLayout(this);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(4);
        check = new QCheckBox;
        check->setToolTip("Tick to set a date");
        edit = new QDateEdit(QDate::currentDate());
        edit->setCalendarPopup(true);
        edit->setDisplayFormat("yyyy-MM-dd");
        edit->setEnabled(false);
        l->addWidget(check);
        l->addWidget(edit, 1);
        QObject::connect(check, &QCheckBox::toggled, edit, &QDateEdit::setEnabled);
    }
    QString value() const { return check->isChecked() ? edit->date().toString("yyyy-MM-dd") : QString(); }
    void setValue(const QString &v) {
        const QDate d = QDate::fromString(v, "yyyy-MM-dd");
        check->setChecked(d.isValid());
        edit->setDate(d.isValid() ? d : QDate::currentDate());
    }
    void setRequired() { check->setChecked(true); check->setVisible(false); }
    QCheckBox *check;
    QDateEdit *edit;
};

const char *kFieldType = "airFieldType";
}

RecordModuleWidget::RecordModuleWidget(const ModuleSpec &spec, QWidget *parent)
    : QWidget(parent), m_spec(spec) {
    setupUI();
    loadData();
}

void RecordModuleWidget::setupUI() {
    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    QScrollArea *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    outer->addWidget(scroll);

    QWidget *content = new QWidget;
    scroll->setWidget(content);
    QVBoxLayout *mainLayout = new QVBoxLayout(content);
    mainLayout->setContentsMargins(15, 15, 15, 15);
    mainLayout->setSpacing(10);

    // ── Title ────────────────────────────────────────────────────────────
    QLabel *title = new QLabel(QString("<h2>%1 &nbsp;%2</h2>").arg(m_spec.code, m_spec.title.toHtmlEscaped()));
    title->setStyleSheet(Theme::TITLE_STYLE);
    mainLayout->addWidget(title);

    QLabel *legal = new QLabel(QString("<b>%1</b> &nbsp;·&nbsp; %2")
                               .arg(m_spec.agreement, m_spec.legalRef.toHtmlEscaped()));
    legal->setStyleSheet("color: #003366; font-size: 9pt;");
    legal->setWordWrap(true);
    mainLayout->addWidget(legal);

    if (!m_spec.description.isEmpty()) {
        QLabel *desc = new QLabel(m_spec.description);
        desc->setWordWrap(true);
        desc->setStyleSheet(Theme::SUBTITLE_STYLE);
        mainLayout->addWidget(desc);
    }

    // ── Entry form ───────────────────────────────────────────────────────
    QGroupBox *grp = new QGroupBox("Record Details");
    grp->setStyleSheet(Theme::GB_STYLE);
    grp->setProperty(Theme::ENTRY_FORM_PROPERTY, true);
    QGridLayout *grid = new QGridLayout(grp);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(10);
    grid->setContentsMargins(10, 8, 10, 10);

    int row = 0, col = 0;
    QList<FieldSpec> multi;
    for (const FieldSpec &f : m_spec.fields) {
        if (f.type == FieldType::MultiLine) { multi << f; continue; }
        QLabel *lbl = new QLabel(f.label + (f.required ? " *" : "") + ":");
        lbl->setWordWrap(true);
        lbl->setMinimumWidth(120);
        if (!f.tooltip.isEmpty()) lbl->setToolTip(f.tooltip);
        QWidget *ed = createEditor(f);
        grid->addWidget(lbl, row, col * 2);
        grid->addWidget(ed, row, col * 2 + 1);
        if (++col == 3) { col = 0; ++row; }
    }
    if (col != 0) { col = 0; ++row; }
    for (const FieldSpec &f : multi) {
        QLabel *lbl = new QLabel(f.label + (f.required ? " *" : "") + ":");
        lbl->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        lbl->setWordWrap(true);
        lbl->setMinimumWidth(120);
        if (!f.tooltip.isEmpty()) lbl->setToolTip(f.tooltip);
        grid->addWidget(lbl, row, 0);
        grid->addWidget(createEditor(f), row, 1, 1, 5);
        ++row;
    }
    for (int c : {1, 3, 5}) grid->setColumnStretch(c, 1);

    // Buttons
    QHBoxLayout *btnLay = new QHBoxLayout;
    btnLay->setSpacing(8);
    lblEditing = new QLabel;
    lblEditing->setStyleSheet("color: #003366; font-weight: bold;");
    btnLay->addWidget(lblEditing);
    btnLay->addStretch();

    btnAdd = new QPushButton("Add Record");
    btnAdd->setStyleSheet(Theme::BTN_PRIMARY);
    btnSave = new QPushButton("Save Changes");
    btnSave->setStyleSheet(Theme::BTN_PRIMARY);
    btnSave->setEnabled(false);
    btnClear = new QPushButton("Clear Form");
    btnClear->setStyleSheet(Theme::BTN_NEUTRAL);
    for (QPushButton *b : {btnAdd, btnSave, btnClear}) {
        b->setMinimumHeight(32);
        b->setCursor(Qt::PointingHandCursor);
        b->setProperty(Theme::WRITE_PROPERTY, true);
        btnLay->addWidget(b);
    }
    connect(btnAdd, &QPushButton::clicked, this, &RecordModuleWidget::addRecord);
    connect(btnSave, &QPushButton::clicked, this, &RecordModuleWidget::saveChanges);
    connect(btnClear, &QPushButton::clicked, this, &RecordModuleWidget::clearForm);
    grid->addLayout(btnLay, row, 0, 1, 6);

    mainLayout->addWidget(grp);

    // ── Register ─────────────────────────────────────────────────────────
    QHBoxLayout *regBar = new QHBoxLayout;
    QLabel *regTitle = new QLabel("<b>Register</b>");
    regTitle->setStyleSheet("color: #003366; font-size: 10pt;");
    regBar->addWidget(regTitle);
    lblCount = new QLabel;
    lblCount->setStyleSheet("color: #555; font-size: 9pt;");
    regBar->addWidget(lblCount);
    regBar->addStretch();
    txtSearch = new QLineEdit;
    txtSearch->setPlaceholderText("Search register…");
    txtSearch->setClearButtonEnabled(true);
    txtSearch->setFixedWidth(180);
    connect(txtSearch, &QLineEdit::textChanged, this, &RecordModuleWidget::applyFilter);
    regBar->addWidget(txtSearch);

    QPushButton *btnPdf = new QPushButton("Export PDF");
    btnPdf->setStyleSheet(Theme::BTN_DARK);
    QPushButton *btnCsv = new QPushButton("Export CSV");
    btnCsv->setStyleSheet(Theme::BTN_NEUTRAL);
    btnDelete = new QPushButton("Delete Selected");
    btnDelete->setStyleSheet(Theme::BTN_DANGER);
    btnDelete->setProperty(Theme::WRITE_PROPERTY, true);
    // Operators send the lines of the page to the regulatory body for review.
    if (!m_spec.agreement.isEmpty() && !Session::instance().isSsi()) {
        btnSubmit = new QPushButton("Submit to Regulator");
        btnSubmit->setStyleSheet(Theme::BTN_PRIMARY);
        btnSubmit->setToolTip("Send the lines not yet with the regulatory body (new, returned or changed) for review");
        btnSubmit->setProperty(Theme::WRITE_PROPERTY, true);
        btnSubmit->setMinimumHeight(32);
        btnSubmit->setCursor(Qt::PointingHandCursor);
        regBar->addWidget(btnSubmit);
        connect(btnSubmit, &QPushButton::clicked, this, &RecordModuleWidget::submitToRegulator);
    }
    if (!m_spec.formExport.isEmpty()) {
        QPushButton *btnForm = new QPushButton(m_spec.formExport);
        btnForm->setStyleSheet(Theme::BTN_DARK);
        btnForm->setToolTip("Export the register in the layout of the IAEA reporting form");
        btnForm->setMinimumHeight(32);
        btnForm->setCursor(Qt::PointingHandCursor);
        regBar->addWidget(btnForm);
        connect(btnForm, &QPushButton::clicked, this, &RecordModuleWidget::exportForm);
    }
    for (QPushButton *b : {btnPdf, btnCsv, btnDelete}) {
        b->setMinimumHeight(32);
        b->setCursor(Qt::PointingHandCursor);
        regBar->addWidget(b);
    }
    connect(btnPdf, &QPushButton::clicked, this, &RecordModuleWidget::exportPDF);
    connect(btnCsv, &QPushButton::clicked, this, &RecordModuleWidget::exportCSV);
    connect(btnDelete, &QPushButton::clicked, this, &RecordModuleWidget::deleteSelected);
    mainLayout->addLayout(regBar);

    table = new QTableWidget;
    table->setColumnCount(reportColumns().size() + 1);
    QStringList headers = {"No."};
    headers << reportColumns();
    table->setHorizontalHeaderLabels(headers);
    table->verticalHeader()->setVisible(false);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setWordWrap(false);
    table->setMinimumHeight(260);
    table->setStyleSheet(Theme::TABLE_STYLE);
    UiHelpers::fitColumns(table, 280);
    connect(table, &QTableWidget::itemSelectionChanged, this, &RecordModuleWidget::onSelectionChanged);
    mainLayout->addWidget(table, 1);
}

QWidget *RecordModuleWidget::createEditor(const FieldSpec &f) {
    QWidget *w = nullptr;
    switch (f.type) {
    case FieldType::Text: {
        QLineEdit *e = new QLineEdit;
        e->setPlaceholderText(f.placeholder);
        w = e; break;
    }
    case FieldType::MultiLine: {
        QPlainTextEdit *e = new QPlainTextEdit;
        e->setPlaceholderText(f.placeholder);
        e->setFixedHeight(56);
        w = e; break;
    }
    case FieldType::Date: {
        OptionalDate *d = new OptionalDate;
        if (f.required) d->setRequired();
        w = d; break;
    }
    case FieldType::Integer: {
        QLineEdit *e = new QLineEdit;
        e->setValidator(new QIntValidator(-999999999, 999999999, e));
        e->setPlaceholderText(f.placeholder.isEmpty()
                              ? (f.key == "year" ? QString::number(QDate::currentDate().year()) : QString())
                              : f.placeholder);
        if (f.key == "year") e->setText(QString::number(QDate::currentDate().year()));
        w = e; break;
    }
    case FieldType::Decimal: {
        QDoubleSpinBox *s = new QDoubleSpinBox;
        s->setRange(0, 1e12);
        s->setDecimals(f.decimals);
        s->setGroupSeparatorShown(false);
        w = s; break;
    }
    case FieldType::Choice:
    case FieldType::EditableChoice:
    case FieldType::Element: {
        QComboBox *c = new QComboBox;
        c->addItems(f.type == FieldType::Element ? ModuleCatalog::elementOptions() : f.options);
        if (f.type == FieldType::EditableChoice) {
            c->setEditable(true);
            c->setInsertPolicy(QComboBox::NoInsert);
        }
        if (!f.required) { c->insertItem(0, QString()); c->setCurrentIndex(0); }
        w = c; break;
    }
    case FieldType::Country: {
        QComboBox *c = new QComboBox;
        Theme::populateCountryCombo(c);
        c->setCurrentIndex(-1);
        c->setEditText(QString());
        w = c; break;
    }
    case FieldType::Facility:
    case FieldType::MBA:
    case FieldType::KMP:
    case FieldType::SourceId: {
        QComboBox *c = new QComboBox;
        c->setEditable(true);
        c->setInsertPolicy(QComboBox::NoInsert);
        c->lineEdit()->setPlaceholderText("Select or type a code");
        w = c; break;
    }
    }
    if (QComboBox *c = qobject_cast<QComboBox*>(w)) {
        // Keep long option lists (countries, legal references) from widening the form.
        c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        c->setMinimumContentsLength(12);
    }
    // An explicit minimum overrides the (range-based) size hint so three
    // field pairs per row fit on a 1280-pixel screen.
    if (f.type != FieldType::MultiLine) w->setMinimumWidth(110);
    if (!f.tooltip.isEmpty()) w->setToolTip(f.tooltip);
    w->setProperty(kFieldType, static_cast<int>(f.type));
    editors.insert(f.key, w);
    return w;
}

QVariant RecordModuleWidget::editorValue(const FieldSpec &f) const {
    QWidget *w = editors.value(f.key);
    switch (f.type) {
    case FieldType::Text:      return static_cast<QLineEdit*>(w)->text().trimmed();
    case FieldType::Integer:   return static_cast<QLineEdit*>(w)->text().trimmed();
    case FieldType::MultiLine: return static_cast<QPlainTextEdit*>(w)->toPlainText().trimmed();
    case FieldType::Date:      return static_cast<OptionalDate*>(w)->value();
    case FieldType::Decimal:   return static_cast<QDoubleSpinBox*>(w)->value();
    default:                   return static_cast<QComboBox*>(w)->currentText().trimmed();
    }
}

void RecordModuleWidget::setEditorValue(const FieldSpec &f, const QVariant &value) {
    QWidget *w = editors.value(f.key);
    switch (f.type) {
    case FieldType::Text:
    case FieldType::Integer:   static_cast<QLineEdit*>(w)->setText(value.toString()); break;
    case FieldType::MultiLine: static_cast<QPlainTextEdit*>(w)->setPlainText(value.toString()); break;
    case FieldType::Date:      static_cast<OptionalDate*>(w)->setValue(value.toString()); break;
    case FieldType::Decimal:   static_cast<QDoubleSpinBox*>(w)->setValue(value.toDouble()); break;
    default: {
        QComboBox *c = static_cast<QComboBox*>(w);
        const QString v = value.toString();
        int idx = c->findText(v);
        if (idx < 0 && !v.isEmpty() && (c->isEditable())) { c->setEditText(v); break; }
        if (idx < 0 && !v.isEmpty()) { c->addItem(v); idx = c->count() - 1; }
        if (idx < 0 && c->isEditable()) { c->setCurrentIndex(-1); c->setEditText(QString()); break; }
        c->setCurrentIndex(qMax(idx, 0));
    }
    }
}

void RecordModuleWidget::refreshRegisterChoices() {
    for (const FieldSpec &f : m_spec.fields) {
        QStringList codes;
        if (f.type == FieldType::Facility)  codes = DatabaseManager::instance().registeredFacilities();
        else if (f.type == FieldType::MBA)  codes = DatabaseManager::instance().registeredMBAs();
        else if (f.type == FieldType::KMP)  codes = DatabaseManager::instance().registeredKMPs();
        else if (f.type == FieldType::SourceId) {
            for (const SafeguardsRecord &r : DatabaseManager::instance().getRecords("rs_source"))
                codes << r.payload.value("source_id").toString();
            codes.removeDuplicates();
        }
        else continue;
        QComboBox *c = static_cast<QComboBox*>(editors.value(f.key));
        const QString current = c->currentText();
        c->blockSignals(true);
        c->clear();
        c->addItems(codes);
        c->setCurrentIndex(-1);
        c->setEditText(current);
        c->blockSignals(false);
    }
}

void RecordModuleWidget::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    refreshRegisterChoices();
    loadData();
}

bool RecordModuleWidget::validate(QVariantMap &payload) {
    QStringList missing;
    for (const FieldSpec &f : m_spec.fields) {
        const QVariant v = editorValue(f);
        payload.insert(f.key, v);
        if (!f.required) continue;
        const bool empty = (f.type == FieldType::Decimal) ? false : v.toString().trimmed().isEmpty();
        if (empty) missing << f.label;
    }
    if (!missing.isEmpty()) {
        QMessageBox::warning(this, "Missing Information",
                             "Please complete the required fields:\n\n• " + missing.join("\n• "));
        return false;
    }
    if (m_spec.complete) {
        const QVariantMap before = payload;
        m_spec.complete(payload);
        for (const FieldSpec &f : m_spec.fields)
            if (payload.value(f.key) != before.value(f.key)) setEditorValue(f, payload.value(f.key));
    }
    if (m_spec.check) {
        const QStringList notes = m_spec.check(payload);
        if (!notes.isEmpty() && QMessageBox::question(this, "Please Check",
                "Before saving, please check:\n\n• " + notes.join("\n• ") + "\n\nSave the record anyway?",
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return false;
    }
    return true;
}

void RecordModuleWidget::addRecord() {
    QVariantMap payload;
    if (!validate(payload)) return;
    if (DatabaseManager::instance().addRecord(m_spec.key, payload) < 0) {
        QMessageBox::critical(this, "Error", "The record could not be saved.");
        return;
    }
    if (m_spec.apply) {
        const QString note = m_spec.apply(payload);
        if (!note.isEmpty()) QMessageBox::information(this, "Registers Updated", note);
    }
    clearForm();
    loadData();
    table->scrollToBottom();
    emit dataChanged();
}

void RecordModuleWidget::saveChanges() {
    if (editingId <= 0) return;
    if (Submissions::isLocked(m_spec.key, editingId)) {
        QMessageBox::warning(this, "Under Review", "This record is with the regulatory body for review and cannot be "
                             "changed until it is accepted or returned.");
        return;
    }
    QVariantMap payload;
    if (!validate(payload)) return;
    if (!DatabaseManager::instance().updateRecord(editingId, payload)) {
        QMessageBox::critical(this, "Error", "The changes could not be saved.");
        return;
    }
    if (m_spec.apply) {
        const QString note = m_spec.apply(payload);
        if (!note.isEmpty()) QMessageBox::information(this, "Registers Updated", note);
    }
    const int id = editingId;
    loadData();
    for (int r = 0; r < table->rowCount(); ++r)
        if (table->item(r, 0)->data(Qt::UserRole).toInt() == id) { table->selectRow(r); break; }
    emit dataChanged();
}

void RecordModuleWidget::clearForm() {
    table->clearSelection();
    editingId = 0;
    for (const FieldSpec &f : m_spec.fields) {
        QWidget *w = editors.value(f.key);
        switch (f.type) {
        case FieldType::Text:      static_cast<QLineEdit*>(w)->clear(); break;
        case FieldType::Integer:
            static_cast<QLineEdit*>(w)->setText(f.key == "year" ? QString::number(QDate::currentDate().year()) : QString());
            break;
        case FieldType::MultiLine: static_cast<QPlainTextEdit*>(w)->clear(); break;
        case FieldType::Date:
            static_cast<OptionalDate*>(w)->setValue(f.required ? QDate::currentDate().toString("yyyy-MM-dd") : QString());
            break;
        case FieldType::Decimal:   static_cast<QDoubleSpinBox*>(w)->setValue(0); break;
        default: {
            QComboBox *c = static_cast<QComboBox*>(w);
            if (c->isEditable() && f.type != FieldType::EditableChoice) { c->setCurrentIndex(-1); c->setEditText(QString()); }
            else c->setCurrentIndex(0);
        }
        }
    }
    lblEditing->clear();
    btnSave->setEnabled(false);
}

void RecordModuleWidget::onSelectionChanged() {
    const QList<QTableWidgetItem*> sel = table->selectedItems();
    if (sel.isEmpty()) return;
    const int id = table->item(sel.first()->row(), 0)->data(Qt::UserRole).toInt();
    for (const SafeguardsRecord &r : records) {
        if (r.id != id) continue;
        for (const FieldSpec &f : m_spec.fields) setEditorValue(f, r.payload.value(f.key));
        editingId = id;
        lblEditing->setText(Session::instance().canWrite()
                            ? QString("Editing record #%1").arg(id)
                            : QString("Viewing record #%1").arg(id));
        btnSave->setEnabled(true);
        break;
    }
}

void RecordModuleWidget::deleteSelected() {
    if (editingId <= 0) {
        QMessageBox::warning(this, "Select Record", "Please select a record in the register first.");
        return;
    }
    if (Submissions::isLocked(m_spec.key, editingId)) {
        QMessageBox::warning(this, "Under Review", "This record is with the regulatory body for review and cannot be "
                             "deleted until it is accepted or returned.");
        return;
    }
    if (QMessageBox::question(this, "Confirm Deletion",
            QString("Delete record #%1 from %2?\nThis action is recorded in the audit trail.")
            .arg(editingId).arg(m_spec.title),
            QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) return;
    if (!ReauthDialog::confirm(this, QString("Delete record #%1 (%2)").arg(editingId).arg(m_spec.title)))
        return;
    if (!DatabaseManager::instance().deleteRecord(editingId)) {
        QMessageBox::critical(this, "Error", "The record could not be deleted.");
        return;
    }
    clearForm();
    loadData();
    emit dataChanged();
}

QString RecordModuleWidget::displayValue(const FieldSpec &f, const QVariantMap &payload) const {
    const QVariant v = payload.value(f.key);
    if (f.type == FieldType::Decimal) {
        if (!v.isValid() || v.toString().isEmpty()) return QString();
        return QString::number(v.toDouble(), 'f', f.decimals);
    }
    return v.toString();
}

QStringList RecordModuleWidget::reportColumns() const {
    QStringList cols;
    for (const FieldSpec &f : m_spec.fields)
        if (f.inTable) cols << f.label;
    for (const ComputedColumn &c : m_spec.computed) cols << c.label;
    cols << "Regulatory review" << "Recorded by" << "Last change" << "Integrity";
    return cols;
}

void RecordModuleWidget::loadData() {
    records = DatabaseManager::instance().getRecords(m_spec.key);
    table->setSortingEnabled(false);
    table->setRowCount(0);

    int line = 1;
    for (const SafeguardsRecord &r : records) {
        const int row = table->rowCount();
        table->insertRow(row);

        QList<QPair<QString, bool>> cells;   // text, alert
        for (const FieldSpec &f : m_spec.fields)
            if (f.inTable) cells.append({displayValue(f, r.payload), false});
        for (const ComputedColumn &c : m_spec.computed)
            cells.append({c.value ? c.value(r.payload) : QString(), c.alert ? c.alert(r.payload) : false});
        const QString review = Submissions::recordState(m_spec.key, r.id, r.updatedAt.isEmpty() ? r.createdAt : r.updatedAt);
        cells.append({review, review.startsWith(Submissions::Status::Returned)});
        cells.append({r.createdBy, false});
        cells.append({r.updatedAt.isEmpty() ? r.createdAt : r.updatedAt + " (" + r.updatedBy + ")", false});
        cells.append({r.intact ? "Verified" : "ALTERED", !r.intact});

        QTableWidgetItem *no = new QTableWidgetItem(QString::number(line++));
        no->setData(Qt::UserRole, r.id);
        table->setItem(row, 0, no);
        for (int i = 0; i < cells.size(); ++i) {
            QTableWidgetItem *it = new QTableWidgetItem(cells[i].first);
            it->setToolTip(cells[i].first);
            if (cells[i].second) {
                it->setBackground(QColor(Theme::ALERT_BG));
                it->setForeground(QColor(Theme::RED));
            }
            table->setItem(row, i + 1, it);
        }
        if (!r.intact) {
            for (int c = 0; c < table->columnCount(); ++c) {
                table->item(row, c)->setBackground(QColor(Theme::ALERT_BG));
                table->item(row, c)->setForeground(QColor("red"));
                table->item(row, c)->setToolTip("SECURITY ALERT: record altered outside AIR — signature mismatch.");
            }
        }
    }

    lblCount->setText(QString("— %1 record%2").arg(records.size()).arg(records.size() == 1 ? "" : "s"));
    applyFilter(txtSearch->text());
}

void RecordModuleWidget::applyFilter(const QString &text) {
    const QString t = text.trimmed();
    for (int r = 0; r < table->rowCount(); ++r) {
        bool match = t.isEmpty();
        for (int c = 1; !match && c < table->columnCount(); ++c)
            if (table->item(r, c) && table->item(r, c)->text().contains(t, Qt::CaseInsensitive)) match = true;
        table->setRowHidden(r, !match);
    }
}

QList<QStringList> RecordModuleWidget::reportRows(bool onlyVisible) const {
    QList<QStringList> rows;
    for (int r = 0; r < table->rowCount(); ++r) {
        if (onlyVisible && table->isRowHidden(r)) continue;
        const int id = table->item(r, 0)->data(Qt::UserRole).toInt();
        for (const SafeguardsRecord &rec : records) {
            if (rec.id != id) continue;
            QStringList row;
            row << table->item(r, 0)->text();
            for (const FieldSpec &f : m_spec.fields) row << displayValue(f, rec.payload);
            for (const ComputedColumn &c : m_spec.computed) row << (c.value ? c.value(rec.payload) : QString());
            row << rec.createdBy << (rec.updatedAt.isEmpty() ? rec.createdAt : rec.updatedAt)
                << (rec.intact ? "Verified" : "ALTERED");
            rows << row;
        }
    }
    return rows;
}

void RecordModuleWidget::exportPDF() {
    const QList<QStringList> rows = reportRows(true);
    if (rows.isEmpty()) {
        QMessageBox::warning(this, "Export", "The register is empty — there is nothing to export.");
        return;
    }
    QString suggested = QString("%1_%2_%3.pdf").arg(m_spec.agreement, m_spec.code,
                         m_spec.title).replace(QRegularExpression("[^A-Za-z0-9_.-]+"), "_");
    const QString fileName = QFileDialog::getSaveFileName(this, "Export Register (PDF)", suggested, "PDF Files (*.pdf)");
    if (fileName.isEmpty()) return;

    QStringList cols = {"No."};
    for (const FieldSpec &f : m_spec.fields) cols << f.label;
    for (const ComputedColumn &c : m_spec.computed) cols << c.label;
    cols << "Recorded by" << "Last change" << "Integrity";

    ReportGenerator::RegisterReport rep;
    rep.title = QString("%1 %2").arg(m_spec.code, m_spec.title);
    rep.subtitle = QString("%1 — %2").arg(m_spec.agreement, m_spec.legalRef);
    rep.columns = cols;
    rep.rows = rows;
    if (ReportGenerator::generateRegister_PDF(fileName, rep)) {
        DatabaseManager::instance().logAudit("EXPORT", m_spec.key, QString("PDF, %1 records").arg(rows.size()));
        QMessageBox::information(this, "Export", "The report was generated successfully.");
    } else {
        QMessageBox::critical(this, "Export", "The PDF could not be generated.");
    }
}

void RecordModuleWidget::exportForm() {
    QList<SafeguardsRecord> visible;
    for (int r = 0; r < table->rowCount(); ++r) {
        if (table->isRowHidden(r)) continue;
        const int id = table->item(r, 0)->data(Qt::UserRole).toInt();
        for (const SafeguardsRecord &rec : records) if (rec.id == id) visible << rec;
    }
    if (visible.isEmpty()) {
        QMessageBox::warning(this, "Export", "The register is empty — there is nothing to export.");
        return;
    }
    QString suggested = QString("IAEA_%1_%2.pdf").arg(m_spec.code, m_spec.title)
                            .replace(QRegularExpression("[^A-Za-z0-9_.-]+"), "_");
    const QString fileName = QFileDialog::getSaveFileName(this, m_spec.formExport, suggested, "PDF Files (*.pdf)");
    if (fileName.isEmpty()) return;
    if (IaeaForms::exportForm(m_spec.key, fileName, visible)) {
        DatabaseManager::instance().logAudit("EXPORT", m_spec.key, QString("IAEA form, %1 records").arg(visible.size()));
        QMessageBox::information(this, "Export", "The IAEA form was generated successfully.");
    } else {
        QMessageBox::critical(this, "Export", "The form could not be generated.");
    }
}

void RecordModuleWidget::exportCSV() {
    const QList<QStringList> rows = reportRows(true);
    if (rows.isEmpty()) {
        QMessageBox::warning(this, "Export", "The register is empty — there is nothing to export.");
        return;
    }
    QString suggested = QString("%1_%2_%3.csv").arg(m_spec.agreement, m_spec.code,
                         m_spec.title).replace(QRegularExpression("[^A-Za-z0-9_.-]+"), "_");
    const QString fileName = QFileDialog::getSaveFileName(this, "Export Register (CSV)", suggested, "CSV Files (*.csv)");
    if (fileName.isEmpty()) return;

    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(this, "Export", "The file could not be written.");
        return;
    }
    auto esc = [](QString s) { s.replace('"', "\"\""); return '"' + s + '"'; };
    QTextStream out(&file);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    out.setCodec("UTF-8");   // Qt 6 streams are UTF-8 by default
#endif
    QStringList header = {"No."};
    for (const FieldSpec &f : m_spec.fields) header << f.label;
    for (const ComputedColumn &c : m_spec.computed) header << c.label;
    header << "Recorded by" << "Last change" << "Integrity";
    QStringList h; for (const QString &s : header) h << esc(s);
    out << h.join(',') << "\n";
    for (const QStringList &row : rows) {
        QStringList cells; for (const QString &s : row) cells << esc(s);
        out << cells.join(',') << "\n";
    }
    file.close();
    DatabaseManager::instance().logAudit("EXPORT", m_spec.key, QString("CSV, %1 records").arg(rows.size()));
    QMessageBox::information(this, "Export", "The register was exported successfully.");
}

void RecordModuleWidget::submitToRegulator() {
    const QList<int> pending = Submissions::pendingRecords(m_spec.key);
    if (pending.isEmpty()) {
        QMessageBox::information(this, "Submit to Regulator",
            "Every line of this page is already with the regulatory body, or there are no lines.");
        return;
    }
    int withIssues = 0;
    QStringList examples;
    for (const SafeguardsRecord &r : records) {
        if (!pending.contains(r.id)) continue;
        const QStringList iss = Submissions::completeness(m_spec.key, r.payload);
        if (iss.isEmpty()) continue;
        ++withIssues;
        if (examples.size() < 4) examples << QString("line #%1: %2").arg(r.id).arg(iss.first());
    }
    QDialog dlg(this);
    dlg.setWindowTitle("Submit to Regulator");
    QFormLayout *f = new QFormLayout(&dlg);
    QLabel *what = new QLabel(QString("<b>%1 %2</b><br>%3 line(s) to send (new, returned or changed).%4")
        .arg(m_spec.code, m_spec.title.toHtmlEscaped()).arg(pending.size())
        .arg(withIssues ? QString("<br><span style='color:#c0392b;'>%1 line(s) lack what the IAEA format needs (%2). "
                                  "Complete them first, or submit and let the regulatory body complete them.</span>")
                              .arg(withIssues).arg(examples.join("; ").toHtmlEscaped())
                        : QString("<br><span style='color:#27ae60;'>Every line is complete.</span>")));
    what->setWordWrap(true);
    f->addRow(what);
    QLineEdit *facility = new QLineEdit(QSettings().value("Org/facility").toString());
    QCheckBox *usePeriod = new QCheckBox("The lines cover a reporting period");
    OptionalDate *from = new OptionalDate, *to = new OptionalDate;
    from->check->setVisible(false); to->check->setVisible(false);
    from->edit->setEnabled(false); to->edit->setEnabled(false);
    connect(usePeriod, &QCheckBox::toggled, from->edit, &QDateEdit::setEnabled);
    connect(usePeriod, &QCheckBox::toggled, to->edit, &QDateEdit::setEnabled);
    QPlainTextEdit *comment = new QPlainTextEdit;
    comment->setFixedHeight(60);
    f->addRow("Facility / licensee:", facility);
    f->addRow(usePeriod);
    f->addRow("Period from:", from);
    f->addRow("Period to:", to);
    f->addRow("Comment:", comment);
    QDialogButtonBox *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    bb->button(QDialogButtonBox::Ok)->setText("Submit");
    f->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    if (!ReauthDialog::confirm(this, QString("Submit %1 %2 to the regulatory body").arg(m_spec.code, m_spec.title)))
        return;
    const int id = Submissions::submitRecords(m_spec.key, pending, facility->text(), comment->toPlainText(),
                                              usePeriod->isChecked() ? from->edit->date() : QDate(),
                                              usePeriod->isChecked() ? to->edit->date() : QDate());
    if (id < 0) {
        QMessageBox::critical(this, "Submit to Regulator", "The submission could not be made.");
        return;
    }
    loadData();
    emit dataChanged();
    QMessageBox::information(this, "Submit to Regulator",
        QString("Submission #%1 is with the regulatory body (%2 line(s)). The lines are locked until it is accepted "
                "or returned.\n\nFollow it, or save the exchange file for a regulatory body on another computer, under "
                "\"Submissions to the Regulator\" in this menu.").arg(id).arg(pending.size()));
}
