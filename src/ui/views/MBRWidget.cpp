#include "MBRWidget.h"
#include <QScrollArea>
#include "../dialogs/ReauthDialog.h"
#include "../UiHelpers.h"
#include <QMap>
#include <QtMath>
#include "../../db/DatabaseManager.h"
#include "../../utils/ReportGenerator.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QHeaderView>
#include <QFileDialog>
#include <QMessageBox>
#include <QDebug>
#include <QSqlQuery>
#include <QPushButton>
#include <QSettings>

static const QString GB_STYLE =
    "QGroupBox {"
    "  border: 2px solid #003366;"
    "  border-radius: 4px;"
    "  margin-top: 24px;"
    "  padding-top: 16px;"
    "  padding-left: 8px;"
    "  padding-right: 8px;"
    "  padding-bottom: 8px;"
    "  font-weight: bold;"
    "  color: #003366;"
    "  background-color: white;"
    "}"
    "QGroupBox::title {"
    "  subcontrol-origin: margin;"
    "  subcontrol-position: top left;"
    "  left: 12px;"
    "  top: 4px;"
    "  padding: 0px 4px;"
    "  background-color: transparent;"
    "  color: #003366;"
    "}";

static const QString BTN_PRIMARY =
    "QPushButton {"
    "  background-color: #0056b3; color: white; font-weight: bold;"
    "  padding: 8px 16px; border-radius: 4px; border: none; font-size: 10pt;"
    "}"
    "QPushButton:hover { background-color: #004494; }";



static const QString BTN_NEUTRAL =
    "QPushButton {"
    "  background-color: #ecf0f1; color: #003366; font-weight: bold;"
    "  padding: 8px 12px; border-radius: 4px; border: 1px solid #003366; font-size: 10pt;"
    "}"
    "QPushButton:hover { background-color: #003366; color: white; }";

// ── Full IAEA country list (code + name) ──────────────────────────────────

// ─────────────────────────────────────────────────────────────────────────

MBRWidget::MBRWidget(QWidget *parent) : QWidget(parent) {
    setupUI();
}

void MBRWidget::setupUI() {
    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    QScrollArea *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    outer->addWidget(scroll);
    contentWidget = new QWidget;
    scroll->setWidget(contentWidget);

    QVBoxLayout *mainLayout = new QVBoxLayout(contentWidget);
    mainLayout->setContentsMargins(15, 15, 15, 15);
    mainLayout->setSpacing(10);

    QLabel *title = new QLabel("<h2>2.5 &nbsp;Material Balance Report (MBR)</h2>");
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet("color: #003366; font-weight: bold; padding: 6px 0px;");
    mainLayout->addWidget(title);

    setupHeader();
    setupInputForm();
    setupTable();
    setupMufPanel();
    loadData();
}

void MBRWidget::setupHeader() {
    QGroupBox *headerGrp = new QGroupBox("Report Information");
    headerGrp->setStyleSheet(GB_STYLE);

    QGridLayout *grid = new QGridLayout(headerGrp);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(10);
    grid->setContentsMargins(10, 8, 10, 10);

    // ── Country: searchable combo with full IAEA list ──
    grid->addWidget(new QLabel("Country:"), 0, 0);
    comboCountry = new QComboBox();
    Theme::populateCountryCombo(comboCountry);
    grid->addWidget(comboCountry, 0, 1);

    grid->addWidget(new QLabel("Reporting Period From:"), 0, 2);
    QSettings period;
    dateFrom = new QDateEdit(QDate::fromString(period.value("MBR/periodFrom",
        QDate(QDate::currentDate().year(), 1, 1).toString("yyyy-MM-dd")).toString(), "yyyy-MM-dd"));
    dateFrom->setCalendarPopup(true);
    dateFrom->setDisplayFormat("yyyy-MM-dd");
    grid->addWidget(dateFrom, 0, 3);

    grid->addWidget(new QLabel("To:"), 0, 4);
    dateTo = new QDateEdit(QDate::fromString(period.value("MBR/periodTo",
        QDate::currentDate().toString("yyyy-MM-dd")).toString(), "yyyy-MM-dd"));
    dateTo->setCalendarPopup(true);
    dateTo->setDisplayFormat("yyyy-MM-dd");
    grid->addWidget(dateTo, 0, 5);

    // ── Facility: editable with placeholder ──
    grid->addWidget(new QLabel("Facility:"), 1, 0);
    txtFacility = new QLineEdit();
    txtFacility->setPlaceholderText("Facility name");
    txtFacility->setText(Theme::defaultFacility());
    grid->addWidget(txtFacility, 1, 1, 1, 3);

    // ── Report No: spinbox (numbers only) ──
    grid->addWidget(new QLabel("Report No:"), 1, 4);
    spinReportNo = new QSpinBox();
    spinReportNo->setRange(1, 99999);
    spinReportNo->setValue(period.value("MBR/reportNo", "1").toInt());
    grid->addWidget(spinReportNo, 1, 5);

    // ── MBA: editable combo — user can type new ones, saved for reuse ──
    grid->addWidget(new QLabel("Material Balance Area:"), 2, 0);

    QHBoxLayout *mbaLay = new QHBoxLayout;
    mbaLay->setSpacing(6);

    comboMBA = new QComboBox();
    comboMBA->setEditable(true);
    comboMBA->setInsertPolicy(QComboBox::NoInsert); // We handle insert manually
    // MBAs from the CSA facility register plus locally saved codes
    UiHelpers::fillMbaCombo(comboMBA, "MBR/savedMBAs");
    if (period.contains("MBR/mba")) comboMBA->setEditText(period.value("MBR/mba").toString());

    // Save MBA button
    QPushButton *btnSaveMBA = new QPushButton("Save MBA");
    btnSaveMBA->setStyleSheet(BTN_NEUTRAL);
    btnSaveMBA->setFixedHeight(30);
    btnSaveMBA->setToolTip("Save current MBA text for future use");
    btnSaveMBA->setCursor(Qt::PointingHandCursor);
    btnSaveMBA->setProperty(Theme::WRITE_PROPERTY, true);
    connect(btnSaveMBA, &QPushButton::clicked, [this](){
        QString text = comboMBA->currentText().trimmed();
        if (text.isEmpty()) return;
        if (comboMBA->findText(text) < 0) {
            comboMBA->addItem(text);
            // Persist to QSettings
            QSettings s;
            QStringList saved = s.value("MBR/savedMBAs").toStringList();
            if (!saved.contains(text)) {
                saved << text;
                s.setValue("MBR/savedMBAs", saved);
            }
            QMessageBox::information(this, "MBA Saved",
                QString("'%1' has been saved and will be available in future sessions.").arg(text));
        } else {
            QMessageBox::information(this, "MBA Exists",
                QString("'%1' is already in the list.").arg(text));
        }
    });

    mbaLay->addWidget(comboMBA, 1);
    mbaLay->addWidget(btnSaveMBA);
    grid->addLayout(mbaLay, 2, 1, 1, 3);

    QLabel *periodNote = new QLabel("The ICD totals below follow this period and MBA.");
    periodNote->setStyleSheet("color: #555; font-size: 9pt; font-weight: normal;");
    grid->addWidget(periodNote, 2, 4, 1, 2);

    // The MBR period and MBA select the ICD lines totalled in the report.
    connect(dateFrom, &QDateEdit::dateChanged, this, &MBRWidget::periodChanged);
    connect(dateTo, &QDateEdit::dateChanged, this, &MBRWidget::periodChanged);
    connect(spinReportNo, QOverload<int>::of(&QSpinBox::valueChanged), this, &MBRWidget::periodChanged);
    connect(comboMBA, QOverload<int>::of(&QComboBox::activated), this, &MBRWidget::periodChanged);
    connect(comboMBA->lineEdit(), &QLineEdit::editingFinished, this, &MBRWidget::periodChanged);

    contentWidget->layout()->addWidget(headerGrp);
}

void MBRWidget::setupInputForm() {
    QGroupBox *grp = new QGroupBox("Add Accountancy Entry");
    grp->setStyleSheet(GB_STYLE);
    grp->setProperty(Theme::ENTRY_FORM_PROPERTY, true);

    QGridLayout *grid = new QGridLayout(grp);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(10);
    grid->setContentsMargins(10, 8, 10, 10);

    // Row 0: Entry Name | Element | Weight
    grid->addWidget(new QLabel("Entry Name:"), 0, 0);
    comboEntryName = new QComboBox();
    comboEntryName->addItems({"PB", "RD", "RF", "RS", "NP", "GA", "DU", "DQ",
                              "SD", "SF", "LN", "LD", "LA", "EU", "EQ", "TU", "TW",
                              "BA", "PE", "MF"});
    comboEntryName->setToolTip("PB beginning physical inventory · RD/RF/RS/NP/GA/DU/DQ increases · "
                               "SD/SF/LN/LD/LA/EU/EQ/TU/TW decreases · PE ending physical inventory · "
                               "MF material unaccounted for");
    grid->addWidget(comboEntryName, 0, 1);

    grid->addWidget(new QLabel("Element:"), 0, 2);
    comboElement = new QComboBox();
    comboElement->addItems({"E — Enriched U", "N — Natural U", "D — Depleted U",
                             "P — Plutonium",  "T — Thorium"});
    grid->addWidget(comboElement, 0, 3);

    grid->addWidget(new QLabel("Weight of Element:"), 0, 4);
    spinWeight = new QDoubleSpinBox();
    spinWeight->setRange(-99999999, 99999999);
    spinWeight->setDecimals(2);
    grid->addWidget(spinWeight, 0, 5);

    // Row 1: Unit | Fissile Weight | Isotope Code (selectable)
    grid->addWidget(new QLabel("Unit (Kg/g):"), 1, 0);
    comboUnit = new QComboBox();
    comboUnit->addItems({"G", "KG"});
    grid->addWidget(comboUnit, 1, 1);

    grid->addWidget(new QLabel("Fissile Weight (g):"), 1, 2);
    spinFissile = new QDoubleSpinBox();
    spinFissile->setRange(-99999999, 99999999);
    spinFissile->setDecimals(2);
    grid->addWidget(spinFissile, 1, 3);

    // Isotope code — selectable like Element, matching IAEA codes
    grid->addWidget(new QLabel("Isotope Code:"), 1, 4);
    comboIsotopeCode = new QComboBox();
    comboIsotopeCode->addItems({
        "G — U-235 (Enriched)",
        "H — U-233",
        "C — U-235 (Natural/Depleted)",
        "F — Pu-239",
        "J — Pu-241",
        "N — Np-237",
        "T — Th-232",
        "X — Other"
    });
    grid->addWidget(comboIsotopeCode, 1, 5);

    // Row 2: Continuation | Report No (entry-level) | Buttons
    grid->addWidget(new QLabel("Continuation:"), 2, 0);
    txtContinuation = new QLineEdit();
    txtContinuation->setPlaceholderText("e.g. 1, 2 ...");
    grid->addWidget(txtContinuation, 2, 1);

    grid->addWidget(new QLabel("Entry Report No:"), 2, 2);
    spinEntryReportNo = new QSpinBox();
    spinEntryReportNo->setRange(1, 99999);
    spinEntryReportNo->setValue(1);
    grid->addWidget(spinEntryReportNo, 2, 3);

    contentWidget->layout()->addWidget(grp);

    buttons = UiHelpers::makeRecordButtons();
    btnExport = buttons.exportPdf;
    connect(buttons.add, &QPushButton::clicked, this, &MBRWidget::addEntry);
    connect(buttons.save, &QPushButton::clicked, this, &MBRWidget::saveChanges);
    connect(buttons.clear, &QPushButton::clicked, this, &MBRWidget::clearForm);
    connect(buttons.exportPdf, &QPushButton::clicked, this, &MBRWidget::exportPDF);
    connect(buttons.remove, &QPushButton::clicked, this, &MBRWidget::deleteEntry);
    static_cast<QVBoxLayout*>(contentWidget->layout())->addLayout(buttons.layout);
    contentWidget->layout()->addWidget(UiHelpers::derivedNote(
        "Lines shaded grey are the totals of the Inventory Change Document (2.3) for the reporting period and "
        "MBA above, per change code and element; they update themselves. Enter here the physical inventories "
        "(PB, PE), adjustments (BA) and anything the ICD does not contain."));
}

void MBRWidget::setupTable() {
    table = new QTableWidget();
    table->setColumnCount(9);

    table->setHorizontalHeaderLabels({
        "Entry No.", "Continuation", "Entry\nName",
        "Element", "Weight of Element", "Unit Kg/g",
        "Weight Of Fissile\nIsotopes\n(Uranium Only)\n(G)",
        "Isotope Code", "Report\nNo"
    });

    table->verticalHeader()->setVisible(false);
    table->setAlternatingRowColors(false);   // grey rows mark lines generated from the ICD
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setStyleSheet(
        "QHeaderView::section { background-color: #f0f0f0; font-weight: bold;"
        "  border: 1px solid #ccc; padding: 4px; color: #003366; }"
        "QTableWidget { border: 1px solid #003366; gridline-color: #e0e0e0; }"
    );

    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table->setColumnWidth(0, 70);
    table->setColumnWidth(1, 90);
    table->setColumnWidth(2, 60);
    table->setColumnWidth(3, 60);
    table->setColumnWidth(5, 70);
    table->setColumnWidth(7, 90);
    table->setColumnWidth(8, 70);
    table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);

    table->setMinimumHeight(260);
    connect(table, &QTableWidget::itemSelectionChanged, this, &MBRWidget::loadSelected);
    contentWidget->layout()->addWidget(table);
}

// ─────────────────────────────────────────────────────────────────────────
// DATA OPERATIONS
// ─────────────────────────────────────────────────────────────────────────

QMap<QString, QVariant> MBRWidget::formData() const {
    QMap<QString, QVariant> data;
    data["continuation"] = txtContinuation->text();
    data["entry_name"]   = comboEntryName->currentText();
    data["element"]      = comboElement->currentText().left(1);     // "E — Enriched U" → "E"
    data["weight"]       = spinWeight->value();
    data["unit"]         = comboUnit->currentText();
    data["fissile"]      = spinFissile->value();
    data["isotope"]      = comboIsotopeCode->currentText().left(1);
    data["report_no"]    = QString::number(spinEntryReportNo->value());
    return data;
}

void MBRWidget::addEntry() {
    if (DatabaseManager::instance().addMBREntry(formData())) {
        clearForm();
        loadData();
        emit dataChanged();
    } else {
        QMessageBox::critical(this, "Error", "Failed to save to database.");
    }
}

void MBRWidget::saveChanges() {
    if (editingId <= 0) {
        QMessageBox::warning(this, "Select Entry", "Select an entry in the table to change it.");
        return;
    }
    if (!ReauthDialog::confirm(this, "Change MBR entry " + comboEntryName->currentText())) return;
    if (DatabaseManager::instance().updateMBREntry(editingId, formData())) {
        clearForm();
        loadData();
        emit dataChanged();
    } else {
        QMessageBox::critical(this, "Error", "Failed to save the changes.");
    }
}

static void selectPrefix(QComboBox *combo, const QString &prefix) {
    if (prefix.isEmpty()) return;
    for (int i = 0; i < combo->count(); ++i)
        if (combo->itemText(i).startsWith(prefix)) { combo->setCurrentIndex(i); return; }
}

void MBRWidget::loadSelected() {
    const int row = table->currentRow();
    if (row < 0 || !table->item(row, 0) || table->selectedItems().isEmpty()) return;
    const int id = table->item(row, 0)->data(Qt::UserRole).toInt();
    const QVariantMap r = DatabaseManager::instance().getRow("mbr_entries", id);
    if (r.isEmpty()) return;
    editingId = id;
    txtContinuation->setText(r["continuation"].toString());
    const int n = comboEntryName->findText(r["entry_name"].toString());
    if (n >= 0) comboEntryName->setCurrentIndex(n);
    selectPrefix(comboElement, r["element"].toString());
    spinWeight->setValue(r["weight"].toDouble());
    const int u = comboUnit->findText(r["unit"].toString().toUpper());
    if (u >= 0) comboUnit->setCurrentIndex(u);
    spinFissile->setValue(r["fissile"].toDouble());
    selectPrefix(comboIsotopeCode, r["isotope"].toString());
    if (r["report_no"].toInt() > 0) spinEntryReportNo->setValue(r["report_no"].toInt());
    UiHelpers::setEditing(buttons, id, QString("entry %1 (%2)").arg(table->item(row, 0)->text(),
                          r["entry_name"].toString()), !r.value("source").toString().isEmpty());
}

void MBRWidget::clearForm() {
    editingId = 0;
    table->blockSignals(true);
    table->clearSelection();
    table->setCurrentItem(nullptr);
    table->blockSignals(false);
    txtContinuation->clear();
    comboEntryName->setCurrentIndex(0);
    comboElement->setCurrentIndex(0);
    spinWeight->setValue(0);
    comboUnit->setCurrentIndex(0);
    spinFissile->setValue(0);
    comboIsotopeCode->setCurrentIndex(0);
    UiHelpers::setEditing(buttons, 0);
}

void MBRWidget::periodChanged() {
    if (dateFrom->date() > dateTo->date()) return;
    DatabaseManager::instance().setMbrPeriod(comboMBA->currentText().trimmed(), dateFrom->date(),
                                             dateTo->date(), QString::number(spinReportNo->value()));
    loadData();
    emit dataChanged();
}

void MBRWidget::deleteEntry() {
    int row = table->currentRow();
    if (row < 0 || editingId <= 0) {
        QMessageBox::warning(this, "Select Entry", "Please select an entry to delete.");
        return;
    }

    int id = table->item(row, 0)->data(Qt::UserRole).toInt();
    if (!DatabaseManager::instance().derivedSource("mbr_entries", id).isEmpty()) {
        QMessageBox::information(this, "Generated from the ICD",
            "This line is the total of the Inventory Change Document (2.3) for the reporting period. "
            "Change the ICD lines, or the period and MBA above.");
        return;
    }
    if (QMessageBox::question(this, "Confirm", "Delete this entry?") == QMessageBox::Yes) {
        if (!ReauthDialog::confirm(this, "Delete MBR entry " + table->item(row, 0)->text())) return;
        if (DatabaseManager::instance().deleteMBREntry(id)) {
            clearForm();
            loadData();
            emit dataChanged();
        }
    }
}

void MBRWidget::loadData() {
    table->blockSignals(true);
    table->setRowCount(0);
    QSqlQuery q = DatabaseManager::instance().getMBREntries();

    int line = 1;
    int reselect = -1;
    while (q.next()) {
        int r = table->rowCount();
        table->insertRow(r);

        int dbID = q.value("id").toInt();
        if (dbID == editingId) reselect = r;
        QTableWidgetItem *itemLine = new QTableWidgetItem(QString::number(line++));
        itemLine->setData(Qt::UserRole, dbID);
        table->setItem(r, 0, itemLine);

        table->setItem(r, 1, new QTableWidgetItem(q.value("continuation").toString()));
        table->setItem(r, 2, new QTableWidgetItem(q.value("entry_name").toString()));
        table->setItem(r, 3, new QTableWidgetItem(q.value("element").toString()));

        double w = q.value("weight").toDouble();
        double f = q.value("fissile").toDouble();

        table->setItem(r, 4, new QTableWidgetItem(QString::number(w, 'f', w == qRound(w) ? 0 : 2)));
        table->setItem(r, 5, new QTableWidgetItem(q.value("unit").toString()));
        table->setItem(r, 6, new QTableWidgetItem(QString::number(f, 'f', f == qRound(f) ? 0 : 2)));
        table->setItem(r, 7, new QTableWidgetItem(q.value("isotope").toString()));
        table->setItem(r, 8, new QTableWidgetItem(q.value("report_no").toString()));
        if (!q.value("source").toString().isEmpty())
            UiHelpers::shadeDerivedRow(table, r, "Total of the ICD (2.3) for the reporting period");
    }
    if (reselect >= 0) table->selectRow(reselect);
    else if (editingId > 0) { editingId = 0; UiHelpers::setEditing(buttons, 0); }
    table->blockSignals(false);
    updateMuf();
}

void MBRWidget::exportPDF() {
    if (table->rowCount() == 0) {
        QMessageBox::warning(this, "Export Error", "The list is empty. Add entries first.");
        return;
    }

    QString fileName = QFileDialog::getSaveFileName(
        this, "Save MBR", "MBR_Report.pdf", "PDF Files (*.pdf)");
    if (fileName.isEmpty()) return;

    // Extract country code from combo (e.g. "AT — Austria" → "AT")
    QString countryCode = comboCountry->currentData().toString();
    if (countryCode.isEmpty())
        countryCode = comboCountry->currentText().left(2).toUpper();

    QMap<QString, QString> headerData;
    headerData["country"]    = countryCode;
    headerData["facility"]   = txtFacility->text();
    headerData["mba"]        = comboMBA->currentText();
    headerData["periodFrom"] = dateFrom->text();
    headerData["periodTo"]   = dateTo->text();
    headerData["reportNo"]   = QString::number(spinReportNo->value());

    if (ReportGenerator::generateMBR_PDF(fileName, headerData, table)) {
        DatabaseManager::instance().logAudit("EXPORT", "MBR", "Material Balance Report PDF");
        QMessageBox::information(this, "Success", "MBR PDF generated successfully.");
    } else {
        QMessageBox::critical(this, "Error", "Failed to generate PDF.");
    }
}

// ─────────────────────────────────────────────────────────────────────────
// MATERIAL BALANCE EVALUATION (MUF)
//   Book ending inventory = PB + increases − decreases
//   MUF = book ending inventory − PE (ending physical inventory)
// ─────────────────────────────────────────────────────────────────────────

void MBRWidget::setupMufPanel() {
    QGroupBox *grp = new QGroupBox("Material Balance Evaluation — Material Unaccounted For (MUF)");
    grp->setStyleSheet(GB_STYLE);
    QVBoxLayout *lay = new QVBoxLayout(grp);
    lay->setContentsMargins(10, 8, 10, 10);

    mufTable = new QTableWidget(0, 8);
    mufTable->setHorizontalHeaderLabels({"Element", "PB (g)", "Increases (g)", "Decreases (g)",
                                         "Book ending (g)", "PE (g)", "MUF (g)", "MUF % of book"});
    mufTable->verticalHeader()->setVisible(false);
    mufTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    mufTable->setSelectionMode(QAbstractItemView::NoSelection);
    mufTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    mufTable->setStyleSheet(
        "QHeaderView::section { background-color: #f0f0f0; font-weight: bold;"
        "  border: 1px solid #ccc; padding: 4px; color: #003366; }"
        "QTableWidget { border: 1px solid #003366; gridline-color: #e0e0e0; }");
    mufTable->setFixedHeight(120);
    lay->addWidget(mufTable);

    QHBoxLayout *bar = new QHBoxLayout;
    QLabel *note = new QLabel("Computed from the entries above (KG converted to g). Rows without a PE entry "
                              "show the book inventory only.");
    note->setStyleSheet("color: #555; font-size: 9pt; font-weight: normal;");
    note->setWordWrap(true);
    bar->addWidget(note, 1);
    QPushButton *btnMf = new QPushButton("Record MF Lines");
    btnMf->setStyleSheet(BTN_PRIMARY);
    btnMf->setMinimumHeight(32);
    btnMf->setCursor(Qt::PointingHandCursor);
    btnMf->setToolTip("Add an MF entry for each element with a computed MUF");
    btnMf->setProperty(Theme::WRITE_PROPERTY, true);
    connect(btnMf, &QPushButton::clicked, this, &MBRWidget::recordMufLines);
    bar->addWidget(btnMf);
    lay->addLayout(bar);

    contentWidget->layout()->addWidget(grp);
}

void MBRWidget::updateMuf() {
    if (!mufTable) return;
    static const QStringList increases = {"RD", "RF", "RS", "RN", "NP", "GA", "DU", "DQ"};
    static const QStringList decreases = {"SD", "SF", "SN", "LN", "LD", "LA", "LE", "EU", "EQ", "TU", "TW"};

    struct Bal { double pb = 0, inc = 0, dec = 0, pe = 0; bool hasPE = false; };
    QMap<QString, Bal> bal;
    QSqlQuery q = DatabaseManager::instance().getMBREntries();
    while (q.next()) {
        const QString name = q.value("entry_name").toString().toUpper();
        const QString el = q.value("element").toString();
        double w = q.value("weight").toDouble();
        if (q.value("unit").toString().toUpper() == "KG") w *= 1000.0;
        Bal &b = bal[el];
        if (name == "PB") b.pb += w;
        else if (name == "PE") { b.pe += w; b.hasPE = true; }
        else if (increases.contains(name)) b.inc += w;
        else if (decreases.contains(name)) b.dec += w;
    }

    mufTable->setRowCount(0);
    mufResults.clear();
    for (auto it = bal.cbegin(); it != bal.cend(); ++it) {
        const Bal &b = it.value();
        const double book = b.pb + b.inc - b.dec;
        const int r = mufTable->rowCount();
        mufTable->insertRow(r);
        auto cell = [&](int c, const QString &t) {
            QTableWidgetItem *i = new QTableWidgetItem(t);
            i->setTextAlignment(Qt::AlignCenter);
            mufTable->setItem(r, c, i);
            return i;
        };
        cell(0, it.key());
        cell(1, QString::number(b.pb, 'f', 2));
        cell(2, QString::number(b.inc, 'f', 2));
        cell(3, QString::number(b.dec, 'f', 2));
        QTableWidgetItem *bk = cell(4, QString::number(book, 'f', 2));
        bk->setBackground(QColor("#e8f5e9"));
        if (b.hasPE) {
            const double muf = book - b.pe;
            const double pct = qFuzzyIsNull(book) ? 0 : muf / book * 100.0;
            cell(5, QString::number(b.pe, 'f', 2));
            QTableWidgetItem *m = cell(6, QString::number(muf, 'f', 2));
            QTableWidgetItem *p = cell(7, QString::number(pct, 'f', 3) + " %");
            if (qAbs(pct) >= 0.5) {
                for (QTableWidgetItem *x : {m, p}) { x->setBackground(QColor("#ffcdd2")); x->setForeground(QColor("#c0392b")); }
            }
            if (!qFuzzyIsNull(muf)) mufResults.insert(it.key(), muf);
        } else {
            cell(5, "—"); cell(6, "—"); cell(7, "—");
        }
    }
}

void MBRWidget::recordMufLines() {
    if (mufResults.isEmpty()) {
        QMessageBox::information(this, "MUF", "No MUF to record: enter PB, the inventory changes and PE for each element first.");
        return;
    }
    QStringList lines;
    for (auto it = mufResults.cbegin(); it != mufResults.cend(); ++it)
        lines << QString("%1: %2 g").arg(it.key()).arg(it.value(), 0, 'f', 2);
    if (QMessageBox::question(this, "Record MF Lines",
            "Add the following MF (material unaccounted for) entries?\n\n" + lines.join("\n"),
            QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) return;

    for (auto it = mufResults.cbegin(); it != mufResults.cend(); ++it) {
        QMap<QString, QVariant> data;
        data["continuation"] = "";
        data["entry_name"] = "MF";
        data["element"] = it.key();
        data["weight"] = it.value();
        data["unit"] = "G";
        data["fissile"] = 0.0;
        data["isotope"] = "";
        data["report_no"] = QString::number(spinReportNo->value());
        DatabaseManager::instance().addMBREntry(data);
    }
    loadData();
    emit dataChanged();
}

void MBRWidget::refreshMBAList() {
    UiHelpers::fillMbaCombo(comboMBA, "MBR/savedMBAs");
}
