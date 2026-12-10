#ifndef AUDITLOGWIDGET_H
#define AUDITLOGWIDGET_H

#include <QWidget>
#include <QTableWidget>
#include <QLineEdit>
#include <QLabel>
#include "../../db/DatabaseManager.h"

// Read-only view of the hash-chained audit trail (all roles).
class AuditLogWidget : public QWidget {
    Q_OBJECT
public:
    explicit AuditLogWidget(QWidget *parent = nullptr);
public slots:
    void refresh();
protected:
    void showEvent(QShowEvent *e) override;
private slots:
    void applyFilter(const QString &text);
    void exportPDF();
private:
    QLabel *lblChain;
    QLineEdit *txtSearch;
    QTableWidget *table;
    QList<AuditEntry> entries;
};

#endif
