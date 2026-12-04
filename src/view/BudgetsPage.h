#pragma once

// The Budgets tab shows a selectable spending chart and a list for each month.
// The overview and editor pages are built by BudgetView.

#include "Theme.h"

class RingChart;

// One budget's row: its glyph, name, status badge, bullet bar and amounts, drawn like a list
// row. The Budgets tab and Home share it; the caller connects clicked.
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

    // Asks the controller again for the shown month. It starts on today's month.
    void refresh();

private:
    void moveMonth(int moves);
    QWidget *makeSummaryCard();
    QWidget *makePlanCard();
    QWidget *makeSubscriptionsCard();
    QWidget *makeCategoriesCard();
    void updateChartPicker(const QVariant &selection);
    void fillSummary();
    void fillPlan(const BudgetMonthScreen &screen);
    void fillSubscriptions();
    void fillCategories(const BudgetMonthScreen &screen, bool dark, const QColor &track);

    BudgetController &controller_;
    BudgetsPageActions actions_;
    QDate month_;  // the first day of the shown month
    QDate currentMonth_;  // the first day of today's month at the last refresh
    QComboBox *icons_;  // never shown: the picker the glyph icons come from
    QLabel *title_;
    BudgetMonthScreen monthScreen_;

    QComboBox *chartPicker_;
    QPushButton *chartPrevious_;
    QPushButton *chartNext_;
    RingChart *ring_;
    QLabel *leftOf_;
    QLabel *pace_;
    QLabel *budgeted_;
    QLabel *spent_;
    QLabel *leftToBudgetLabel_;
    QLabel *leftToBudget_;
    QLabel *leftToBudgetLine_;
    QHBoxLayout *statusSlot_;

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
