#pragma once

// The Dining page, pushed from Home's dining card: points left with the status, the pace chart
// against SCU's straight line, the loss warning near the end, Dining Plus, and the latest
// entries. It draws the controller's DiningScreen and asks the window to open its sheets.

#include "Theme.h"

class LineChart;

// What the page asks the window to do. source is the control to give the focus back to.
struct DiningPageActions {
    std::function<void()> back;
    std::function<void(QWidget *source)> editQuarter;
    std::function<void(QWidget *source)> nextQuarter;
    std::function<void(QWidget *source)> updateBalance;
    std::function<void(QWidget *source)> logPurchase;
    std::function<void(QWidget *source)> addMoney;
    std::function<void(QWidget *source, int row)> openEntry;
    // A purchase row opens its expense, by the row Transactions shows it at.
    std::function<void(int expenseRow)> openExpense;
};

class DiningPage : public QWidget {
public:
    DiningPage(BudgetController &controller, DiningPageActions actions);

    // Asks the controller again for today. Without a quarter the page keeps what it showed.
    void refresh();
    bool hasQuarter() const { return hasQuarter_; }
    // The page's own status line, for the message of an action taken from it.
    void setMessage(const QString &text, bool isError);
    QPushButton *backButton() const { return back_; }

private:
    QWidget *makeContent();
    QWidget *makeRecentRow(const DiningEntryRow &entry);
    void showChart(const DiningChart &chart);

    BudgetController &controller_;
    DiningPageActions actions_;
    bool hasQuarter_ = false;
    QPushButton *back_;
    QPushButton *editQuarter_;
    QLabel *title_;
    QLabel *feedback_;
    QLabel *pointsHeading_;
    QLabel *pointsLeft_;
    QHBoxLayout *statusSlot_;
    QLabel *safePace_;
    QLabel *setAside_;
    LineChart *chart_;
    QLabel *yourPace_;
    QLabel *projection_;
    QWidget *headsUpCard_;
    QLabel *headsUp_;
    QLabel *plusBalance_;
    QPushButton *addMoney_;
    QVBoxLayout *recentRows_;
    QLabel *recentEmpty_;
    QPushButton *nextQuarter_;
    QPushButton *updateBalance_;
    QPushButton *logPurchase_;
};
