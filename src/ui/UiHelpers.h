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
#include <QHBoxLayout>
#include <QLabel>
#include <QTableWidget>
#include <QColor>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QHeaderView>
#include <QTableView>
#include <QTimer>
#include <QEvent>
#include <QWheelEvent>
#include <QApplication>
#include "Theme.h"
#include "../db/DatabaseManager.h"
#include "../core/Session.h"

namespace UiHelpers {

// Sizes the columns of a table to their contents. When the columns are
// narrower than the table they are widened to fill it; when they are wider,
// the table scrolls sideways instead of squeezing them. Refits whenever the
// rows or the size of the table change.
class ColumnFitter : public QObject {
public:
    ColumnFitter(QTableView *t, int maxWidth) : QObject(t), table(t), cap(maxWidth) {
        table->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        table->horizontalHeader()->setStretchLastSection(false);
        table->horizontalHeader()->setMinimumSectionSize(40);
        table->viewport()->installEventFilter(this);
        if (QAbstractItemModel *m = table->model()) {
            connect(m, &QAbstractItemModel::rowsInserted, this, [this]() { schedule(); });
            connect(m, &QAbstractItemModel::rowsRemoved, this, [this]() { schedule(); });
            connect(m, &QAbstractItemModel::modelReset, this, [this]() { schedule(); });
            connect(m, &QAbstractItemModel::layoutChanged, this, [this]() { schedule(); });
            connect(m, &QAbstractItemModel::columnsInserted, this, [this]() { schedule(); });
            connect(m, &QAbstractItemModel::dataChanged, this, [this]() { schedule(); });
            connect(m, &QAbstractItemModel::headerDataChanged, this, [this]() { schedule(); });
        }
        schedule();
    }
    void schedule() {
        if (pending) return;
        pending = true;
        QTimer::singleShot(0, this, [this]() { pending = false; fit(); });
    }
    void fit() {
        QHeaderView *h = table->horizontalHeader();
        if (busy || h->count() == 0) return;
        busy = true;
        table->resizeColumnsToContents();
        QList<int> shown;
        int total = 0;
        for (int i = 0; i < h->count(); ++i) {
            if (h->isSectionHidden(i)) continue;
            const int w = qBound(48, h->sectionSize(i) + 12, cap);
            h->resizeSection(i, w);
            total += w;
            shown << i;
        }
        const int room = table->viewport()->width();
        if (!shown.isEmpty() && total < room) {
            // Room to spare: widen every column in proportion.
            int used = 0;
            for (int k = 0; k < shown.size(); ++k) {
                const int i = shown[k];
                const int w = (k + 1 == shown.size()) ? room - used
                                                      : int(double(h->sectionSize(i)) * room / total);
                h->resizeSection(i, w);
                used += w;
            }
        }
        busy = false;
    }
protected:
    bool eventFilter(QObject *o, QEvent *e) override {
        if (o == table->viewport() && e->type() == QEvent::Resize) schedule();
        return QObject::eventFilter(o, e);
    }
private:
    QTableView *table;
    int cap;
    bool pending = false, busy = false;
};

inline void fitColumns(QTableView *t, int maxWidth = 320) { new ColumnFitter(t, maxWidth); }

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

// Gives 'page' a vertical scroll area and returns the layout of its content,
// so that forms and tables keep a usable size on small screens.
inline QVBoxLayout *scrollableLayout(QWidget *page) {
    QVBoxLayout *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    QScrollArea *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    outer->addWidget(scroll);
    QWidget *content = new QWidget;
    scroll->setWidget(content);
    return new QVBoxLayout(content);
}

// The action row shared by the CSA accountancy screens (ICR, PIL, MBR, NLI, GL):
// Add Record | Save Changes | Clear Form | Export PDF | Delete Selected.
struct RecordButtons {
    QPushButton *add = nullptr;
    QPushButton *save = nullptr;
    QPushButton *clear = nullptr;
    QPushButton *exportPdf = nullptr;
    QPushButton *remove = nullptr;
    QLabel *status = nullptr;     // "Editing line 3" / "New record"
    QHBoxLayout *layout = nullptr;
};

inline QPushButton *styledButton(const QString &text, const QString &bg, const QString &fg,
                                 const QString &hover, const QString &border = QString("none")) {
    QPushButton *b = new QPushButton(text);
    b->setStyleSheet(QString(
        "QPushButton { background-color: %1; color: %2; font-weight: bold; padding: 8px 16px;"
        "  border-radius: 4px; border: %4; font-size: 10pt; }"
        "QPushButton:hover { background-color: %3; color: white; }"
        "QPushButton:disabled { background-color: #ecf0f1; color: #999; border: 1px solid #ccc; }")
        .arg(bg, fg, hover, border));
    b->setMinimumHeight(32);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

inline RecordButtons makeRecordButtons() {
    RecordButtons r;
    r.layout = new QHBoxLayout;
    r.layout->setSpacing(8);
    r.status = new QLabel;
    r.status->setStyleSheet("color: #e67e22; font-weight: bold;");
    r.add = styledButton("Add Record", "#0056b3", "white", "#003366");
    r.add->setToolTip("Add the form as a new record");
    r.save = styledButton("Save Changes", "#27ae60", "white", "#003366");
    r.save->setToolTip("Save the form over the record selected in the table");
    r.save->setEnabled(false);
    r.clear = styledButton("Clear Form", "#ecf0f1", "#003366", "#003366", "1px solid #003366");
    r.clear->setToolTip("Empty the form and stop editing the selected record");
    r.exportPdf = styledButton("Export PDF", "#074282", "white", "#003366");
    r.remove = styledButton("Delete Selected", "#c0392b", "white", "#003366");
    for (QPushButton *b : {r.add, r.save, r.remove}) b->setProperty(Theme::WRITE_PROPERTY, true);
    r.layout->addWidget(r.status, 1);
    for (QPushButton *b : {r.add, r.save, r.clear, r.exportPdf, r.remove}) r.layout->addWidget(b);
    return r;
}

// Sets the action row for "new record" (id <= 0) or "editing record".
inline void setEditing(const RecordButtons &r, int id, const QString &what = QString(), bool locked = false) {
    const bool canWrite = Session::instance().canWrite();
    if (id <= 0) {
        r.status->clear();
        r.save->setEnabled(false);
    } else if (!canWrite) {
        r.status->setText(QString("Viewing %1").arg(what));
        r.save->setEnabled(false);
    } else if (locked) {
        r.status->setText(QString("%1 — generated from the ICD (2.3), change it there").arg(what));
        r.save->setEnabled(false);
    } else {
        r.status->setText(QString("Editing %1").arg(what));
        r.save->setEnabled(true);
    }
}

// Shades the rows generated from the ICD so they can be told apart.
inline void shadeDerivedRow(QTableWidget *table, int row, const QString &tooltip) {
    for (int c = 0; c < table->columnCount(); ++c) {
        QTableWidgetItem *it = table->item(row, c);
        if (!it) { it = new QTableWidgetItem; table->setItem(row, c, it); }
        it->setBackground(QColor("#ecf0f1"));
        it->setToolTip(tooltip);
    }
}

inline QLabel *derivedNote(const QString &text) {
    QLabel *l = new QLabel(text);
    l->setWordWrap(true);
    l->setStyleSheet("color: #555; font-size: 9pt; background-color: #ecf0f1; border: 1px solid #ccc;"
                     " border-radius: 3px; padding: 4px 8px;");
    return l;
}


// Scrolling a page with the mouse wheel must not change the dropdowns and
// number boxes the pointer passes over. Over one that has no keyboard focus
// the wheel scrolls the page instead; once clicked or tabbed into, it reacts
// to the wheel as usual. Installed once on the application.
class WheelGuard : public QObject {
public:
    static void install() {
        static WheelGuard *guard = nullptr;
        if (!guard && qApp) { guard = new WheelGuard(qApp); qApp->installEventFilter(guard); }
    }
protected:
    explicit WheelGuard(QObject *parent) : QObject(parent) {}
    bool eventFilter(QObject *o, QEvent *e) override {
        if (e->type() != QEvent::Wheel) return false;
        QWidget *w = qobject_cast<QWidget*>(o);
        if (!w || w->hasFocus() || !(qobject_cast<QComboBox*>(w) || qobject_cast<QAbstractSpinBox*>(w)))
            return false;
        // Hand the wheel to the page around it, as if the box were not there:
        // each parent in turn, until one (a scroll area) takes it.
        const QWheelEvent *we = static_cast<QWheelEvent*>(e);
        const QPointF global = we->globalPosition();
        for (QWidget *p = w->parentWidget(); p; p = p->parentWidget()) {
            QWheelEvent copy(QPointF(p->mapFromGlobal(global.toPoint())), global, we->pixelDelta(),
                             we->angleDelta(), we->buttons(), we->modifiers(), we->phase(), we->inverted());
            QCoreApplication::sendEvent(p, &copy);
            if (copy.isAccepted() || p->isWindow()) break;
        }
        return true;
    }
};

} // namespace UiHelpers

#endif
