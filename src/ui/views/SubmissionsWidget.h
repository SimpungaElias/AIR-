#ifndef SUBMISSIONSWIDGET_H
#define SUBMISSIONSWIDGET_H

#include <QWidget>
#include <QTableWidget>
#include <QComboBox>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include "../../core/Submissions.h"

// The operator -> regulatory body workflow.
//
// Operator mode (one page per agreement): the operator's submissions with the
// regulatory body's status and comments; submit the ICD, PIL and MBR of an MBA
// (CSA); save a submission as an exchange file and read the regulator's
// decision file.
//
// Review mode (Regulatory Review, State Safeguards Inspector and Admin): every
// submission received, its lines with what the IAEA format still lacks; the
// inspector completes missing values (shown apart from the operator's), returns
// the submission with comments or accepts it, marks it sent to the IAEA, and
// exports the report.
class SubmissionsWidget : public QWidget {
    Q_OBJECT
public:
    // 'agreement' empty with 'review' true: every agreement.
    SubmissionsWidget(const QString &agreement, bool review, QWidget *parent = nullptr);

public slots:
    void refresh();

signals:
    void dataChanged();

protected:
    void showEvent(QShowEvent *e) override;

private:
    void showSelected();
    int selectedId() const;
    void selectId(int id);
    void submitCsa();
    void saveFile();
    void importFile();
    void startReview();
    void returnSubmission();
    void acceptSubmission();
    void markSent();
    void editCell(int row, int column);
    void exportPdf();
    void exportIaeaForm();
    void changed(int keepId);

    QString m_agreement;
    bool m_review;
    QList<Submissions::Submission> subs;
    Submissions::Submission current;
    QList<QPair<QString, QString>> cols;

    QComboBox *comboAgreement = nullptr;
    QComboBox *comboStatus = nullptr;
    QLineEdit *txtSearch = nullptr;
    QTableWidget *table = nullptr;
    QLabel *lblInfo = nullptr;
    QTableWidget *lines = nullptr;
    QLabel *lblLinesHelp = nullptr;
    QPushButton *btnStart = nullptr, *btnReturn = nullptr, *btnAccept = nullptr, *btnSent = nullptr;
    QPushButton *btnSave = nullptr, *btnPdf = nullptr, *btnForm = nullptr;
};

#endif // SUBMISSIONSWIDGET_H
