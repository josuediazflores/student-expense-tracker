#pragma once

// The CSV import sheet's form: Match the columns when the file's layout is unknown, then the
// list of new expenses with a category pill on each. TransactionsPage docks it in an ExpenseSheet.
// It never calls the controller; the caller answers through the callbacks. It needs only
// QtWidgets and the display types, so the view tests can check it without the app.
//
// Widgets the tests find by objectName:
//   importSheetSummary    QLabel with the counts
//   importSheetRow        one QWidget per new row; property "line" = the file line
//   importCategoryPill    QPushButton per row showing its category; property "line"
//   importConfirm         QPushButton "Import N expenses"; disabled when there are no rows
//   importColumnsStep     the Match the columns container
//   importDateColumn, importNameColumn, importAmountColumn, importDebitColumn,
//   importCreditColumn    QComboBox pickers
//   importSpendingNegative, importSpendingPositive   checkable QPushButtons
//   importHasHeader       checkable QPushButton
//   importColumnsContinue QPushButton
//   importSheetError      QLabel; a whole-file problem from the controller, shown in place

#include "BudgetDisplay.h"

#include <QWidget>

#include <functional>

class QComboBox;
class QLabel;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

class ImportSheet : public QWidget {
public:
    explicit ImportSheet(QWidget *parent = nullptr);

    // Shows Match the columns when preview.needsColumns, else the preview list.
    void showPreview(const ImportPreview &preview);
    // The shown preview with the student's category picks applied to its rows.
    ImportPreview editedPreview() const;
    // The Match the columns answer.
    CsvColumns chosenColumns() const;
    // Does what picking a category from the row's pill menu does.
    void chooseCategory(int line, const QString &category);
    // The app passes its current appearance; the sheet draws its own card and text colors.
    void setDark(bool dark);

    std::function<void(const CsvColumns &)> onColumnsChosen;  // Continue on the columns step
    std::function<void(const ImportPreview &)> onImport;      // Import
    std::function<void()> onCancel;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    // A picker with the sample values of the column it shows.
    struct Picker {
        QComboBox *box;
        QLabel *sample;
    };

    Picker addPicker(QVBoxLayout *layout, const QString &label, const QString &name);
    void fillColumns();
    void fillList();
    void relabelColumns();
    void updateContinue();
    void showSample(const Picker &picker);
    void openCategoryMenu(QPushButton *pill, int line);
    QString columnTitle(int column) const;

    ImportPreview preview_;
    bool dark_ = false;
    QLabel *title_;
    QPushButton *cancel_;
    QLabel *error_;
    QWidget *columnsStep_;
    Picker date_, name_, amount_, debit_, credit_;
    QPushButton *spendingNegative_;
    QPushButton *spendingPositive_;
    QPushButton *hasHeader_;
    QPushButton *continue_;
    QWidget *listStep_;
    QLabel *summary_;
    QLabel *badNotes_;
    QLabel *empty_;
    QScrollArea *rowsScroll_;
    QVBoxLayout *rows_;
    QPushButton *confirm_;
};
