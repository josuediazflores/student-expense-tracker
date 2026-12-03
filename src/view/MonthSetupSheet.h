#pragma once

// The Set up your month sheet: where the money comes from (Income or Allowance), the fixed
// bills, and the monthly budget the categories share. It opens the first time a budget is
// added, from Edit on the Budgets tab's Monthly plan card, and from Spending's "Add your
// income". It passes the text exactly as typed; the controller parses and checks it.

#include "Theme.h"

class ExpenseSheet;

// One row per fixed bill, with Add bill. It reports every change so the sheet's suggested
// budget and savings line stay live.
class BillRows : public QWidget {
public:
    BillRows();

    void setBills(const QVector<BillEntry> &bills);
    QVector<BillEntry> bills() const;
    // Runs after any bill is added, removed or typed in.
    void setChangeHandler(std::function<void()> handler) { changed_ = std::move(handler); }
    // Add bill, then each row's name, amount and remove, in the order they show.
    QList<QWidget *> focusChain() const;

private:
    struct BillRowFields {
        QWidget *container;
        QLineEdit *name;
        QLineEdit *amount;
        QPushButton *remove;
    };

    void addRow(const BillEntry &bill);
    void removeRow(QWidget *container);
    void notifyChanged();

    QPushButton *addBill_;
    QVBoxLayout *rowsLayout_;
    QLabel *noBills_;
    QVector<BillRowFields> rows_;
    std::function<void()> changed_;
};

class MonthSetupSheet : public QWidget {
public:
    // The sheet covers background below the window's header; parent is the window, which
    // also shows any decision a save asks. A save or skip that worked moves its message to
    // pageFeedback.
    MonthSetupSheet(BudgetController &controller, QWidget *background, BudgetView *parent,
                    QLabel *pageFeedback);

    // Fills the form from the saved plan, on the choose path when one is given. On the first
    // run closing the sheet counts as Skip; opened from Edit or Spending, closing just closes it.
    // afterSave takes the focus after a save that worked, for a source the save hides.
    void open(QWidget *source, bool firstRun, std::optional<MoneySource> choose = std::nullopt,
              QWidget *afterSave = nullptr);
    ExpenseSheet *sheet() const { return sheet_; }
    // Shows a controller message while the sheet is open; false when it is not.
    bool showMessage(const QString &text, bool isError);

private:
    void setSource(MoneySource source);
    void updateBudgetSuggestion();
    void updateSavings();
    void updateTabOrder();
    MoneySource source() const;
    void save();
    // After a save that worked: moves the message to the page and closes the sheet.
    void closeAfterSave();
    void skip();

    BudgetController &controller_;
    BudgetView *view_;
    QLabel *pageFeedback_;
    ExpenseSheet *sheet_;
    QVBoxLayout *layout_;
    QPushButton *cancel_;
    QPushButton *sourceIncome_;
    QPushButton *sourceAllowance_;
    QLabel *sourceHint_;
    QWidget *incomeSection_;
    QLineEdit *income_;
    BillRows *bills_;
    QWidget *budgetSection_;
    QLabel *budgetHint_;
    QLineEdit *budget_;
    QLabel *savings_;
    QLabel *feedback_;
    QPushButton *save_;
    QPushButton *skip_;
    bool firstRun_ = false;
    QPointer<QWidget> afterSave_;
    // Set once the student types in the budget field, so the suggestion stops replacing it.
    bool budgetEdited_ = false;
};
