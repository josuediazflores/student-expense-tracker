#pragma once

// The Budgets tab: one month at a time, with its Summary, Monthly plan and Categories cards
// and Add budget at the bottom. The overview and editor pages stay in BudgetsPage.cpp's
// BudgetView methods; this page asks the window to open them.

#include "Theme.h"

class RingChart;

// What the page asks the window to do.
struct BudgetsPageActions {
    std::function<void(int shownRow, QPushButton *source)> openBudget;
    std::function<void()> addBudget;
    std::function<void(QWidget *source)> editPlan;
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
    QWidget *makeCategoriesCard();
    QPushButton *makeCategoryRow(const BudgetMonthRow &row, bool dark, const QColor &track);
    void fillSummary(const BudgetMonthScreen &screen, bool dark, const QColor &track);
    void fillPlan(const BudgetMonthScreen &screen);
    void fillCategories(const BudgetMonthScreen &screen, bool dark, const QColor &track);

    BudgetController &controller_;
    BudgetsPageActions actions_;
    QDate month_;  // the first day of the shown month
    QDate currentMonth_;  // the first day of today's month at the last refresh
    QComboBox *icons_;  // never shown: the picker the glyph icons come from
    QLabel *title_;

    RingChart *ring_;
    QLabel *leftOf_;
    QLabel *pace_;
    QLabel *monthlyBudget_;
    QLabel *spent_;
    QLabel *remaining_;
    QHBoxLayout *statusSlot_;

    QPushButton *planEdit_;
    QWidget *planPrompt_;
    QLabel *planIncomeLabel_;
    QLabel *planIncome_;
    QLabel *planBillsLabel_;
    QLabel *planBills_;
    QLabel *planBudgetLabel_;
    QLabel *planBudget_;
    QLabel *planSavingsLabel_;
    QLabel *planSavings_;

    QVBoxLayout *rows_;
    QLabel *notAssigned_;
    QWidget *empty_;
};
