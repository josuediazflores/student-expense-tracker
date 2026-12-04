#pragma once

// The Budgets tab: one month at a time, with its Summary, money (monthly or quarter) and
// Categories cards and Add budget at the bottom. The overview and editor pages stay in BudgetsPage.cpp's
// BudgetView methods; this page asks the window to open them.

#include "AnthropicClient.h"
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
    // The AI spending plan sheet, over the whole window; Apply sets this period's budgets.
    void openSpendingPlan();
    QWidget *makeSummaryCard();
    QWidget *makePlanCard();
    QWidget *makeSubscriptionsCard();
    QWidget *makeCategoriesCard();
    void fillSummary(const BudgetMonthScreen &screen, bool dark, const QColor &track);
    void fillPlan(const BudgetMonthScreen &screen);
    void fillSubscriptions();
    void fillCategories(const BudgetMonthScreen &screen, bool dark, const QColor &track);

    BudgetController &controller_;
    BudgetsPageActions actions_;
    std::unique_ptr<AnthropicClient> planClient_;
    std::unique_ptr<ApiKeyStore> planKeys_;
    QDate month_;  // the first day of the shown month
    QDate currentMonth_;  // the first day of today's month at the last refresh
    QComboBox *icons_;  // never shown: the picker the glyph icons come from
    QLabel *title_;

    RingChart *ring_;
    QLabel *leftOf_;
    QLabel *pace_;
    QLabel *budgeted_;
    QLabel *spent_;
    QLabel *leftToBudgetLabel_;
    QLabel *leftToBudget_;
    QLabel *leftToBudgetLine_;
    QHBoxLayout *statusSlot_;

    QButtonGroup *planPeriods_;  // Monthly | This quarter; the id is the BudgetPeriodKind
    QLabel *planHeading_;
    QPushButton *planEdit_;
    QWidget *planPrompt_;
    QLabel *planPromptTitle_;
    QLabel *planPromptHint_;
    QWidget *quarterWeek_;  // the quarter's title and this week's figure
    QLabel *quarterTitle_;
    QLabel *weekLeft_;
    QLabel *weekLeftLabel_;
    QLabel *planMoneyLabel_;
    QLabel *planMoney_;
    QLabel *planBillsLabel_;
    QLabel *planBills_;
    QLabel *quarterLeftLabel_;
    QLabel *quarterLeft_;

    QLabel *subscriptionsTotal_;
    QVBoxLayout *subscriptionRows_;
    QLabel *subscriptionsEmpty_;

    QVBoxLayout *rows_;
    QWidget *empty_;
};
