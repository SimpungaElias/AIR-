#ifndef HOMEWIDGET_H
#define HOMEWIDGET_H

#include <QWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QLabel>
#include <QHBoxLayout>
#include <QTabWidget>

class RegulatorFormWidget;

class HomeWidget : public QWidget {
    Q_OBJECT

public:
    explicit HomeWidget(QWidget *parent = nullptr);
    void refreshData();
    void refreshCards();

private:
    void setupUI();
    void setupGLPreview(QVBoxLayout *layout);
    void refreshOverview(const QString &agreement);
    void refreshFacility();
    void fillMbrPreview(QTableWidget *table, int limit);
    QTableWidget *makePreviewTable(const QStringList &headers);
    // State Safeguards Inspector and Admin: the regulator's ICR, PIR and MBR.
    QTabWidget *regulatorTabs = nullptr;
    RegulatorFormWidget *regulatorForms[3] = {nullptr, nullptr, nullptr};
    // CSA Operator: the facility's ICD, PIL and MBR.
    QTabWidget *facilityTabs = nullptr;
    QTableWidget *icdTable = nullptr;
    QTableWidget *pilTable = nullptr;
    QTableWidget *facilityMbrTable = nullptr;
    QTableWidget *tableMBR;
    QWidget *csaSection = nullptr;       // GL and MBR previews (CSA)
    QWidget *overviewSection = nullptr;  // register overview (SQP / AP operators)
    QLabel *overviewHeader = nullptr;
    QTableWidget *overviewTable = nullptr;
    QLabel *headAgreements = nullptr;
    QLabel *cardIntegrity = nullptr;
    QLabel *cardDeadlines = nullptr;
    QLabel *cardAgreements = nullptr;
    QTableWidget *glTable;
    // Helper state
    double balU;
    double balU235;
    int balItems;
    int lineCounter;
};

#endif // HOMEWIDGET_H
