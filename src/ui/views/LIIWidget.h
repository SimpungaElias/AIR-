#ifndef LIIWIDGET_H
#define LIIWIDGET_H
#include <QWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QTableWidget>
#include <QGroupBox>
#include <QVBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QDateEdit>
#include <QCompleter>
#include "../UiHelpers.h"

class LIIWidget : public QWidget {
    Q_OBJECT
public:
    explicit LIIWidget(QWidget *parent = nullptr);
    void loadData();
    void refreshMBAList();
signals:
    void dataChanged();   // an item was added, changed or deleted
private slots:
    void addItem();           // Add Record
    void saveChanges();       // Save Changes
    void clearForm();         // Clear Form
    void loadSelected();
    void exportPDF();
    void deleteItem();
    void openMaterialCodeSelector();
private:
    void setupUI();
    void setupReportHeader(QVBoxLayout *layout);
    void setupInputForm(QVBoxLayout *layout);
    void setupTable(QVBoxLayout *layout);
    QMap<QString, QVariant> formData() const;
    void lockIcrFields(bool locked);
    QComboBox    *comboCountry;   // searchable IAEA list
    QLineEdit    *txtFacility;
    QComboBox    *comboMBA;
    QDateEdit    *dateReport;
    QSpinBox     *spinReportNo;   // number only
    QComboBox    *comboKMP;
    QComboBox    *comboElement;
    QLineEdit    *txtPosition;
    QLineEdit    *txtBatch;
    QLineEdit    *txtMaterialCode;
    QDoubleSpinBox *spinElem, *spinFissile, *spinPu, *spinBurnup;
    QTableWidget *table;
    int itemCounter;
    UiHelpers::RecordButtons buttons;
    int editingId = 0;
};
#endif
