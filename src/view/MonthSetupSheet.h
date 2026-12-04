#pragma once

// The Set up your month sheet: the one monthly money amount, the fixed bills, and the live
// left-to-budget line they leave for the month's category budgets. It opens the first time a
// budget is added, from Edit on the Budgets tab's Monthly plan card, and from Spending's "Add
// your monthly money". From the Budgets money card, when the student budgets by quarter, it
// becomes Set up your quarter: the quarter money, the quarter's name (or Starts and Ends dates
// when no SCU quarter holds today), the bills, and a live line for what is left to spread over
// the weeks. It passes the text exactly as typed; the controller parses and checks it.

#include "Theme.h"

class ExpenseSheet;

// One row per fixed bill, with Add bill. It reports every change so the sheet's left-to-budget
// line stays live.
class BillRows : public QWidget {
public:
    BillRows();

    void setBills(const QVector<BillEntry> &bills);
    QVector<BillEntry> bills() const;
    // Runs after any bill is added, removed or typed in.
    void setChangeHandler(std::function<void()> handler) { changed_ = std::move(handler); }
    // Add bill, then each row's name, amount, due day and remove, in the order they show.
    QList<QWidget *> focusChain() const;

private:
    struct BillRowFields {
        QWidget *container;
        QLineEdit *name;
        QLineEdit *amount;
        QLineEdit *dueDay;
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
    Q_OBJECT
public:
    // The sheet covers background below the window's header; parent is the window, which
    // also shows any decision a save asks. A save or skip that worked moves its message to
    // pageFeedback.
    MonthSetupSheet(BudgetController &controller, QWidget *background, BudgetView *parent,
                    QLabel *pageFeedback);

    // Fills the form from the saved plan. On the first run closing the sheet counts as Skip;
    // opened from Edit or Spending, closing just closes it. afterSave takes the focus after a
    // save that worked, for a source the save hides. month is the month whose budgets the
    // left-to-budget line counts; an invalid month means today's. The sheet is Set up your month.
    void open(QWidget *source, bool firstRun, QWidget *afterSave = nullptr, const QDate &month = {});
    // Opens Set up your quarter when the student budgets by quarter, else Set up your month.
    // Only the Budgets money card asks for this.
    void openQuarterPlan(QWidget *source, const QDate &month);
    ExpenseSheet *sheet() const { return sheet_; }
    // Shows a controller message while the sheet is open; false when it is not.
    bool showMessage(const QString &text, bool isError);

private:
    void openSheet(QWidget *source, bool firstRun, QWidget *afterSave, const QDate &month, bool quarterPlan);
    void updatePreview();
    void updateTabOrder();
    void save();
    // After a save that worked: moves the message to the page and closes the sheet.
    void closeAfterSave();
    void skip();

    BudgetController &controller_;
    BudgetView *view_;
    QLabel *pageFeedback_;
    ExpenseSheet *sheet_;
    QPushButton *cancel_;
    QLabel *title_;
    QLabel *moneyLabel_;
    QLineEdit *money_;
    QLabel *help_;
    QLabel *quarterTitle_;
    QWidget *dates_;  // Starts and Ends, for days past SCU's known quarters
    QDateEdit *start_;
    QDateEdit *end_;
    BillRows *bills_;
    QLabel *leftToBudget_;
    QLabel *leftToBudgetDetail_;
    QLabel *feedback_;
    QPushButton *save_;
    QPushButton *skip_;
    bool firstRun_ = false;
    bool quarter_ = false;       // the sheet is in quarter mode
    bool needsDates_ = false;    // quarter mode, with no SCU quarter holding today
    QDate month_;  // the month the left-to-budget line is for
    QPointer<QWidget> afterSave_;
};
