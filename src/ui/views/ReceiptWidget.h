#ifndef RECEIPTWIDGET_H
#define RECEIPTWIDGET_H

#include <QWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QDateEdit>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QTableWidget>
#include <QGroupBox>
#include <QLabel>
#include <QVBoxLayout>
#include <QCompleter>
#include "../UiHelpers.h"

class ReceiptWidget : public QWidget {
    Q_OBJECT

public:
    explicit ReceiptWidget(QWidget *parent = nullptr);
    void refreshTable();
    void refreshMBAList();

signals:
    void dataChanged();

private slots:
    void saveReceipt();       // Add Record
    void saveChanges();       // Save Changes
    void clearForm();         // Clear Form
    void loadSelected();
    void exportPDF();
    void deleteSelected();

private:
    void setupUI();
    void setupReportHeader(QVBoxLayout *layout);
    void setupInputForm(QVBoxLayout *layout);
    void setupTable(QVBoxLayout *layout);
    bool collectForm(QMap<QString, QVariant> &data);
    void reportPropagation(const QMap<QString, QVariant> &data, const QString &verb);
    // Movement checks: errors stop the save, warnings ask the operator.
    bool confirmChecks(const QMap<QString, QVariant> &data, int excludeId);
    void showRefusal(const QString &fallback);
    void offerMatchingReceipt(const QMap<QString, QVariant> &shipment);
    void updateBatchInfo();
    void fillFromKnownBatch();

    // Report Header Fields
    QComboBox   *comboCountry;     // Searchable IAEA country list
    QLineEdit   *txtFacility;      // Editable with placeholder
    QComboBox   *comboMBA;         // Editable + saveable
    QSpinBox    *spinReportNo;     // Number only (was QLineEdit)
    QDateEdit   *dateReport;
    QLineEdit   *txtShipper;
    QLineEdit   *txtReceiver;

    // Transaction Form Fields
    QLineEdit      *txtBatch;
    QLineEdit      *txtForm;
    QComboBox      *comboMbaTo;
    QComboBox      *comboMbaFrom;
    QComboBox      *comboCode;
    QComboBox      *comboElement;
    QComboBox      *comboKMP;
    QSpinBox       *spinItems;
    QDoubleSpinBox *spinWeightU;
    QDoubleSpinBox *spinWeightU235;
    QDateEdit      *dateEdit;
    QLabel         *lblBatchInfo;

    // Display Table
    QTableWidget *table;
    UiHelpers::RecordButtons buttons;
    int editingId = 0;
};

#endif // RECEIPTWIDGET_H
