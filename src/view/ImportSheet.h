#pragma once

// The CSV import sheet's form: Match the columns when the file's layout is unknown, then the
// list of new expenses with a category pill on each. BudgetView docks it in an ExpenseSheet.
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

#include "BudgetDisplay.h"

#include <QWidget>

#include <functional>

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
};
