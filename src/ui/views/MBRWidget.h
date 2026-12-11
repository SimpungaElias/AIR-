#ifndef MBRWIDGET_H
#define MBRWIDGET_H

#include <QWidget>
#include <QTableWidget>
#include <QLineEdit>
#include <QDateEdit>
#include <QPushButton>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QGroupBox>
#include <QCompleter>
#include <QMap>
#include "../UiHelpers.h"

class MBRWidget : public QWidget {
    Q_OBJECT
public:
    explicit MBRWidget(QWidget *parent = nullptr);
    void loadData();
    void refreshMBAList();

signals:
    void dataChanged();

private slots:
    void addEntry();          // Add Record
    void saveChanges();       // Save Changes
    void clearForm();         // Clear Form
    void loadSelected();
    void periodChanged();
    void deleteEntry();
    void exportPDF();
    void recordMufLines();

private:
    QWidget *contentWidget = nullptr;
    void setupUI();
    void setupHeader();
    void setupInputForm();
    void setupTable();
    void setupMufPanel();
    void updateMuf();
    QMap<QString, QVariant> formData() const;

    // ── Report Header Fields ──────────────────────────────────────────────
    QComboBox   *comboCountry;      // Full IAEA country list, searchable
    QLineEdit   *txtFacility;       // Editable with placeholder
    QComboBox   *comboMBA;          // Editable + saveable
    QDateEdit   *dateFrom;
    QDateEdit   *dateTo;
    QSpinBox    *spinReportNo;      // Number only (was QLineEdit)

    // ── Entry Form Fields ─────────────────────────────────────────────────
    QLineEdit   *txtContinuation;
    QComboBox   *comboEntryName;
    QComboBox   *comboElement;
    QDoubleSpinBox *spinWeight;
    QComboBox   *comboUnit;
    QDoubleSpinBox *spinFissile;
    QComboBox   *comboIsotopeCode;  // Selectable (was QLineEdit)
    QSpinBox    *spinEntryReportNo; // Number only (was QLineEdit)

    // ── Table and Buttons ─────────────────────────────────────────────────
    QTableWidget *table;
    QPushButton  *btnExport;
    QTableWidget *mufTable = nullptr;
    QMap<QString, double> mufResults;
    UiHelpers::RecordButtons buttons;
    int editingId = 0;
};

#endif // MBRWIDGET_H
