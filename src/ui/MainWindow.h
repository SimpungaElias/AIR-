#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QMenu>
#include <QList>
#include <QHash>

class QScrollArea;

class HomeWidget;
class ReceiptWidget;
class GeneralLedgerWidget;
class LIIWidget;
class NLIWidget;
class MBRWidget;
class AdminWidget;
class BackupRestoreWidget;

// Main window. Navigation:
//   Home | SQP (Small Quantities Protocol) | CSA (Comprehensive Safeguards
//   Agreement) | AP (Additional Protocol) | Audit Trail | Administration
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    void setUserRole(const QString &role);

signals:
    void logoutRequested();

private slots:
    void logout();
    void changePassword();

private:
    void setupUI();
    void setupHeader(QVBoxLayout *layout);
    void buildPages();
    int addPage(QWidget *page);
    void showPage(QWidget *page, QPushButton *navButton);
    void setActiveNav(QPushButton *target);
    QPushButton *createNavButton(const QString &text);
    QMenu *createMenu(QPushButton *button, const QString &heading);
    QAction *addMenuEntry(QMenu *menu, QPushButton *navButton, const QString &label, QWidget *page);
    void connectDataSignals(QWidget *page);

    QString currentUserRole;
    QStackedWidget *stack;
    QHash<QWidget*, QScrollArea*> pageScrolls;   // page -> the scroll area it sits in
    QWidget *navBox;
    QLabel *lblUser;
    QPushButton *btnHome, *btnSQP, *btnCSA, *btnAP, *btnRS, *btnReview, *btnAudit, *btnAdmin;
    QList<QPushButton*> navButtons;

    // Pages
    HomeWidget *homeWidget;
    ReceiptWidget *receiptWidget;
    GeneralLedgerWidget *glWidget;
    LIIWidget *liiWidget;
    NLIWidget *nliWidget;
    MBRWidget *mbrWidget;
    AdminWidget *adminWidget;
    BackupRestoreWidget *backupWidget;
    QWidget *sqpPages[9];
    QWidget *csaPages[10];
    QWidget *apPages[14];          // [12] Declaration Calendar, [13] Art. 2.b.(ii)
    QWidget *rsPages[7];           // radioactive sources 4.1-4.7
    // Submissions to the regulatory body (one page per agreement) and the
    // regulatory review (State Safeguards Inspector, Admin).
    QWidget *submissionPages[4];   // SQP, CSA, AP, RS
    QWidget *reviewPage;
    QList<QAction*> submissionActions;
    // The regulator's Code 10 reports (State Safeguards Inspector): ICR, PIR, MBR.
    QWidget *regulatorPages[3];
    // CSA menu: the facility's pages and the regulator's reports are shown
    // to different roles (facility: Admin, CSA Operator, Inspector; regulator:
    // Admin, State Safeguards Inspector).
    QList<QAction*> csaFacilityActions;
    QList<QAction*> csaRegulatorActions;
    QAction *csaMenuHeading = nullptr;
    QWidget *auditPage;
    QWidget *settingsPage;
};

#endif // MAINWINDOW_H
