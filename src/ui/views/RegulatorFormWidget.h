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

// Draws one page of a Code 10 report form at the width of the widget.
class Code10Canvas : public QWidget {
    Q_OBJECT
public:
    explicit Code10Canvas(QWidget *parent = nullptr);
    void setReport(const Code10::Report &r, int page);
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override;
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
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
    // 'compact' leaves out the page title (used on the Home page).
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

public slots:
    void refresh();            // reloads MBAs and rebuilds the report
    void exportPdf();
    void signReport();

signals:
    void reportChanged();      // the inspector changed a line

private:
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
};

#endif // REGULATORFORMWIDGET_H
