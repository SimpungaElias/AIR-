#ifndef AIR_UIHELPERS_H
#define AIR_UIHELPERS_H

#include <QWidget>
#include <QComboBox>
#include <QLineEdit>
#include <QAbstractSpinBox>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QCheckBox>
#include <QAbstractItemView>
#include <QPushButton>
#include <QSettings>
#include "Theme.h"
#include "../db/DatabaseManager.h"
#include "../core/Session.h"

namespace UiHelpers {

// Fills an MBA combo with the MBAs of the CSA register (2.1) plus any codes the
// user saved locally under 'settingsKey', keeping the current text.
inline void fillMbaCombo(QComboBox *combo, const QString &settingsKey, const QStringList &extra = {}) {
    const QString current = combo->currentText();
    QStringList codes = DatabaseManager::instance().registeredMBAs();
    if (!settingsKey.isEmpty())
        for (const QString &m : QSettings().value(settingsKey).toStringList())
            if (!codes.contains(m)) codes << m;
    for (const QString &e : extra)
        if (!codes.contains(e)) codes << e;
    combo->blockSignals(true);
    combo->clear();
    combo->addItems(codes);
    if (!current.isEmpty()) {
        const int idx = combo->findText(current);
        if (idx >= 0) combo->setCurrentIndex(idx);
        else if (combo->isEditable()) combo->setEditText(current);
    }
    combo->blockSignals(false);
}

// Applies the signed-in role to a screen: for read-only (Inspector) accounts,
// controls marked as write actions are hidden and entry forms become read-only.
inline void applyRolePermissions(QWidget *root) {
    if (Session::instance().canWrite()) return;

    QList<QWidget*> all = root->findChildren<QWidget*>();
    all.prepend(root);
    for (QWidget *w : all) {
        if (w->property(Theme::WRITE_PROPERTY).toBool()) w->setVisible(false);
        if (!w->property(Theme::ENTRY_FORM_PROPERTY).toBool()) continue;
        for (QWidget *c : w->findChildren<QWidget*>()) {
            if (auto *le = qobject_cast<QLineEdit*>(c)) le->setReadOnly(true);
            else if (auto *sb = qobject_cast<QAbstractSpinBox*>(c)) sb->setReadOnly(true);
            else if (auto *pt = qobject_cast<QPlainTextEdit*>(c)) pt->setReadOnly(true);
            else if (auto *te = qobject_cast<QTextEdit*>(c)) te->setReadOnly(true);
            else if (auto *cb = qobject_cast<QComboBox*>(c)) cb->setEnabled(false);
            else if (auto *ch = qobject_cast<QCheckBox*>(c)) ch->setEnabled(false);
        }
    }
}

} // namespace UiHelpers

#endif
