#ifndef DECLARATIONCALENDARWIDGET_H
#define DECLARATIONCALENDARWIDGET_H

#include <QWidget>
#include <QSpinBox>
#include <QTableWidget>
#include <QLabel>
#include "../../core/Safeguards.h"

// AP 3.11 — reporting deadlines for the selected year (Additional Protocol,
// plus the SQP or CSA reports that apply), with submission tracking.
class DeclarationCalendarWidget : public QWidget {
    Q_OBJECT
public:
    explicit DeclarationCalendarWidget(QWidget *parent = nullptr);
public slots:
    void refresh();
signals:
    void dataChanged();
protected:
    void showEvent(QShowEvent *e) override;
private slots:
    void markSubmitted();
    void undoSubmission();
    void exportPDF();
private:
    QSpinBox *spinYear;
    QTableWidget *table;
    QLabel *lblRegime;
    QLabel *lblCounts;
    QList<Safeguards::Obligation> obligations;
};

#endif
