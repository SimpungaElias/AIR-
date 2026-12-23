#include "MainWindow.h"
#include "Theme.h"
#include "UiHelpers.h"
#include "../db/DatabaseManager.h"
#include "../core/Session.h"
#include "../modules/ModuleSpec.h"

#include "views/HomeWidget.h"
#include "views/ReceiptWidget.h"
#include "views/GeneralLedgerWidget.h"
#include "views/LIIWidget.h"
#include "views/NLIWidget.h"
#include "views/MBRWidget.h"
#include "views/AdminWidget.h"
#include "views/BackupRestoreWidget.h"
#include "views/RecordModuleWidget.h"
#include "views/SqpEligibilityWidget.h"
#include "views/DeclarationCalendarWidget.h"
#include "views/AuditLogWidget.h"
#include "views/SystemSettingsWidget.h"
#include "views/TabbedPage.h"
#include "views/RegulatorFormWidget.h"
#include "views/SubmissionsWidget.h"

#include "dialogs/AIR_SplashScreen.h"
#include "dialogs/ChangePasswordDialog.h"

#include <QSettings>
#include <QHBoxLayout>
#include <QPixmap>
#include <QStyle>
#include <QFile>
#include <QTextStream>
#include <QApplication>
#include <QMessageBox>
#include <QPair>
#include <QSvgRenderer>
#include <QPainter>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QLayout>
#include <QWidgetAction>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    QFile file(":/resources/styles/main.qss");
    if (file.open(QFile::ReadOnly | QFile::Text)) {
        QTextStream stream(&file);
        qApp->setStyleSheet(stream.readAll());
        file.close();
    }

    setWindowTitle("AIR - Atom Inventory Record");
    UiHelpers::WheelGuard::install();
    setupUI();
    // Open at 1280x850, or smaller on a smaller screen: every page scrolls,
    // so nothing needs the window to be taller than the screen.
    QSize size(1280, 850);
    if (QScreen *screen = QApplication::primaryScreen())
        size = size.boundedTo(screen->availableGeometry().size() - QSize(40, 60));
    resize(size);
}

void MainWindow::setupUI() {
    QWidget *central = new QWidget;
    setCentralWidget(central);
    QVBoxLayout *mainLayout = new QVBoxLayout(central);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    stack = new QStackedWidget();
    setupHeader(mainLayout);
    buildPages();

    QWidget *body = new QWidget();
    QVBoxLayout *bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(10, 10, 10, 10);
    bodyLayout->addWidget(stack);
    mainLayout->addWidget(body);
}

// Every page sits in its own scroll area. The page fills the window and
// shrinks with it down to the least height it can work in (its tables keep
// their minimum heights); below that, the page scrolls instead of being cut
// off. A plain resizable QScrollArea would give pages with wrapped text their
// preferred height instead, and scroll even when the page could fit.
namespace {
class PageScrollArea : public QScrollArea {
public:
    PageScrollArea() {
        setObjectName("pageScroll");
        setWidgetResizable(false);
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        viewport()->installEventFilter(this);
    }
    void setPage(QWidget *page) {
        setWidget(page);
        page->installEventFilter(this);
        fit();
    }
protected:
    bool eventFilter(QObject *o, QEvent *e) override {
        const bool ours = (o == viewport() && e->type() == QEvent::Resize)
                       || (o == widget() && (e->type() == QEvent::LayoutRequest || e->type() == QEvent::Show));
        const bool r = QScrollArea::eventFilter(o, e);
        if (ours) QTimer::singleShot(0, this, [this]() { fit(); });
        return r;
    }
    void showEvent(QShowEvent *e) override { QScrollArea::showEvent(e); fit(); }
private:
    // The least height 'page' needs at 'width'.
    static int leastHeight(QWidget *page, int width) {
        QLayout *l = page->layout();
        if (l && l->hasHeightForWidth()) return l->minimumHeightForWidth(width);
        return page->minimumSizeHint().height();
    }
    void fit() {
        QWidget *page = widget();
        if (!page || fitting) return;
        fitting = true;
        const QSize room = maximumViewportSize();          // the viewport with no scroll bars
        const int bar = verticalScrollBar()->sizeHint().width();
        const int minW = qMax(page->minimumSizeHint().width(), page->minimumWidth());
        int w = qMax(room.width(), minW);
        int h = qMax(leastHeight(page, w), page->minimumHeight());
        if (h > room.height()) {                            // a vertical bar will show: less width
            w = qMax(room.width() - bar, minW);
            h = qMax(leastHeight(page, w), page->minimumHeight());
        }
        const int hbar = w > room.width() - (h > room.height() ? bar : 0) ? horizontalScrollBar()->sizeHint().height() : 0;
        h = qMax(h, room.height() - hbar);
        if (page->size() != QSize(w, h)) page->resize(w, h);
        fitting = false;
    }
    bool fitting = false;
};
} // namespace

int MainWindow::addPage(QWidget *page) {
    PageScrollArea *scroll = new PageScrollArea;
    scroll->setPage(page);
    pageScrolls.insert(page, scroll);
    return stack->addWidget(scroll);
}

void MainWindow::connectDataSignals(QWidget *page) {
    if (auto *r = qobject_cast<RecordModuleWidget*>(page))
        connect(r, &RecordModuleWidget::dataChanged, homeWidget, &HomeWidget::refreshData);
}

void MainWindow::buildPages() {
    auto record = [this](const QString &key) {
        RecordModuleWidget *w = new RecordModuleWidget(ModuleCatalog::spec(key));
        return w;
    };

    homeWidget = new HomeWidget();
    addPage(homeWidget);

    // ── SQP ────────────────────────────────────────────────────────────────
    sqpPages[0] = new SqpEligibilityWidget();
    const QStringList sqpKeys = {"sqp_initial_report", "sqp_annual_report", "sqp_transfer_report",
                                 "sqp_facility_notice", "sqp_exempted", "sqp_lof", "sqp_special_report",
                                 "sqp_correspondence"};
    for (int i = 0; i < sqpKeys.size(); ++i) sqpPages[i + 1] = record(sqpKeys[i]);

    // ── CSA ────────────────────────────────────────────────────────────────
    TabbedPage *registry = new TabbedPage();
    for (const auto &k : {QPair<QString,QString>{"csa_facility", "Facilities & LOFs"},
                          {"csa_mba", "Material Balance Areas"},
                          {"csa_kmp", "Key Measurement Points"}}) {
        RecordModuleWidget *w = record(k.first);
        connectDataSignals(w);
        registry->addPage(w, k.second);
    }
    csaPages[0] = registry;
    csaPages[1] = record("csa_diq");
    receiptWidget = new ReceiptWidget();   csaPages[2] = receiptWidget;
    liiWidget = new LIIWidget();           csaPages[3] = liiWidget;
    mbrWidget = new MBRWidget();           csaPages[4] = mbrWidget;
    TabbedPage *losses = new TabbedPage();
    nliWidget = new NLIWidget();
    losses->addPage(nliWidget, "Nuclear Loss Items (NLI)");
    RecordModuleWidget *special = record("csa_special_report");
    connectDataSignals(special);
    losses->addPage(special, "Special Reports (Para. 68)");
    csaPages[5] = losses;
    csaPages[6] = record("csa_srd");
    csaPages[7] = record("csa_transfer");
    glWidget = new GeneralLedgerWidget();  csaPages[8] = glWidget;
    csaPages[9] = record("csa_correspondence");

    // ── AP ─────────────────────────────────────────────────────────────────
    const QStringList apKeys = {"ap_rd", "ap_site", "ap_manufacturing", "ap_mines", "ap_source_material",
                                "ap_exempted", "ap_waste", "ap_annex2_exports", "ap_plans",
                                "ap_complementary_access", "ap_correspondence", "ap_checklist"};
    for (int i = 0; i < apKeys.size(); ++i) apPages[i] = record(apKeys[i]);
    DeclarationCalendarWidget *calendar = new DeclarationCalendarWidget();
    apPages[12] = calendar;
    apPages[13] = record("ap_functional");

    // ── Radioactive sources ────────────────────────────────────────────────
    const QStringList rsKeys = {"rs_authorization", "rs_source", "rs_movement", "rs_import_export",
                                "rs_incident", "rs_inventory", "rs_correspondence"};
    for (int i = 0; i < rsKeys.size(); ++i) rsPages[i] = record(rsKeys[i]);

    // ── Submissions and the regulatory review ──────────────────────────────
    const QStringList subAgreements = {Agreements::SQP, Agreements::CSA, Agreements::AP, Agreements::RS};
    for (int i = 0; i < 4; ++i) {
        SubmissionsWidget *w = new SubmissionsWidget(subAgreements[i], false);
        connect(w, &SubmissionsWidget::dataChanged, homeWidget, &HomeWidget::refreshData);
        submissionPages[i] = w;
    }
    SubmissionsWidget *review = new SubmissionsWidget(QString(), true);
    connect(review, &SubmissionsWidget::dataChanged, homeWidget, &HomeWidget::refreshData);
    // An imported CSA submission feeds the regulator's ICR, PIR and MBR.
    connect(review, &SubmissionsWidget::dataChanged, this, [this]() {
        for (QWidget *p : regulatorPages) static_cast<RegulatorFormWidget*>(p)->refresh();
    });
    reviewPage = review;
    connect(calendar, &DeclarationCalendarWidget::dataChanged, homeWidget, &HomeWidget::refreshData);

    // ── Regulator (State Safeguards Inspector): Code 10 reports ────────────
    regulatorPages[0] = new RegulatorFormWidget(Code10::Form::ICR);
    regulatorPages[1] = new RegulatorFormWidget(Code10::Form::PIR);
    regulatorPages[2] = new RegulatorFormWidget(Code10::Form::MBR);

    // ── Audit & Administration ─────────────────────────────────────────────
    auditPage = new AuditLogWidget();
    adminWidget = new AdminWidget();
    backupWidget = new BackupRestoreWidget();
    SystemSettingsWidget *settings = new SystemSettingsWidget();
    settingsPage = settings;
    connect(settings, &SystemSettingsWidget::settingsChanged, homeWidget, &HomeWidget::refreshData);

    for (QWidget *p : sqpPages) { addPage(p); connectDataSignals(p); }
    for (QWidget *p : csaPages) { addPage(p); connectDataSignals(p); }
    for (QWidget *p : apPages)  { addPage(p); connectDataSignals(p); }
    for (QWidget *p : rsPages)  { addPage(p); connectDataSignals(p); }
    for (QWidget *p : submissionPages) addPage(p);
    addPage(reviewPage);
    for (QWidget *p : regulatorPages) addPage(p);
    for (QWidget *p : {auditPage, static_cast<QWidget*>(adminWidget), static_cast<QWidget*>(backupWidget), settingsPage})
        addPage(p);

    connect(receiptWidget, &ReceiptWidget::dataChanged, homeWidget, &HomeWidget::refreshData);
    // A change in the ICR is carried into the GL, PIL, NLI and MBR: refresh them.
    connect(receiptWidget, &ReceiptWidget::dataChanged, [this]() {
        glWidget->refreshData();
        liiWidget->loadData();
        nliWidget->loadData();
        mbrWidget->loadData();
    });
    connect(glWidget, &GeneralLedgerWidget::dataChanged, homeWidget, &HomeWidget::refreshData);
    // What the operator records in the ICD, PIL/LII and MBR is carried into the
    // regulator's ICR, PIR and MBR at once.
    auto refreshRegulator = [this]() {
        for (QWidget *p : regulatorPages) static_cast<RegulatorFormWidget*>(p)->refresh();
    };
    connect(receiptWidget, &ReceiptWidget::dataChanged, this, refreshRegulator);
    connect(liiWidget, &LIIWidget::dataChanged, this, refreshRegulator);
    connect(liiWidget, &LIIWidget::dataChanged, homeWidget, &HomeWidget::refreshData);
    connect(mbrWidget, &MBRWidget::dataChanged, this, refreshRegulator);
    connect(mbrWidget, &MBRWidget::dataChanged, homeWidget, &HomeWidget::refreshData);

    // ── Menus ──────────────────────────────────────────────────────────────
    QMenu *sqpMenu = createMenu(btnSQP, "Small Quantities Protocol (SQP)");
    const QStringList sqpLabels = {"1.1  SQP Eligibility Monitor", "1.2  Report on Nuclear Material (Initial & Updates)",
                                   "1.3  Inventory Changes and Annual Update", "1.4  Export and Import Reports",
                                   "1.5  Facility Decisions and Design Information",
                                   "1.6  Exemption Requests and Exempted Material", "1.7  Location Information (LOFs)",
                                   "1.8  Special Reports (Loss or Seizure)", "1.9  IAEA Communications and Responses"};
    for (int i = 0; i < 9; ++i) addMenuEntry(sqpMenu, btnSQP, sqpLabels[i], sqpPages[i]);
    sqpMenu->addSeparator();
    addMenuEntry(sqpMenu, btnSQP, "Declaration Calendar", apPages[12]);
    submissionActions << addMenuEntry(sqpMenu, btnSQP, "Submissions to the Regulator", submissionPages[0]);

    QMenu *csaMenu = createMenu(btnCSA, QString());
    csaMenuHeading = csaMenu->addAction("Comprehensive Safeguards Agreement (CSA)");
    csaMenuHeading->setEnabled(false);
    csaMenu->addSeparator();
    const QStringList csaLabels = {"2.1  Facility & MBA Setup", "2.2  Design Information Questionnaire (DIQ)",
                                   "2.3  Inventory Change Document (ICD)", "2.4  Physical Inventory Listing (PIL / LII)",
                                   "2.5  Material Balance Report (MBR)", "2.6  Nuclear Losses & Special Reports",
                                   "2.7  Shipper/Receiver Differences", "2.8  International Transfer Notifications",
                                   "2.9  General Ledger (GL)", "2.10  IAEA Communications and Responses"};
    for (int i = 0; i < 10; ++i) csaFacilityActions << addMenuEntry(csaMenu, btnCSA, csaLabels[i], csaPages[i]);
    csaFacilityActions << csaMenu->addSeparator();
    csaFacilityActions << addMenuEntry(csaMenu, btnCSA, "Declaration Calendar", apPages[12]);
    QAction *csaSub = addMenuEntry(csaMenu, btnCSA, "Submissions to the Regulator", submissionPages[1]);
    csaFacilityActions << csaSub;
    submissionActions << csaSub;
    // The regulator's reports to the IAEA, built from the facility's records.
    csaRegulatorActions << csaMenu->addSeparator();
    QAction *regHeading = csaMenu->addAction("State Safeguards Inspector — reports to the IAEA (Code 10)");
    regHeading->setEnabled(false);
    csaRegulatorActions << regHeading;   // [1]
    const QStringList regLabels = {"R.1  Inventory Change Report (ICR)", "R.2  Physical Inventory Report (PIR)",
                                   "R.3  Material Balance Report (MBR)"};
    for (int i = 0; i < 3; ++i) csaRegulatorActions << addMenuEntry(csaMenu, btnCSA, regLabels[i], regulatorPages[i]);

    QMenu *apMenu = createMenu(btnAP, "Additional Protocol (AP) — Article 2 declarations");
    const QStringList apLabels = {"3.1  Fuel-Cycle R&D — Art. 2.a.(i), 2.b.(i)", "3.2  Site Declarations — Art. 2.a.(iii)",
                                  "3.3  Annex I Manufacturing — Art. 2.a.(iv)", "3.4  Mines and Concentration Plants — Art. 2.a.(v)",
                                  "3.5  Pre-34(c) Source Material — Art. 2.a.(vi)", "3.6  Exempted Material — Art. 2.a.(vii)",
                                  "3.7  Pu / HEU / U-233 Waste — Art. 2.a.(viii)", "3.8  Annex II Equipment and Material — Art. 2.a.(ix)",
                                  "3.9  Ten-Year Plans — Art. 2.a.(x)", "3.10  Complementary Access Log",
                                  "3.11  IAEA Communications and Responses", "3.12  Declaration Checklist",
                                  "3.13  Declaration Calendar"};
    for (int i = 0; i < 13; ++i) {
        if (i == 10 || i == 12) apMenu->addSeparator();
        addMenuEntry(apMenu, btnAP, apLabels[i], apPages[i]);
        if (i == 8) addMenuEntry(apMenu, btnAP, "3.14  Functionally Related Activities — Art. 2.b.(ii)", apPages[13]);
    }
    submissionActions << addMenuEntry(apMenu, btnAP, "Submissions to the Regulator", submissionPages[2]);

    QMenu *rsMenu = createMenu(btnRS, "Radioactive Sources — national register and controls");
    const QStringList rsLabels = {"4.1  Licences and Authorizations", "4.2  Sealed Source Register",
                                  "4.3  Source Movements", "4.4  Import and Export Notifications",
                                  "4.5  Lost, Stolen, Found or Damaged Sources", "4.6  Annual Source Inventory",
                                  "4.7  Regulatory Communications"};
    for (int i = 0; i < 7; ++i) addMenuEntry(rsMenu, btnRS, rsLabels[i], rsPages[i]);
    rsMenu->addSeparator();
    submissionActions << addMenuEntry(rsMenu, btnRS, "Submissions to the Regulator", submissionPages[3]);

    connect(btnReview, &QPushButton::clicked, [this]() {
        if (Session::instance().canReview()) showPage(reviewPage, btnReview);
    });

    QMenu *adminMenu = createMenu(btnAdmin, QString());
    addMenuEntry(adminMenu, btnAdmin, "User Management", adminWidget);
    addMenuEntry(adminMenu, btnAdmin, "Backup / Restore", backupWidget);
    addMenuEntry(adminMenu, btnAdmin, "System Settings", settingsPage);
    adminMenu->addSeparator();
    adminMenu->addAction("Show Intro Screen", [this]() {
        QSettings settings;
        settings.setValue("showSplash", true);
        AIRSplashScreen splash(this);
        splash.exec();
        settings.setValue("showSplash", splash.shouldShowOnStartup());
    });

    connect(btnHome, &QPushButton::clicked, [this]() { showPage(homeWidget, btnHome); });
    connect(btnAudit, &QPushButton::clicked, [this]() {
        if (Session::instance().canViewAudit()) showPage(auditPage, btnAudit);
    });
}

QPushButton *MainWindow::createNavButton(const QString &text) {
    QPushButton *btn = new QPushButton(text);
    btn->setProperty("class", "NavButton");
    btn->setFlat(true);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setStyleSheet(
        "QPushButton { padding: 8px 15px; font-weight: bold; color: #333; border: none; border-radius: 4px; }"
        "QPushButton:hover { background-color: #e2e6ea; }"
        "QPushButton[active='true'] { background-color: #003366; color: white; }"
        "QPushButton::menu-indicator { subcontrol-position: right center; right: 4px; }");
    navButtons << btn;
    return btn;
}

QMenu *MainWindow::createMenu(QPushButton *button, const QString &heading) {
    QMenu *menu = new QMenu(button);
    menu->setStyleSheet(Theme::MENU_STYLE);
    if (!heading.isEmpty()) {
        QAction *h = menu->addAction(heading);
        h->setEnabled(false);
        menu->addSeparator();
    }
    button->setMenu(menu);
    return menu;
}

QAction *MainWindow::addMenuEntry(QMenu *menu, QPushButton *navButton, const QString &label, QWidget *page) {
    return menu->addAction(label, [this, page, navButton]() { showPage(page, navButton); });
}

void MainWindow::setActiveNav(QPushButton *target) {
    for (QPushButton *b : navButtons) {
        b->setProperty("active", b == target);
        b->style()->unpolish(b);
        b->style()->polish(b);
    }
}

void MainWindow::showPage(QWidget *page, QPushButton *navButton) {
    if (page == homeWidget) homeWidget->refreshData();
    else if (page == csaPages[2]) { receiptWidget->refreshMBAList(); receiptWidget->refreshTable(); }
    else if (page == csaPages[3]) { liiWidget->refreshMBAList(); liiWidget->loadData(); }
    else if (page == csaPages[4]) { mbrWidget->refreshMBAList(); mbrWidget->loadData(); }
    else if (page == csaPages[5]) { nliWidget->refreshMBAList(); nliWidget->loadData(); }
    else if (page == csaPages[8]) { glWidget->refreshMBAList(); glWidget->refreshData(); }
    else if (page == apPages[12]) static_cast<DeclarationCalendarWidget*>(page)->refresh();
    else if (auto *reg = qobject_cast<RegulatorFormWidget*>(page)) reg->refresh();
    QScrollArea *scroll = pageScrolls.value(page);
    stack->setCurrentWidget(scroll ? static_cast<QWidget*>(scroll) : page);
    setActiveNav(navButton);
}

void MainWindow::setUserRole(const QString &role) {
    currentUserRole = role;
    const Session &session = Session::instance();
    // Operators only see the agreement they work on; Admin and Inspector see all.
    const QList<QPair<QPushButton*, bool>> navItems = {
        {btnSQP, session.canView(Agreements::SQP)},
        {btnCSA, session.canView(Agreements::CSA)},
        {btnAP, session.canView(Agreements::AP)},
        {btnRS, session.canView(Agreements::RS)},
        {btnReview, session.canReview()},
        {btnAudit, session.canViewAudit()},
        {btnAdmin, session.isAdmin()}};
    // Rebuild the navigation row from the visible buttons so they stay evenly spaced.
    QHBoxLayout *nav = static_cast<QHBoxLayout*>(navBox->layout());
    while (QLayoutItem *item = nav->takeAt(0)) delete item;   // widgets are kept
    nav->addWidget(btnHome);
    int shown = 0;
    for (const auto &n : navItems) {
        n.first->setVisible(n.second);
        if (!n.second) continue;
        nav->addStretch();
        nav->addWidget(n.first);
        ++shown;
    }
    if (shown < 3) nav->addStretch();

    // CSA menu: facility pages for Admin, CSA Operator and Inspector; the
    // regulator's Code 10 reports for Admin and the State Safeguards Inspector.
    const bool facility = !session.isSsi();
    const bool regulator = session.canViewRegulatorReports();
    for (QAction *a : csaFacilityActions) a->setVisible(facility);
    for (QAction *a : csaRegulatorActions) a->setVisible(regulator);
    // With the facility pages above, a separator and a heading set the reports apart.
    csaRegulatorActions[0]->setVisible(regulator && facility);
    csaRegulatorActions[1]->setVisible(regulator && facility);
    // Operators and the Admin submit to the regulatory body; the inspectors do not.
    for (QAction *a : submissionActions) a->setVisible(session.canWrite());
    csaMenuHeading->setText(session.isSsi()
        ? QStringLiteral("CSA — State Safeguards Inspector (regulatory body)")
        : QStringLiteral("Comprehensive Safeguards Agreement (CSA)"));
    btnCSA->setToolTip(session.isSsi()
        ? QStringLiteral("The State's reports to the IAEA under the CSA: ICR, PIR and MBR")
        : QStringLiteral("Comprehensive Safeguards Agreement (INFCIRC/153)"));

    QString access;
    if (session.isOperator()) access = QString(" (%1 pages only)").arg(session.operatorAgreement());
    else if (session.isSsi()) access = QStringLiteral(" (regulatory body: review, ICR, PIR, MBR)");
    else if (!session.canWrite()) access = QStringLiteral(" (read-only)");
    lblUser->setText(QString("Signed in as <b>%1</b> &nbsp;·&nbsp; %2%3")
                     .arg(session.username().toHtmlEscaped(), role.toHtmlEscaped(), access));
    UiHelpers::applyRolePermissions(this);
    showPage(homeWidget, btnHome);
}

void MainWindow::setupHeader(QVBoxLayout *layout) {
    // --- 1. BRAND TOP BAR ---
    QWidget *brandBox = new QWidget();
    brandBox->setObjectName("BrandingContainer");
    brandBox->setStyleSheet("background-color: white; border-bottom: 1px solid #ddd;");
    QHBoxLayout *brandLay = new QHBoxLayout(brandBox);
    brandLay->setContentsMargins(20, 10, 20, 10);

    QLabel *logo = new QLabel();
    logo->setObjectName("LogoLabel");
    logo->setStyleSheet("border: none; background: transparent;");
    QSvgRenderer renderer(QString(":/icons/air_logo.svg"));
    if (renderer.isValid()) {
        qreal dpr = QApplication::primaryScreen()->devicePixelRatio();
        int h = qRound(55 * dpr);
        int w = qRound(h * renderer.defaultSize().width() / (double)renderer.defaultSize().height());
        QPixmap logoPixmap(w, h);
        logoPixmap.fill(Qt::transparent);
        QPainter painter(&logoPixmap);
        renderer.render(&painter);
        painter.end();
        logoPixmap.setDevicePixelRatio(dpr);
        logo->setPixmap(logoPixmap);
        logo->setFixedHeight(55);
    } else {
        logo->setText("AIR - Atom Inventory Record");
        logo->setStyleSheet("font-size: 20px; font-weight: bold; color: #003366; border: none;");
    }
    brandLay->addWidget(logo);
    brandLay->addStretch();

    lblUser = new QLabel;
    lblUser->setStyleSheet("color: #003366; border: none; margin-right: 12px;");
    brandLay->addWidget(lblUser);

    QPushButton *btnPassword = new QPushButton("Change Password");
    btnPassword->setCursor(Qt::PointingHandCursor);
    btnPassword->setStyleSheet("background-color: transparent; color: #0056b3; font-weight: bold; border: none; margin-right: 12px;");
    connect(btnPassword, &QPushButton::clicked, this, &MainWindow::changePassword);
    brandLay->addWidget(btnPassword);

    QPushButton *btnLogout = new QPushButton("Logout");
    btnLogout->setCursor(Qt::PointingHandCursor);
    btnLogout->setStyleSheet("background-color: transparent; color: #c0392b; font-weight: bold; border: none;");
    connect(btnLogout, &QPushButton::clicked, this, &MainWindow::logout);
    brandLay->addWidget(btnLogout);

    // --- 2. NAVIGATION BAR ---
    navBox = new QWidget();
    navBox->setObjectName("NavContainer");
    navBox->setStyleSheet("background-color: #f8f9fa; border-bottom: 1px solid #ccc;");
    QHBoxLayout *navLay = new QHBoxLayout(navBox);
    navLay->setContentsMargins(20, 5, 20, 5);
    navLay->setSpacing(0);

    btnHome = createNavButton("Home");
    btnSQP = createNavButton("SQP");
    btnSQP->setToolTip("Small Quantities Protocol");
    btnCSA = createNavButton("CSA");
    btnCSA->setToolTip("Comprehensive Safeguards Agreement (INFCIRC/153)");
    btnAP = createNavButton("AP");
    btnAP->setToolTip("Additional Protocol (INFCIRC/540)");
    btnRS = createNavButton("Sources");
    btnRS->setToolTip("Radioactive sources: licences, source register, movements, import/export, incidents");
    btnReview = createNavButton("Regulatory Review");
    btnReview->setToolTip("The operators' submissions: review, complete, accept or return, send to the IAEA");
    btnAudit = createNavButton("Audit Trail");
    btnAdmin = createNavButton("Administration");

    navLay->addWidget(btnHome);
    navLay->addStretch();
    navLay->addWidget(btnSQP);
    navLay->addStretch();
    navLay->addWidget(btnCSA);
    navLay->addStretch();
    navLay->addWidget(btnAP);
    navLay->addStretch();
    navLay->addWidget(btnRS);
    navLay->addStretch();
    navLay->addWidget(btnReview);
    navLay->addStretch();
    navLay->addWidget(btnAudit);
    navLay->addStretch();
    navLay->addWidget(btnAdmin);

    layout->addWidget(brandBox);
    layout->addWidget(navBox);
}

void MainWindow::changePassword() {
    ChangePasswordDialog dlg(false, this);
    dlg.exec();
}

void MainWindow::logout() {
    if (QMessageBox::question(this, "Logout", "Are you sure you want to logout?",
                              QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
        DatabaseManager::instance().logAudit("LOGOUT", "Security");
        this->hide();
        emit logoutRequested();
    }
}
