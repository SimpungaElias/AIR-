#ifndef RECORDMODULEWIDGET_H
#define RECORDMODULEWIDGET_H

#include <QWidget>
#include <QMap>
#include <QLabel>
#include <QLineEdit>
#include <QTableWidget>
#include <QPushButton>
#include "../../modules/ModuleSpec.h"
#include "../../db/DatabaseManager.h"

// Generic register screen for one safeguards operation: an entry form built
// from a ModuleSpec, a searchable register of signed records, and PDF / CSV
// export. Inspectors see the register and can export but cannot edit.
class RecordModuleWidget : public QWidget {
    Q_OBJECT
public:
    explicit RecordModuleWidget(const ModuleSpec &spec, QWidget *parent = nullptr);
    const ModuleSpec &spec() const { return m_spec; }

public slots:
    void loadData();

signals:
    void dataChanged();

protected:
    void showEvent(QShowEvent *event) override;

private slots:
    void addRecord();
    void saveChanges();
    void clearForm();
    void deleteSelected();
    void exportPDF();
    void exportCSV();
    void exportForm();
    void onSelectionChanged();
    void applyFilter(const QString &text);
    void submitToRegulator();

private:
    void setupUI();
    QWidget *createEditor(const FieldSpec &f);
    QVariant editorValue(const FieldSpec &f) const;
    void setEditorValue(const FieldSpec &f, const QVariant &value);
    void refreshRegisterChoices();
    bool validate(QVariantMap &payload);
    QString displayValue(const FieldSpec &f, const QVariantMap &payload) const;
    QStringList reportColumns() const;
    QList<QStringList> reportRows(bool onlyVisible) const;

    ModuleSpec m_spec;
    QMap<QString, QWidget*> editors;
    QList<SafeguardsRecord> records;
    QTableWidget *table;
    QLineEdit *txtSearch;
    QLabel *lblEditing;
    QLabel *lblCount;
    QPushButton *btnAdd, *btnSave, *btnClear, *btnDelete;
    QPushButton *btnSubmit = nullptr;
    int editingId = 0;
};

#endif // RECORDMODULEWIDGET_H
