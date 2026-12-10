#ifndef AIR_THEME_H
#define AIR_THEME_H

// =============================================================================
// Shared look & feel. These are the exact colours and styles already used by
// the AIR operations screens (ICR, LII, NLI, MBR, GL); new screens reuse them
// so the whole application stays visually consistent.
// =============================================================================

#include <QString>
#include <QStringList>
#include <QList>
#include <QPair>
#include <QSettings>
#include <QComboBox>
#include <QCompleter>

namespace Theme {

inline const QString NAVY        = QStringLiteral("#003366");
inline const QString BLUE        = QStringLiteral("#0056b3");
inline const QString DARK_BLUE   = QStringLiteral("#074282");
inline const QString RED         = QStringLiteral("#c0392b");
inline const QString GREEN       = QStringLiteral("#27ae60");
inline const QString ORANGE      = QStringLiteral("#e67e22");
inline const QString LIGHT_GREY  = QStringLiteral("#ecf0f1");
inline const QString ALERT_BG    = QStringLiteral("#ffcdd2");
inline const QString OK_BG       = QStringLiteral("#e8f5e9");

inline const QString GB_STYLE =
    "QGroupBox { border: 2px solid #003366; border-radius: 4px; margin-top: 24px;"
    "  padding-top: 16px; padding-left: 8px; padding-right: 8px; padding-bottom: 8px;"
    "  font-weight: bold; color: #003366; background-color: white; }"
    "QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left;"
    "  left: 12px; top: 4px; padding: 0px 4px; background-color: transparent; color: #003366; }";

inline const QString BTN_PRIMARY =
    "QPushButton { background-color: #0056b3; color: white; font-weight: bold;"
    "  padding: 8px 16px; border-radius: 4px; border: none; font-size: 10pt; }"
    "QPushButton:hover { background-color: #004494; }"
    "QPushButton:disabled { background-color: #9fb7d1; }";

inline const QString BTN_DARK =
    "QPushButton { background-color: #074282; color: white; font-weight: bold;"
    "  padding: 8px 16px; border-radius: 4px; border: none; font-size: 10pt; }"
    "QPushButton:hover { background-color: #003366; }";

inline const QString BTN_DANGER =
    "QPushButton { background-color: #c0392b; color: white; font-weight: bold;"
    "  padding: 8px 16px; border-radius: 4px; border: none; font-size: 10pt; }"
    "QPushButton:hover { background-color: #a93226; }";

inline const QString BTN_NEUTRAL =
    "QPushButton { background-color: #ecf0f1; color: #003366; font-weight: bold;"
    "  padding: 8px 16px; border-radius: 4px; border: 1px solid #003366; font-size: 10pt; }"
    "QPushButton:hover { background-color: #003366; color: white; }";

inline const QString TABLE_STYLE =
    "QHeaderView::section { background-color: #f0f0f0; font-weight: bold;"
    "  border: 1px solid #ccc; padding: 4px; color: #003366; }"
    "QTableWidget { border: 1px solid #003366; gridline-color: #e0e0e0; }";

inline const QString TAB_STYLE =
    "QTabWidget::pane { border: none; }"
    "QTabBar::tab { background: #ecf0f1; color: #003366; font-weight: bold; padding: 8px 18px;"
    "  border: 1px solid #ccc; border-bottom: none; border-top-left-radius: 4px; border-top-right-radius: 4px;"
    "  margin-right: 2px; }"
    "QTabBar::tab:selected { background: #003366; color: white; }";

inline const QString MENU_STYLE =
    "QMenu { background-color: #003366; color: white; }"
    "QMenu::item { padding: 8px 20px; }"
    "QMenu::item:selected { background-color: #002244; }"
    "QMenu::separator { height: 1px; background: #335c85; margin: 4px 10px; }"
    "QMenu::item:disabled { color: #8fa9c4; font-weight: bold; }";

inline const QString TITLE_STYLE    = QStringLiteral("color: #003366;");
inline const QString SUBTITLE_STYLE = QStringLiteral("color: #555555; font-size: 9pt;");

// Marks a control as a write action: hidden for read-only (Inspector) accounts.
inline const char *WRITE_PROPERTY = "requiresWrite";
// Marks a container whose input fields become read-only for Inspector accounts.
inline const char *ENTRY_FORM_PROPERTY = "entryForm";

inline const QList<QPair<QString,QString>> &countries() {
    static const QList<QPair<QString,QString>> list = {
        {"AF","Afghanistan"},{"AL","Albania"},{"DZ","Algeria"},{"AO","Angola"},{"AR","Argentina"},
        {"AM","Armenia"},{"AU","Australia"},{"AT","Austria"},{"AZ","Azerbaijan"},
        {"BD","Bangladesh"},{"BY","Belarus"},{"BE","Belgium"},{"BJ","Benin"},{"BO","Bolivia"},
        {"BW","Botswana"},{"BR","Brazil"},{"BG","Bulgaria"},{"BF","Burkina Faso"},{"BI","Burundi"},
        {"KH","Cambodia"},{"CM","Cameroon"},{"CA","Canada"},{"CF","Central African Republic"},
        {"TD","Chad"},{"CL","Chile"},{"CN","China"},{"CO","Colombia"},{"CG","Congo"},
        {"CD","Democratic Republic of the Congo"},{"CR","Costa Rica"},{"CI","Côte d'Ivoire"},
        {"HR","Croatia"},{"CU","Cuba"},{"CY","Cyprus"},{"CZ","Czech Republic"},{"DK","Denmark"},
        {"DJ","Djibouti"},{"DO","Dominican Republic"},{"EC","Ecuador"},{"EG","Egypt"},
        {"SV","El Salvador"},{"ER","Eritrea"},{"EE","Estonia"},{"SZ","Eswatini"},{"ET","Ethiopia"},
        {"FI","Finland"},{"FR","France"},{"GA","Gabon"},{"GM","Gambia"},{"GE","Georgia"},
        {"DE","Germany"},{"GH","Ghana"},{"GR","Greece"},{"GT","Guatemala"},{"GN","Guinea"},
        {"HT","Haiti"},{"HN","Honduras"},{"HU","Hungary"},{"IS","Iceland"},{"IN","India"},
        {"ID","Indonesia"},{"IR","Iran"},{"IQ","Iraq"},{"IE","Ireland"},{"IL","Israel"},
        {"IT","Italy"},{"JM","Jamaica"},{"JP","Japan"},{"JO","Jordan"},{"KZ","Kazakhstan"},
        {"KE","Kenya"},{"KR","Republic of Korea"},{"KW","Kuwait"},{"KG","Kyrgyzstan"},
        {"LA","Laos"},{"LV","Latvia"},{"LB","Lebanon"},{"LS","Lesotho"},{"LR","Liberia"},
        {"LY","Libya"},{"LT","Lithuania"},{"LU","Luxembourg"},{"MG","Madagascar"},
        {"MW","Malawi"},{"MY","Malaysia"},{"ML","Mali"},{"MT","Malta"},{"MR","Mauritania"},
        {"MU","Mauritius"},{"MX","Mexico"},{"MD","Moldova"},{"MN","Mongolia"},{"ME","Montenegro"},
        {"MA","Morocco"},{"MZ","Mozambique"},{"MM","Myanmar"},{"NA","Namibia"},{"NP","Nepal"},
        {"NL","Netherlands"},{"NZ","New Zealand"},{"NI","Nicaragua"},{"NE","Niger"},
        {"NG","Nigeria"},{"MK","North Macedonia"},{"NO","Norway"},{"OM","Oman"},{"PK","Pakistan"},
        {"PA","Panama"},{"PY","Paraguay"},{"PE","Peru"},{"PH","Philippines"},{"PL","Poland"},
        {"PT","Portugal"},{"QA","Qatar"},{"RO","Romania"},{"RU","Russia"},{"RW","Rwanda"},
        {"SA","Saudi Arabia"},{"SN","Senegal"},{"RS","Serbia"},{"SL","Sierra Leone"},
        {"SG","Singapore"},{"SK","Slovakia"},{"SI","Slovenia"},{"SO","Somalia"},
        {"ZA","South Africa"},{"SS","South Sudan"},{"ES","Spain"},{"LK","Sri Lanka"},
        {"SD","Sudan"},{"SE","Sweden"},{"CH","Switzerland"},{"SY","Syria"},{"TW","Taiwan"},
        {"TJ","Tajikistan"},{"TZ","Tanzania"},{"TH","Thailand"},{"TG","Togo"},{"TN","Tunisia"},
        {"TR","Turkey"},{"TM","Turkmenistan"},{"UG","Uganda"},{"UA","Ukraine"},
        {"AE","United Arab Emirates"},{"GB","United Kingdom"},{"US","United States"},
        {"UY","Uruguay"},{"UZ","Uzbekistan"},{"VE","Venezuela"},{"VN","Vietnam"},
        {"YE","Yemen"},{"ZM","Zambia"},{"ZW","Zimbabwe"},
    };
    return list;
}

// ── Organisation settings (Administration → System Settings) ────────────────
inline QString stateCode()        { return QSettings().value("Org/stateCode").toString(); }
inline QString stateName()        { return QSettings().value("Org/stateName").toString(); }
inline QString authorityName()    { return QSettings().value("Org/authority").toString(); }
inline QString defaultFacility()  { return QSettings().value("Org/facility").toString(); }

// Fills a searchable country combo and selects the configured State.
inline void populateCountryCombo(QComboBox *combo) {
    combo->setEditable(true);
    combo->setInsertPolicy(QComboBox::NoInsert);
    combo->completer()->setCompletionMode(QCompleter::PopupCompletion);
    combo->completer()->setFilterMode(Qt::MatchContains);
    for (const auto &p : countries())
        combo->addItem(p.first + " — " + p.second, p.first);
    const int idx = combo->findData(stateCode());
    combo->setCurrentIndex(idx >= 0 ? idx : -1);
    if (idx < 0) combo->setEditText(QString());
}

} // namespace Theme

#endif // AIR_THEME_H
