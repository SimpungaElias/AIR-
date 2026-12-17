#include "LIIWidget.h"
#include "MaterialCodeDialog.h"
#include "../dialogs/ReauthDialog.h"
#include "../UiHelpers.h"
#include "../../db/DatabaseManager.h"
#include "../../utils/ReportGenerator.h"
#include <QHeaderView>
#include <QGridLayout>
#include <QMessageBox>
#include <QFileDialog>
#include <QDate>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>
#include <QMap>
#include <QDebug>
#include <QSettings>
#include <QCompleter>
#include <QPushButton>
#include <QHBoxLayout>

static const QString GB_STYLE =
    "QGroupBox { border: 2px solid #003366; border-radius: 4px; margin-top: 24px;"
    "  padding-top: 16px; padding-left: 8px; padding-right: 8px; padding-bottom: 8px;"
    "  font-weight: bold; color: #003366; background-color: white; }"
    "QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left;"
    "  left: 12px; top: 4px; padding: 0px 4px; background-color: transparent; color: #003366; }";

static const QString BTN_NEUTRAL =
    "QPushButton { background-color: #ecf0f1; color: #003366; font-weight: bold;"
    "  padding: 8px 16px; border-radius: 4px; border: 1px solid #003366; font-size: 10pt; }"
    "QPushButton:hover { background-color: #003366; color: white; }";


LIIWidget::LIIWidget(QWidget *parent) : QWidget(parent), itemCounter(1) {
    setupUI(); loadData();
}

void LIIWidget::setupUI() {
    QVBoxLayout *mainLayout = UiHelpers::scrollableLayout(this);
    mainLayout->setContentsMargins(15,15,15,15); mainLayout->setSpacing(12);
    QLabel *title = new QLabel("<h2>2.4 &nbsp;Physical Inventory Listing — List of Inventory Items (LII)</h2>");
    title->setStyleSheet("color: #003366;"); mainLayout->addWidget(title);
    setupReportHeader(mainLayout); setupInputForm(mainLayout); setupTable(mainLayout);
}

void LIIWidget::setupReportHeader(QVBoxLayout *layout) {
    QGroupBox *grp = new QGroupBox("Report Information");
    grp->setStyleSheet(GB_STYLE);
    QGridLayout *grid = new QGridLayout(grp);
    grid->setHorizontalSpacing(12); grid->setVerticalSpacing(10);
    grid->setContentsMargins(10,8,10,10);

    // Row 0: Country (searchable) | Report Date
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
    spinReportNo = new QSpinBox(); spinReportNo->setRange(1,99999); spinReportNo->setValue(1);
    grid->addWidget(spinReportNo, 1, 3);

    // Row 2: MBA (editable + saveable — same as MBR)
grid->addWidget(new QLabel("MBA:"), 2, 0);
QHBoxLayout *mbaLay = new QHBoxLayout;
mbaLay->setSpacing(6);
comboMBA = new QComboBox();
comboMBA->setEditable(true);
comboMBA->setInsertPolicy(QComboBox::NoInsert);
UiHelpers::fillMbaCombo(comboMBA, "LII/savedMBAs");
QPushButton *btnSaveMBA = new QPushButton("Save MBA");
btnSaveMBA->setStyleSheet(BTN_NEUTRAL);
btnSaveMBA->setFixedHeight(30);
btnSaveMBA->setCursor(Qt::PointingHandCursor);
btnSaveMBA->setProperty(Theme::WRITE_PROPERTY, true);
connect(btnSaveMBA, &QPushButton::clicked, [this](){
    QString t = comboMBA->currentText().trimmed(); if (t.isEmpty()) return;
    if (comboMBA->findText(t) < 0) {
        comboMBA->addItem(t); QSettings s;
        QStringList sv = s.value("LII/savedMBAs").toStringList();
        if (!sv.contains(t)) { sv << t; s.setValue("LII/savedMBAs", sv); }
        QMessageBox::information(this, "MBA Saved", QString("'%1' saved.").arg(t));
    } else QMessageBox::information(this, "MBA Exists", QString("'%1' already exists.").arg(t));
});
mbaLay->addWidget(comboMBA, 1);
mbaLay->addWidget(btnSaveMBA);
grid->addLayout(mbaLay, 2, 1, 1, 3);

    layout->addWidget(grp);
}

void LIIWidget::setupInputForm(QVBoxLayout *layout) {
    QGroupBox *grp = new QGroupBox("Add Inventory Item");
    grp->setStyleSheet(GB_STYLE);
    grp->setProperty(Theme::ENTRY_FORM_PROPERTY, true);
    QGridLayout *grid = new QGridLayout(grp);
    grid->setHorizontalSpacing(12); grid->setVerticalSpacing(10);
    grid->setContentsMargins(10,8,10,10);

    // Row 0: KMP | Position | Batch
    grid->addWidget(new QLabel("KMP:"), 0, 0);
    comboKMP = new QComboBox; comboKMP->setEditable(true); comboKMP->setInsertPolicy(QComboBox::NoInsert);
    comboKMP->addItems(DatabaseManager::instance().registeredKMPs());
    grid->addWidget(comboKMP, 0, 1);
    grid->addWidget(new QLabel("Position:"), 0, 2);
    txtPosition = new QLineEdit; txtPosition->setPlaceholderText("e.g. A01");
    grid->addWidget(txtPosition, 0, 3);
    grid->addWidget(new QLabel("Batch/Item:"), 0, 4);
    txtBatch = new QLineEdit;
    grid->addWidget(txtBatch, 0, 5);

    // Row 1: Material Code selector
    grid->addWidget(new QLabel("Mat. Code (430):"), 1, 0);
    QHBoxLayout *codeLayout = new QHBoxLayout; codeLayout->setSpacing(6);
    txtMaterialCode = new QLineEdit;
    txtMaterialCode->setPlaceholderText("Click Select →");
    txtMaterialCode->setReadOnly(true);
    txtMaterialCode->setStyleSheet("background-color:#f0f0f0;border:1px solid #ccc;border-radius:3px;padding:4px;");
    QPushButton *btnSelectCode = new QPushButton("Select...");
    btnSelectCode->setStyleSheet(BTN_NEUTRAL); btnSelectCode->setMinimumHeight(32);
    btnSelectCode->setCursor(Qt::PointingHandCursor);
    btnSelectCode->setProperty(Theme::WRITE_PROPERTY, true);
    connect(btnSelectCode, &QPushButton::clicked, this, &LIIWidget::openMaterialCodeSelector);
    codeLayout->addWidget(txtMaterialCode); codeLayout->addWidget(btnSelectCode);
    grid->addLayout(codeLayout, 1, 1, 1, 3);

    grid->addWidget(new QLabel("Element Code:"), 1, 4);
    comboElement = new QComboBox;
    comboElement->addItems({"E — Enriched uranium", "N — Natural uranium", "D — Depleted uranium", "T — Thorium"});
    comboElement->setToolTip("Element of the item. Plutonium content is entered separately in Plutonium (g).");
    grid->addWidget(comboElement, 1, 5);

    // Row 2: Element | Fissile | Plutonium
    grid->addWidget(new QLabel("Element (g):"), 2, 0);
    spinElem = new QDoubleSpinBox; spinElem->setRange(0,1000000); spinElem->setDecimals(2);
    grid->addWidget(spinElem, 2, 1);
    grid->addWidget(new QLabel("Fissile (g):"), 2, 2);
    spinFissile = new QDoubleSpinBox; spinFissile->setRange(0,1000000); spinFissile->setDecimals(3);
    grid->addWidget(spinFissile, 2, 3);
    grid->addWidget(new QLabel("Plutonium (g):"), 2, 4);
    spinPu = new QDoubleSpinBox; spinPu->setRange(0,1000000); spinPu->setDecimals(3);
    grid->addWidget(spinPu, 2, 5);

    // Row 3: Burnup | Buttons
    grid->addWidget(new QLabel("Burnup:"), 3, 0);
    spinBurnup = new QDoubleSpinBox; spinBurnup->setRange(0,100000);
    grid->addWidget(spinBurnup, 3, 1);

    layout->addWidget(grp);

    buttons = UiHelpers::makeRecordButtons();
    connect(buttons.add, &QPushButton::clicked, this, &LIIWidget::addItem);
    connect(buttons.save, &QPushButton::clicked, this, &LIIWidget::saveChanges);
    connect(buttons.clear, &QPushButton::clicked, this, &LIIWidget::clearForm);
    connect(buttons.exportPdf, &QPushButton::clicked, this, &LIIWidget::exportPDF);
    connect(buttons.remove, &QPushButton::clicked, this, &LIIWidget::deleteItem);
    layout->addLayout(buttons.layout);
    layout->addWidget(UiHelpers::derivedNote(
        "Lines shaded grey are generated automatically from the Inventory Change Document (2.3): one item "
        "per batch in stock, with its KMP and quantities. Select one to add its position, material code "
        "(430) and burnup; quantities change through the ICD."));
}

void LIIWidget::openMaterialCodeSelector() {
    MaterialCodeDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) txtMaterialCode->setText(dlg.getSelectedCode());
}

void LIIWidget::setupTable(QVBoxLayout *layout) {
    table = new QTableWidget;
    table->setColumnCount(11);
    table->setHorizontalHeaderLabels({"KMP","Position","Item","Batch","Code (430)",
        "Elem (g)","Fissile (g)","Pu (g)","Th (g)","Burnup","Cooling"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->setVisible(false);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setAlternatingRowColors(false);   // grey rows mark lines generated from the ICD
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setStyleSheet("QHeaderView::section { background-color:#f0f0f0; font-weight:bold;"
        "border:1px solid #ccc; padding:4px; color:#003366; }"
        "QTableWidget { border:1px solid #003366; gridline-color:#e0e0e0; }");
    table->setMinimumHeight(240);
    connect(table, &QTableWidget::itemSelectionChanged, this, &LIIWidget::loadSelected);
    layout->addWidget(table, 1);
}

QMap<QString, QVariant> LIIWidget::formData() const {
    QMap<QString,QVariant> data;
    data["kmp"]            = comboKMP->currentText();
    data["position"]       = txtPosition->text();
    data["batch"]          = txtBatch->text().trimmed();
    data["desc"]           = txtMaterialCode->text();
    data["element"]        = comboElement->currentText().left(1);
    data["weight_elem"]    = spinElem->value();
    data["weight_fissile"] = spinFissile->value();
    data["weight_pu"]      = spinPu->value();
    data["burnup"]         = spinBurnup->value();
    data["mba"]            = comboMBA->currentText().trimmed();   // the MBA of the listing header
    return data;
}

void LIIWidget::addItem() {
    if (txtMaterialCode->text().isEmpty()) { QMessageBox::warning(this,"Missing Data","Please select a Material Description Code."); return; }
    if (txtBatch->text().trimmed().isEmpty()) { QMessageBox::warning(this,"Missing Data","Please enter the batch / item identity."); return; }
    if (DatabaseManager::instance().addLIIEntry(formData())) {
        clearForm();
        loadData();
        emit dataChanged();
    } else QMessageBox::critical(this,"Error","Failed to save entry to database.");
}

void LIIWidget::saveChanges() {
    if (editingId <= 0) { QMessageBox::warning(this,"Select Item","Select an item in the list to change it."); return; }
    if (!ReauthDialog::confirm(this, "Change inventory item " + txtBatch->text())) return;
    if (DatabaseManager::instance().updateLIIEntry(editingId, formData())) {
        clearForm();
        loadData();
        emit dataChanged();
    } else QMessageBox::critical(this,"Error","Failed to save the changes.");
}

// Quantities, KMP and batch of an item generated from the ICD follow the ICD.
void LIIWidget::lockIcrFields(bool locked) {
    if (!Session::instance().canWrite()) return;   // read-only accounts stay read-only
    comboKMP->setEnabled(!locked);
    comboElement->setEnabled(!locked);
    txtBatch->setReadOnly(locked);
    for (QDoubleSpinBox *sb : {spinElem, spinFissile, spinPu}) sb->setReadOnly(locked);
}

void LIIWidget::loadSelected() {
    const int row = table->currentRow();
    if (row < 0 || !table->item(row, 0) || table->selectedItems().isEmpty()) return;
    const int id = table->item(row, 0)->data(Qt::UserRole).toInt();
    const QVariantMap r = DatabaseManager::instance().getRow("lii_manual", id);
    if (r.isEmpty()) return;
    editingId = id;
    const bool derived = !r.value("source").toString().isEmpty();
    comboKMP->setEditText(r["kmp"].toString());
    const int k = comboKMP->findText(r["kmp"].toString());
    if (k >= 0) comboKMP->setCurrentIndex(k);
    txtPosition->setText(r["position"].toString());
    txtBatch->setText(r["batch"].toString());
    txtMaterialCode->setText(r["desc"].toString());
    const QString el = r["element"].toString().left(1);
    for (int i = 0; i < comboElement->count(); ++i)
        if (comboElement->itemText(i).startsWith(el)) { comboElement->setCurrentIndex(i); break; }
    spinElem->setValue(r["weight_elem"].toDouble());
    spinFissile->setValue(r["weight_fissile"].toDouble());
    spinPu->setValue(r["weight_pu"].toDouble());
    spinBurnup->setValue(r["burnup"].toDouble());
    lockIcrFields(derived);
    UiHelpers::setEditing(buttons, id, QString("item %1%2").arg(r["batch"].toString(),
                          derived ? " (quantities from the ICD)" : ""));
}

void LIIWidget::clearForm() {
    editingId = 0;
    table->blockSignals(true);
    table->clearSelection();
    table->setCurrentItem(nullptr);
    table->blockSignals(false);
    txtPosition->clear(); txtBatch->clear(); txtMaterialCode->clear();
    spinElem->setValue(0); spinFissile->setValue(0); spinPu->setValue(0); spinBurnup->setValue(0);
    comboElement->setCurrentIndex(0);
    lockIcrFields(false);
    UiHelpers::setEditing(buttons, 0);
}

void LIIWidget::deleteItem() {
    int row = table->currentRow();
    if (row < 0 || editingId <= 0) { QMessageBox::warning(this,"Select Item","Please select a row to delete."); return; }
    int id = table->item(row,0)->data(Qt::UserRole).toInt();
    if (!DatabaseManager::instance().derivedSource("lii_manual", id).isEmpty()) {
        QMessageBox::information(this, "Generated from the ICD",
            "This item is generated from the Inventory Change Document (2.3). It leaves the list when its "
            "batch is shipped, lost or otherwise removed in the ICD.");
        return;
    }
    if (QMessageBox::question(this,"Confirm","Delete this inventory item?",QMessageBox::Yes|QMessageBox::No)==QMessageBox::Yes) {
        if (!ReauthDialog::confirm(this, "Delete inventory item " + table->item(row,3)->text())) return;
        if (DatabaseManager::instance().deleteLIIEntry(id)) { clearForm(); loadData(); emit dataChanged(); }
        else QMessageBox::critical(this,"Error","Failed to delete item from database.");
    }
}

void LIIWidget::loadData() {
    table->blockSignals(true);
    table->setRowCount(0);
    int reselect = -1;
    QSqlQuery q = DatabaseManager::instance().getLIIEntries();
    while (q.next()) {
        int r = table->rowCount(); table->insertRow(r);
        int dbID = q.value("id").toInt();
        if (dbID == editingId) reselect = r;
        QTableWidgetItem *itemKMP = new QTableWidgetItem(q.value("kmp").toString());
        itemKMP->setData(Qt::UserRole, dbID); table->setItem(r,0,itemKMP);
        table->setItem(r,1,new QTableWidgetItem(q.value("position").toString()));
        table->setItem(r,2,new QTableWidgetItem("1"));
        table->setItem(r,3,new QTableWidgetItem(q.value("batch").toString()));
        table->setItem(r,4,new QTableWidgetItem(q.value("desc").toString()));
        const bool thorium = q.value("element").toString() == "T";
        const double wElem = q.value("weight_elem").toDouble();
        table->setItem(r,5,new QTableWidgetItem(QString::number(thorium ? 0.0 : wElem,'f',2)));
        table->setItem(r,6,new QTableWidgetItem(QString::number(q.value("weight_fissile").toDouble(),'f',3)));
        table->setItem(r,7,new QTableWidgetItem(QString::number(q.value("weight_pu").toDouble(),'f',3)));
        table->setItem(r,8,new QTableWidgetItem(QString::number(thorium ? wElem : 0.0,'f',2)));
        table->setItem(r,9,new QTableWidgetItem(QString::number(q.value("burnup").toDouble())));
        table->setItem(r,10,new QTableWidgetItem("-"));
        if (!q.value("source").toString().isEmpty())
            UiHelpers::shadeDerivedRow(table, r, "Generated from the ICD (2.3): quantities follow the ICD");
    }
    if (reselect >= 0) table->selectRow(reselect);
    else if (editingId > 0) { editingId = 0; lockIcrFields(false); UiHelpers::setEditing(buttons, 0); }
    table->blockSignals(false);
}

void LIIWidget::exportPDF() {
    if (table->rowCount() == 0) { QMessageBox::warning(this,"Export Error","The list is empty. Add items first."); return; }
    QString fileName = QFileDialog::getSaveFileName(this,"Save LII Report","LII_Report.pdf","PDF Files (*.pdf)");
    if (fileName.isEmpty()) return;
    QString countryCode = comboCountry->currentData().toString();
    if (countryCode.isEmpty()) countryCode = comboCountry->currentText().left(2).toUpper();
    QMap<QString,QString> headerData;
    headerData["country"]  = countryCode;
    headerData["facility"] = txtFacility->text();
    headerData["mba"] = comboMBA->currentText();
    headerData["date"]     = dateReport->text();
    headerData["reportNo"] = QString::number(spinReportNo->value());
    {
        QSqlDatabase tempDb = QSqlDatabase::addDatabase("QSQLITE","TempLIIExport");
        tempDb.setDatabaseName(":memory:"); if (!tempDb.open()) return;
        QSqlQuery q(tempDb);
        q.exec("CREATE TABLE temp_batches (kmp TEXT, position TEXT, batch TEXT, desc TEXT,"
               "weight_elem REAL, weight_fissile REAL, weight_pu REAL, burnup REAL, weight_th REAL)");
        for (int i=0; i<table->rowCount(); i++) {
            q.prepare("INSERT INTO temp_batches VALUES (?,?,?,?,?,?,?,?,?)");
            q.addBindValue(table->item(i,0)->text()); q.addBindValue(table->item(i,1)->text());
            q.addBindValue(table->item(i,3)->text()); q.addBindValue(table->item(i,4)->text());
            q.addBindValue(table->item(i,5)->text().toDouble()); q.addBindValue(table->item(i,6)->text().toDouble());
            q.addBindValue(table->item(i,7)->text().toDouble()); q.addBindValue(table->item(i,9)->text().toDouble());
            q.addBindValue(table->item(i,8)->text().toDouble());
            q.exec();
        }
        QSqlQuery rq(tempDb); rq.exec("SELECT * FROM temp_batches ORDER BY kmp ASC, batch ASC");
        if (ReportGenerator::generateLII_PDF(fileName, headerData, rq))
        {
            DatabaseManager::instance().logAudit("EXPORT", "LII", "List of Inventory Items PDF");
            QMessageBox::information(this,"Success","LII Report generated successfully.");
        }
        else QMessageBox::critical(this,"Error","Failed to generate PDF.");
    }
    QSqlDatabase::removeDatabase("TempLIIExport");
}

void LIIWidget::refreshMBAList() {
    UiHelpers::fillMbaCombo(comboMBA, "LII/savedMBAs");
    const QString kmp = comboKMP->currentText();
    comboKMP->clear();
    comboKMP->addItems(DatabaseManager::instance().registeredKMPs());
    comboKMP->setEditText(kmp);
}
