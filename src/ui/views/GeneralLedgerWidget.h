#ifndef GENERALLEDGERWIDGET_H
#define GENERALLEDGERWIDGET_H

#include <QWidget>
#include <QTableWidget>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QDoubleSpinBox>
#include <QDateEdit>
#include <QVBoxLayout>
#include <QPushButton>
#include "../UiHelpers.h"

class GeneralLedgerWidget : public QWidget {
    Q_OBJECT

public:
    explicit GeneralLedgerWidget(QWidget *parent = nullptr);
    void refreshData();
    void refreshMBAList();

signals:
    void dataChanged();

private slots:
    void addEntry();          // Add Record
    void saveChanges();       // Save Changes
    void clearForm();         // Clear Form
    void loadSelected();
    void exportPDF();
    void deleteEntry();

private:
    void setupUI();
    void setupReportHeader(QVBoxLayout *layout);
    void setupInputForm(QVBoxLayout *layout);
    void setupComplexTable(QVBoxLayout *layout);
    bool formData(QMap<QString, QVariant> &data);

    // Report Header Fields
    QLineEdit *txtFacility;
    QComboBox *comboMBA;
    QLineEdit *txtMatDesc;
    QLineEdit *txtElemCode;
    QLineEdit *txtIsoCode;
    QLineEdit *txtUnit;

    // Transaction Entry Fields
    QDateEdit      *dateEdit;
    QLineEdit      *txtRef;
    QComboBox      *comboCode;
    QComboBox      *comboType;
    QComboBox      *comboElem;
    QDoubleSpinBox *spinElem, *spinIso;
    QLabel         *lblIsoField;
    
    // Display
    QTableWidget *table;
    int lineCounter;
    
    // Running Balances
    double balU;
    double balU235;
    int balItems;

    QDoubleSpinBox *spinItems = nullptr;
    UiHelpers::RecordButtons buttons;
    int editingId = 0;
};

#endif // GENERALLEDGERWIDGET_H
