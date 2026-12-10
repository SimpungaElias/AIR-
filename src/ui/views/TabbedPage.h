#ifndef TABBEDPAGE_H
#define TABBEDPAGE_H

#include <QWidget>
#include <QTabWidget>
#include <QVBoxLayout>
#include "../Theme.h"

// Groups several related screens (e.g. Facilities / MBAs / KMPs) as tabs.
class TabbedPage : public QWidget {
    Q_OBJECT
public:
    explicit TabbedPage(QWidget *parent = nullptr) : QWidget(parent) {
        QVBoxLayout *l = new QVBoxLayout(this);
        l->setContentsMargins(0, 6, 0, 0);
        tabs = new QTabWidget;
        tabs->setStyleSheet(Theme::TAB_STYLE);
        tabs->setDocumentMode(true);
        l->addWidget(tabs);
    }
    void addPage(QWidget *w, const QString &label) { tabs->addTab(w, label); }
    QTabWidget *tabWidget() const { return tabs; }
private:
    QTabWidget *tabs;
};

#endif
