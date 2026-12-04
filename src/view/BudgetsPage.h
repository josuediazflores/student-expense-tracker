#pragma once

// The Budgets section manages the selected month's category budgets and plan.
// The overview and editor pages are built by BudgetView.

#include "Theme.h"

// One budget's row: its glyph, name, status badge, bullet bar and amounts, drawn like a list
// row. Spending and Home share it; the caller connects clicked.
QPushButton *makeBudgetRow(const BudgetMonthRow &row, const QIcon &icon, bool dark, const QColor &track);

// What the page asks the window to do.
struct BudgetsPageActions {
    std::function<void(int shownRow, QPushButton *source)> openBudget;
    std::function<void()> addBudget;
    std::function<void(QWidget *source, const QDate &month)> editPlan;  // month: the first day of the shown month
    std::function<void(int row, QWidget *source)> openSubscription;  // row: as the Subscriptions card lists them
    std::function<void(QWidget *source)> addSubscription;
};

class BudgetsPage : public QWidget {
public:
    BudgetsPage(BudgetController &controller, BudgetsPageActions actions);

    // Asks the controller again for the shown month.
    void refresh();
    void setMonth(const QDate &date);

private:
    QWidget *makePlanCard();
    QWidget *makeSubscriptionsCard();
    QWidget *makeCategoriesCard();
    void fillPlan(const BudgetMonthScreen &screen);
    void fillSubscriptions();
    void fillCategories(const BudgetMonthScreen &screen, bool dark, const QColor &track);

    BudgetController &controller_;
    BudgetsPageActions actions_;
    QDate month_;  // the first day of the shown month
    QComboBox *icons_;  // never shown: the picker the glyph icons come from
    QLabel *title_;

    QPushButton *planEdit_;
    QWidget *planPrompt_;
    QLabel *planMoneyLabel_;
    QLabel *planMoney_;
    QLabel *planBillsLabel_;
    QLabel *planBills_;

    QLabel *subscriptionsTotal_;
    QVBoxLayout *subscriptionRows_;
    QLabel *subscriptionsEmpty_;

    QVBoxLayout *rows_;
    QWidget *empty_;
};
