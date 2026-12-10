#ifndef SQPELIGIBILITYWIDGET_H
#define SQPELIGIBILITYWIDGET_H

#include <QWidget>
#include <QComboBox>
#include <QLabel>
#include <QTableWidget>
#include "../../core/Safeguards.h"

// SQP 1.1 — compares current holdings with the quantity limits of
// INFCIRC/153 para. 37 and checks the facility condition of the SQP.
class SqpEligibilityWidget : public QWidget {
    Q_OBJECT
public:
    explicit SqpEligibilityWidget(QWidget *parent = nullptr);
public slots:
    void refresh();
protected:
    void showEvent(QShowEvent *e) override;
private slots:
    void exportPDF();
private:
    QComboBox *comboSource;
    QLabel *lblStatus;
    QLabel *lblSummary;
    QLabel *lblWarnings;
    QTableWidget *table;
    Safeguards::EligibilityResult last;
};

#endif
