#include "ReceiptWidget.h"
#include "../dialogs/ReauthDialog.h"
#include "../UiHelpers.h"
#include "../../db/DatabaseManager.h"
#include "../../utils/ReportGenerator.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QHeaderView>
#include <QMessageBox>
#include <QDebug>
#include <QMap>
#include <QPushButton>
#include <QDate>
#include <QFileDialog>
#include <QSqlDatabase>
#include <QSettings>
#include <QCompleter>
#include <QPushButton>

// ── Shared GroupBox style — same as MBRWidget ──────────────────────────────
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

// ── Shared button styles — same across all widgets ─────────────────────────



// ──────────────────────────────────────────────────────────────────────────


ReceiptWidget::ReceiptWidget(QWidget *parent) : QWidget(parent) {
    setupUI();
    refreshMBAList();
    refreshTable();
}

void ReceiptWidget::setupUI() {
    QVBoxLayout *mainLayout = UiHelpers::scrollableLayout(this);
    mainLayout->setContentsMargins(15, 15, 15, 15);
    mainLayout->setSpacing(12);

    QLabel *title = new QLabel("<h2>2.3 &nbsp;Inventory Change Document (ICD)</h2>");
    title->setStyleSheet("color: #003366;");
    mainLayout->addWidget(title);

    setupReportHeader(mainLayout);
    setupInputForm(mainLayout);
    setupTable(mainLayout);
}

void ReceiptWidget::setupReportHeader(QVBoxLayout *layout) {
    QGroupBox *grp = new QGroupBox("Report Information");
    grp->setStyleSheet(GB_STYLE);

    QGridLayout *grid = new QGridLayout(grp);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(10);
    grid->setContentsMargins(10, 8, 10, 10);

    // Row 0: Country (searchable IAEA list) | Report Date
    grid->addWidget(new QLabel("Country:"), 0, 0);
    comboCountry = new QComboBox();
    Theme::populateCountryCombo(comboCountry);
    grid->addWidget(comboCountry, 0, 1);

    grid->addWidget(new QLabel("Report Date:"), 0, 2);
    dateReport = new QDateEdit(QDate::currentDate());
    dateReport->setDisplayFormat("yyyy-MM-dd"); dateReport->setCalendarPopup(true);
    grid->addWidget(dateReport, 0, 3);

    // Row 1: Facility (editable+placeholder) | Report No (spinbox)
    grid->addWidget(new QLabel("Facility:"), 1, 0);
    txtFacility = new QLineEdit();
    txtFacility->setPlaceholderText("Facility name");
    txtFacility->setText(Theme::defaultFacility());
    grid->addWidget(txtFacility, 1, 1);

    grid->addWidget(new QLabel("Report No:"), 1, 2);
    spinReportNo = new QSpinBox(); spinReportNo->setRange(1, 99999); spinReportNo->setValue(1);
    grid->addWidget(spinReportNo, 1, 3);

    // Row 2: MBA (editable + Save button)
    grid->addWidget(new QLabel("MBA:"), 2, 0);
    QHBoxLayout *mbaLay = new QHBoxLayout; mbaLay->setSpacing(6);
    comboMBA = new QComboBox(); comboMBA->setEditable(true);
    comboMBA->setInsertPolicy(QComboBox::NoInsert);
    UiHelpers::fillMbaCombo(comboMBA, "ICR/savedMBAs");
    QPushButton *btnSaveMBA = new QPushButton("Save MBA");
    btnSaveMBA->setStyleSheet(
        "QPushButton { background-color:#ecf0f1; color:#003366; font-weight:bold;"
        "  padding:6px 10px; border-radius:4px; border:1px solid #003366; font-size:9pt; }"
        "QPushButton:hover { background-color:#003366; color:white; }");
    btnSaveMBA->setFixedHeight(30); btnSaveMBA->setCursor(Qt::PointingHandCursor);
    btnSaveMBA->setProperty(Theme::WRITE_PROPERTY, true);
    btnSaveMBA->setToolTip("Keep this MBA code in the list on this computer.\nRegister MBAs permanently in CSA → 2.1 Facility & MBA Setup.");
    connect(btnSaveMBA, &QPushButton::clicked, [this](){
        QString t = comboMBA->currentText().trimmed(); if (t.isEmpty()) return;
        if (comboMBA->findText(t) < 0) {
            comboMBA->addItem(t); QSettings s;
            QStringList sv = s.value("ICR/savedMBAs").toStringList();
            if (!sv.contains(t)) { sv<<t; s.setValue("ICR/savedMBAs",sv); }
            QMessageBox::information(this,"MBA Saved",QString("'%1' saved.").arg(t));
        } else QMessageBox::information(this,"MBA Exists",QString("'%1' already exists.").arg(t));
    });
    mbaLay->addWidget(comboMBA,1); mbaLay->addWidget(btnSaveMBA);
    grid->addLayout(mbaLay, 2, 1, 1, 1);

    // Row 3: Shipper | Receiver
    grid->addWidget(new QLabel("Shipper Name:"), 3, 0);
    txtShipper = new QLineEdit; txtShipper->setPlaceholderText("e.g. Supplier Facility");
    grid->addWidget(txtShipper, 3, 1);
    grid->addWidget(new QLabel("Receiver Name:"), 3, 2);
    txtReceiver = new QLineEdit; txtReceiver->setPlaceholderText("e.g. Receiving Facility");
    grid->addWidget(txtReceiver, 3, 3);

    layout->addWidget(grp);
}

void ReceiptWidget::setupInputForm(QVBoxLayout *layout) {
    QGroupBox *grp = new QGroupBox("Add Inventory Change");
    grp->setStyleSheet(GB_STYLE);
    grp->setProperty(Theme::ENTRY_FORM_PROPERTY, true);

    QGridLayout *grid = new QGridLayout(grp);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(10);
    grid->setContentsMargins(10, 8, 10, 10);

    // Row 0: Batch | Recv MBA | From MBA
    grid->addWidget(new QLabel("Batch Identity:"), 0, 0);
    txtBatch = new QLineEdit;
    txtBatch->setPlaceholderText("e.g. CRR01");
    grid->addWidget(txtBatch, 0, 1);

    grid->addWidget(new QLabel("To MBA:"), 0, 2);
    comboMbaTo = new QComboBox;
    comboMbaTo->setEditable(true);
    comboMbaTo->setInsertPolicy(QComboBox::NoInsert);
    UiHelpers::fillMbaCombo(comboMbaTo, "ICR/savedMBAs", {"EXT (External)"});
    grid->addWidget(comboMbaTo, 0, 3);

    grid->addWidget(new QLabel("From MBA:"), 0, 4);
    comboMbaFrom = new QComboBox;
    comboMbaFrom->setEditable(true);
    comboMbaFrom->setInsertPolicy(QComboBox::NoInsert);
    UiHelpers::fillMbaCombo(comboMbaFrom, "ICR/savedMBAs", {"EXT (External)"});
    grid->addWidget(comboMbaFrom, 0, 5);

    // Row 1: IC Code | Items | Date
    grid->addWidget(new QLabel("Inv. Change Code:"), 1, 0);
    comboCode = new QComboBox;
    comboCode->addItems({
        "RD (Receipt Domestic)", "RF (Receipt Foreign)",
        "RS (Receipt at starting point)", "NP (Nuclear Production)",
        "DU (De-exemption, use)", "DQ (De-exemption, quantity)",
        "SF (Shipment Foreign)", "SD (Shipment Domestic)",
        "LN (Nuclear Loss)", "EU (Exemption, use)",
        "EQ (Exemption, quantity)", "TU (Termination)",
        "LA (Accidental Loss)", "GA (Accidental Gain)",
        "LD (Measured Discard)", "TW (Termination, waste)"
    });
    grid->addWidget(comboCode, 1, 1);

    grid->addWidget(new QLabel("No. of Items:"), 1, 2);
    spinItems = new QSpinBox;
    spinItems->setRange(1, 100000);
    grid->addWidget(spinItems, 1, 3);

    grid->addWidget(new QLabel("Date (YYYY-MM-DD):"), 1, 4);
    dateEdit = new QDateEdit(QDate::currentDate());
    dateEdit->setCalendarPopup(true);
    dateEdit->setDisplayFormat("yyyy-MM-dd");
    grid->addWidget(dateEdit, 1, 5);

    // Row 2: Element | Elem Wt | Isotope Wt
    grid->addWidget(new QLabel("Element Code:"), 2, 0);
    comboElement = new QComboBox;
    comboElement->addItems({
        "N (Natural Uranium)", "E (Enriched Uranium)",
        "D (Depleted Uranium)", "P (Plutonium)", "T (Thorium)"
    });
    grid->addWidget(comboElement, 2, 1);

    grid->addWidget(new QLabel("Total Element Wt (g):"), 2, 2);
    spinWeightU = new QDoubleSpinBox;
    spinWeightU->setRange(0, 10000000);
    spinWeightU->setDecimals(2);
    grid->addWidget(spinWeightU, 2, 3);

    grid->addWidget(new QLabel("Isotope/Fissile Wt (g):"), 2, 4);
    spinWeightU235 = new QDoubleSpinBox;
    spinWeightU235->setRange(0, 10000000);
    spinWeightU235->setDecimals(3);
    grid->addWidget(spinWeightU235, 2, 5);

    // Row 3: Material Form | KMP
    grid->addWidget(new QLabel("Material Form:"), 3, 0);
    txtForm = new QLineEdit;
    txtForm->setPlaceholderText("e.g. UO2 Powder");
    grid->addWidget(txtForm, 3, 1, 1, 3);

    grid->addWidget(new QLabel("KMP:"), 3, 4);
    comboKMP = new QComboBox;
    comboKMP->setEditable(true);
    comboKMP->setInsertPolicy(QComboBox::NoInsert);
    comboKMP->setToolTip("Key measurement point of the change; it is carried into the PIL (2.4).");
    grid->addWidget(comboKMP, 3, 5);

    layout->addWidget(grp);

    // Action row: Add Record | Save Changes | Clear Form | Export PDF | Delete Selected
    buttons = UiHelpers::makeRecordButtons();
    connect(buttons.add, &QPushButton::clicked, this, &ReceiptWidget::saveReceipt);
    connect(buttons.save, &QPushButton::clicked, this, &ReceiptWidget::saveChanges);
    connect(buttons.clear, &QPushButton::clicked, this, &ReceiptWidget::clearForm);
    connect(buttons.exportPdf, &QPushButton::clicked, this, &ReceiptWidget::exportPDF);
    connect(buttons.remove, &QPushButton::clicked, this, &ReceiptWidget::deleteSelected);
    layout->addLayout(buttons.layout);

    layout->addWidget(UiHelpers::derivedNote(
        "Each line recorded here is carried automatically into the General Ledger (2.9), the Physical "
        "Inventory Listing (2.4, one item per batch in stock), the Material Balance Report (2.5, totals for "
        "the MBR period) and, for losses LN / LD / LA, the Nuclear Loss Items (2.6). Enter there only "
        "what the ICD does not contain, such as positions, burnup or the ending balance."));
}

void ReceiptWidget::setupTable(QVBoxLayout *layout) {
    QLabel *tableTitle = new QLabel("<b>Inventory Changes (ICD Format)</b>");
    tableTitle->setStyleSheet("color: #003366; font-size: 10pt; margin-top: 4px;");
    layout->addWidget(tableTitle);

    table = new QTableWidget;
    table->setColumnCount(12);

    QStringList headers;
    headers << "Line" << "Date" << "Batch Identity" << "KMP" << "Items" << "IC Code"
            << "Elem\nCode (U)" << "Iso\nCode (U)" << "Elem\nWt (g)" << "Iso\nWt (g)"
            << "Elem\nCode (P)" << "Elem\nWt (g)";

    table->setHorizontalHeaderLabels(headers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->setAlternatingRowColors(true);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->verticalHeader()->setVisible(false);
    table->setStyleSheet(
        "QHeaderView::section {"
        "  background-color: #f0f0f0;"
        "  font-weight: bold;"
        "  border: 1px solid #ccc;"
        "  padding: 4px;"
        "  color: #003366;"
        "}"
        "QTableWidget {"
        "  border: 1px solid #003366;"
        "  gridline-color: #e0e0e0;"
        "}"
    );

    table->setMinimumHeight(260);
    connect(table, &QTableWidget::itemSelectionChanged, this, &ReceiptWidget::loadSelected);
    layout->addWidget(table, 1);
}

// ──────────────────────────────────────────────────────────────────────────
// DATA OPERATIONS
// ──────────────────────────────────────────────────────────────────────────

bool ReceiptWidget::collectForm(QMap<QString, QVariant> &data) {
    if (txtBatch->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, "Input Error", "Batch Identity is required.");
        return false;
    }
    if (spinWeightU->value() <= 0) {
        QMessageBox::warning(this, "Input Error", "Element weight must be greater than 0.");
        return false;
    }
    if (spinWeightU235->value() > spinWeightU->value()) {
        QMessageBox::warning(this, "Input Error", "The isotope / fissile weight cannot exceed the element weight.");
        return false;
    }
    data["batch_number"]  = txtBatch->text().trimmed();
    data["to_mba"]        = comboMbaTo->currentText();
    data["from_mba"]      = comboMbaFrom->currentText();
    data["change_code"]   = comboCode->currentText().left(2);
    data["count"]         = spinItems->value();
    data["date"]          = dateEdit->date().toString("yyyy-MM-dd");
    data["element"]       = comboElement->currentText();
    data["weight_u"]      = spinWeightU->value();
    data["weight_u235"]   = spinWeightU235->value();
    data["physical_form"] = txtForm->text();
    data["chemical_form"] = "Oxide";
    data["kmp"]           = comboKMP->currentText().trimmed();
    data["unit"]          = "g";
    data["manufacturer"]  = data["from_mba"];
    data["mba"]           = comboMBA->currentText().trimmed();
    data["report_no"]     = QString::number(spinReportNo->value());
    return true;
}

void ReceiptWidget::reportPropagation(const QMap<QString, QVariant> &data, const QString &verb) {
    const QString code = data["change_code"].toString();
    QStringList updated = {"General Ledger (2.9)", "Physical Inventory Listing (2.4)",
                           "Material Balance Report (2.5)"};
    if (DatabaseManager::isLossCode(code)) updated << "Nuclear Loss Items (2.6)";
    QMessageBox::information(this, "Inventory Change " + verb,
        QString("%1 for batch %2 %3.\n\nAlso updated automatically:\n  • %4")
            .arg(code, data["batch_number"].toString(), verb.toLower(), updated.join("\n  • ")));
}

void ReceiptWidget::saveReceipt() {
    QMap<QString, QVariant> data;
    if (!collectForm(data)) return;
    if (DatabaseManager::instance().registerInventoryChange(data)) {
        reportPropagation(data, "Recorded");
        clearForm();
        refreshTable();
        emit dataChanged();
    } else {
        QMessageBox::critical(this, "Error", "Failed to record the inventory change.");
    }
}

void ReceiptWidget::saveChanges() {
    if (editingId <= 0) {
        QMessageBox::warning(this, "Select Record", "Select a line in the table to change it.");
        return;
    }
    QMap<QString, QVariant> data;
    if (!collectForm(data)) return;
    if (!ReauthDialog::confirm(this, "Change inventory change (ICD) record"))
        return;
    if (DatabaseManager::instance().updateInventoryChange(editingId, data)) {
        reportPropagation(data, "Saved");
        clearForm();
        refreshTable();
        emit dataChanged();
    } else {
        QMessageBox::critical(this, "Error", "Failed to save the changes.");
    }
}

static void selectByCode(QComboBox *combo, const QString &code) {
    for (int i = 0; i < combo->count(); ++i)
        if (combo->itemText(i).left(code.size()).compare(code, Qt::CaseInsensitive) == 0
            && (combo->itemText(i).size() == code.size() || combo->itemText(i).at(code.size()) == ' ')) {
            combo->setCurrentIndex(i);
            return;
        }
}

static void setComboText(QComboBox *combo, const QString &text) {
    const int idx = combo->findText(text);
    if (idx >= 0) combo->setCurrentIndex(idx);
    else if (combo->isEditable()) combo->setEditText(text);
}

void ReceiptWidget::loadSelected() {
    const int row = table->currentRow();
    if (row < 0 || !table->item(row, 0) || table->selectedItems().isEmpty()) return;
    const int id = table->item(row, 0)->data(Qt::UserRole).toInt();
    const QVariantMap r = DatabaseManager::instance().getInventoryChange(id);
    if (r.isEmpty()) return;
    editingId = id;
    txtBatch->setText(r["batch_number"].toString());
    selectByCode(comboCode, r["change_type"].toString());
    spinItems->setValue(r["items_count"].toInt());
    dateEdit->setDate(QDate::fromString(r["record_date"].toString(), "yyyy-MM-dd"));
    selectByCode(comboElement, r["element"].toString().left(1));
    const double inc = r["increase_u"].toDouble();
    spinWeightU->setValue(inc > 0 ? inc : r["decrease_u"].toDouble());
    spinWeightU235->setValue(r["weight_iso"].toDouble());
    txtForm->setText(r["physical_form"].toString());
    setComboText(comboKMP, r["kmp"].toString());
    if (!r["to_mba"].toString().isEmpty())   setComboText(comboMbaTo, r["to_mba"].toString());
    if (!r["from_mba"].toString().isEmpty()) setComboText(comboMbaFrom, r["from_mba"].toString());
    if (!r["mba"].toString().isEmpty())      setComboText(comboMBA, r["mba"].toString());
    if (r["report_no"].toInt() > 0)          spinReportNo->setValue(r["report_no"].toInt());
    UiHelpers::setEditing(buttons, id, QString("ICD line %1").arg(table->item(row, 0)->text()));
}

void ReceiptWidget::clearForm() {
    editingId = 0;
    table->blockSignals(true);
    table->clearSelection();
    table->setCurrentItem(nullptr);
    table->blockSignals(false);
    txtBatch->clear();
    comboCode->setCurrentIndex(0);
    spinItems->setValue(1);
    dateEdit->setDate(QDate::currentDate());
    comboElement->setCurrentIndex(0);
    spinWeightU->setValue(0);
    spinWeightU235->setValue(0);
    txtForm->clear();
    UiHelpers::setEditing(buttons, 0);
}

void ReceiptWidget::deleteSelected() {
    int row = table->currentRow();
    if (row < 0 || editingId <= 0) {
        QMessageBox::warning(this, "Select Item", "Please select a row to delete.");
        return;
    }

    int id = table->item(row, 0)->data(Qt::UserRole).toInt();

    if (QMessageBox::question(this, "Confirm",
            "Delete this inventory change?\nThe General Ledger, PIL, MBR and NLI lines generated from it "
            "are updated as well, and the deletion is recorded in the audit trail.",
            QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
        if (!ReauthDialog::confirm(this, "Delete inventory change (ICD line " + table->item(row, 0)->text() + ")"))
            return;
        if (DatabaseManager::instance().deleteInventoryChange(id)) {
            clearForm();
            refreshTable();
            emit dataChanged();
        } else {
            QMessageBox::critical(this, "Error", "Failed to delete the inventory change.");
        }
    }
}

void ReceiptWidget::refreshTable() {
    table->blockSignals(true);
    table->setRowCount(0);

    QSqlQuery query = DatabaseManager::instance().getInventoryChanges();

    int line = 1;
    int reselect = -1;
    while (query.next()) {
        int r = table->rowCount();
        table->insertRow(r);

        int    id     = query.value("id").toInt();
        QString batch = query.value("batch_number").toString();
        QString code  = query.value("change_type").toString();
        int    items  = query.value("items_count").toInt();
        QString rawEl = query.value("element").toString();
        QString elCode = rawEl.left(1);
        double wInc   = query.value("increase_u").toDouble();
        double wElem  = wInc > 0 ? wInc : query.value("decrease_u").toDouble();
        double wIso   = query.value("weight_u235").toDouble();
        if (id == editingId) reselect = r;

        QTableWidgetItem *itemLine = new QTableWidgetItem(QString::number(line++));
        itemLine->setData(Qt::UserRole, id);
        table->setItem(r, 0, itemLine);

        table->setItem(r, 1, new QTableWidgetItem(query.value("record_date").toString()));
        table->setItem(r, 2, new QTableWidgetItem(batch));
        table->setItem(r, 3, new QTableWidgetItem(query.value("kmp").toString()));
        table->setItem(r, 4, new QTableWidgetItem(QString::number(items)));
        table->setItem(r, 5, new QTableWidgetItem(code));

        const bool pu = (elCode == "P");
        table->setItem(r, 6, new QTableWidgetItem(pu ? QString() : elCode));
        table->setItem(r, 7, new QTableWidgetItem(pu ? QString() : DatabaseManager::isotopeCodeFor(elCode)));
        table->setItem(r, 8, new QTableWidgetItem(pu ? QString() : QString::number(wElem, 'f', 2)));
        table->setItem(r, 9, new QTableWidgetItem(pu ? QString() : QString::number(wIso, 'f', 3)));
        table->setItem(r, 10, new QTableWidgetItem(pu ? QStringLiteral("P") : QString()));
        table->setItem(r, 11, new QTableWidgetItem(pu ? QString::number(wElem, 'f', 2) : QString()));
    }
    if (reselect >= 0) table->selectRow(reselect);
    else if (editingId > 0) { editingId = 0; UiHelpers::setEditing(buttons, 0); }
    table->blockSignals(false);
}

void ReceiptWidget::exportPDF() {
    QString fileName = QFileDialog::getSaveFileName(
        this, "Save Inventory Change Document", "ICD_Report.pdf", "PDF Files (*.pdf)");
    if (fileName.isEmpty()) return;

    QMap<QString, QString> headerData;
    headerData["country"]  = comboCountry->currentData().toString().isEmpty()
                             ? comboCountry->currentText().left(2).toUpper()
                             : comboCountry->currentData().toString();
    headerData["facility"] = txtFacility->text();
    headerData["mba"]      = comboMBA->currentText();
    headerData["reportNo"] = QString::number(spinReportNo->value());
    headerData["date"]     = dateReport->text();
    headerData["shipper"]  = txtShipper->text();
    headerData["receiver"] = txtReceiver->text();

    QSqlQuery query = DatabaseManager::instance().getInventoryChanges();

    if (ReportGenerator::generateICR_PDF(fileName, headerData, query)) {
        DatabaseManager::instance().logAudit("EXPORT", "ICR", "Inventory Change Document PDF");
        QMessageBox::information(this, "Success", "Inventory Change Document generated successfully.");
    } else {
        QMessageBox::critical(this, "Error", "Failed to generate PDF.");
    }
}

void ReceiptWidget::refreshMBAList() {
    UiHelpers::fillMbaCombo(comboMBA, "ICR/savedMBAs");
    UiHelpers::fillMbaCombo(comboMbaTo, "ICR/savedMBAs", {"EXT (External)"});
    UiHelpers::fillMbaCombo(comboMbaFrom, "ICR/savedMBAs", {"EXT (External)"});
    const QString kmp = comboKMP->currentText();
    comboKMP->blockSignals(true);
    comboKMP->clear();
    QStringList kmps = DatabaseManager::instance().registeredKMPs();
    if (kmps.isEmpty()) kmps << "A";
    comboKMP->addItems(kmps);
    if (!kmp.isEmpty()) setComboText(comboKMP, kmp);
    comboKMP->blockSignals(false);
}
