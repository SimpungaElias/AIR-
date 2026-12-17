#ifndef REGULATORFORMWIDGET_H
#define REGULATORFORMWIDGET_H

#include <QWidget>
#include "../../core/Code10Forms.h"

class QComboBox;
class QDateEdit;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QGroupBox;
class QScrollArea;

// Draws one page of a Code 10 report form, at the size it is given.
class Code10Canvas : public QWidget {
    Q_OBJECT
public:
    explicit Code10Canvas(QWidget *parent = nullptr);
    void setReport(const Code10::Report &r, int page);
    void setDisplayWidth(int w);           // the page keeps its proportions
    int heightFor(int w) const;
protected:
    void paintEvent(QPaintEvent *) override;
private:
    Code10::Report report;
    int page = 0;
};

// The regulator's view of one report (ICR, PIR or MBR) of the State to the
// IAEA. The State Safeguards Inspector picks the MBA, the period (or the date
// of the physical inventory) and the report number; the lines are filled in
// from the operator's records. The report can be signed and exported to PDF.
class RegulatorFormWidget : public QWidget {
    Q_OBJECT
public:
    // 'compact' is the Home page's view: no page title, display only (no line
    // editor and no signing; those are on the CSA pages R.1-R.3).
    explicit RegulatorFormWidget(Code10::Form form, bool compact = false, QWidget *parent = nullptr);

    Code10::Form form() const { return kind; }
    const Code10::Report &report() const { return current; }

    // The inspector's line editor. Rows of the lines table: the report's
    // lines, then the operator lines left out. These do the work of the
    // buttons, without the confirmations.
    QStringList fieldValues() const;               // the line in the editor, in column order
    void setFieldValues(const QStringList &cells);
    void selectRow(int row);
    int selectedRow() const;
    QString validate(const QStringList &cells) const;   // empty when the line can be saved
    bool addLine();                // Add Record
    bool saveLine();               // Save Changes (the selected line)
    bool deleteLine();             // Delete Selected
    bool restoreLine();            // Restore the operator's line
    void clearLine();              // Clear Form
    // The period of the report (ICR, MBR); the date of the inventory (PIR).
    void setPeriod(const QDate &from, const QDate &to);
    void setInventoryDate(const QDate &d);
    void setMba(const QString &mba);
    // Opens the report on the operator's data: ICR — every ICD line of the MBA;
    // MBR — the period of the operator's latest MBR.
    void usePeriodOfData();

public slots:
    void refresh();            // reloads MBAs and rebuilds the report
    void exportPdf();
    void signReport();

signals:
    void reportChanged();      // the inspector changed a line

protected:
    void showEvent(QShowEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void applyDefaultPeriod();
    void fitCanvas();
    void rebuild();
    void showPage(int page);
    void saveChoices();
    QWidget *buildEditor();
    void fillLinesTable();
    void updateButtons();
    void elementChanged();
    const Code10::LineInfo *infoOf(int row, int *lineIndex = nullptr) const;

    QList<QWidget*> fields;          // per column; nullptr for the entry no. and unused columns
    QStringList columns;
    QTableWidget *linesTable = nullptr;
    QLabel *lblEditing = nullptr;
    QPushButton *btnAdd = nullptr;
    QPushButton *btnSave = nullptr;
    QPushButton *btnDelete = nullptr;
    QPushButton *btnRestore = nullptr;
    bool canEdit = false;

    Code10::Form kind;
    Code10::Report current;
    int page = 0;

    QComboBox *comboMBA = nullptr;
    QDateEdit *dateFrom = nullptr;
    QDateEdit *dateTo = nullptr;
    QDateEdit *dateInventory = nullptr;
    QSpinBox *spinReportNo = nullptr;
    QPushButton *btnPrev = nullptr;
    QPushButton *btnNext = nullptr;
    QPushButton *btnSign = nullptr;
    QLabel *lblPage = nullptr;
    QLabel *lblNote = nullptr;
    Code10Canvas *canvas = nullptr;
    QScrollArea *scroll = nullptr;   // the form: scrolls sideways
    QScrollArea *page_ = nullptr;    // the whole page: scrolls up and down
    QComboBox *comboZoom = nullptr;
    QPushButton *btnPeriod = nullptr;
    bool periodChosen = false;     // the inspector chose the period: keep it
    bool shownOnce = false;
};

#endif // REGULATORFORMWIDGET_H
