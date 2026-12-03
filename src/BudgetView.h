#pragma once

#include "BudgetController.h"

#include <QHash>
#include <QPalette>
#include <QPointer>
#include <QStringList>
#include <QWidget>
#include <QVector>

#include <array>

class BudgetPageStack;
class CategoryGlyph;
class ExpenseSheet;
class IncomePlanForm;
class ExpenseTagStrip;
class QButtonGroup;
class QComboBox;
class QCheckBox;
class QDateEdit;
class QDialog;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMouseEvent;
class QProgressBar;
class QPushButton;
class QResizeEvent;
class QTabWidget;
class QTableWidget;
class QToolButton;
class QVBoxLayout;
class BarChart;
class CategoryBars;
class ChartCarousel;
class RingChart;

// Draws the screens the controller pushes and forwards raw input to it. It holds no
// business rules and sees no Model types.
class BudgetView : public QWidget, public BudgetDisplay {
public:
    explicit BudgetView(BudgetController &controller, QWidget *parent = nullptr);

    void showScreen(const BudgetScreen &screen) override;
    void showMessage(const QString &text, bool isError) override;
    // Opens the question after the controller call that raised it has returned.
    void askBudgetConflict(const QString &message) override;
    void askDeleteConfirmation(const QString &message) override;
    // Opens the first-run income sheet after the event loop starts, so the window is shown.
    void askIncomeSetup() override;

protected:
    void changeEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    struct RecentExpenseRow {
        QWidget *container;
        CategoryGlyph *glyph;
        QLabel *category;
        QLabel *date;
        QLabel *amount;
        ExpenseTagStrip *tags;
    };

    QWidget *makeHomePage();
    QWidget *makeSpendingPage();
    // Fills the Spending page for its period, selected bar, and bills switch.
    void refreshSpending();
    void refreshSpendingBreakdown(const SpendingScreen &screen, bool dark, const QColor &grid,
                                  const QColor &muted);
    QWidget *makeActiveBudgetRow(const ActiveBudgetRow &budget);
    QWidget *makeBudgetOverviewPage();
    void openBudgetOverview(int row, QPushButton *source, bool fromBudgets);
    void closeBudgetOverview();
    QWidget *makeBudgetsPage();
    QPushButton *makeBudgetCard(const BudgetRow &budget, int row, bool showPeriod);
    QWidget *makeBudgetEditor();
    void openBudgetEditor(int row);
    void cancelBudgetEditor();
    QWidget *makeExpenseForm();
    QWidget *makeExpenseHistoryPage();
    QDialog *makeHistoryFiltersDialog(QWidget *parent);
    void closeExpenseHistory();
    void editSelectedExpense();
    void closeExpenseEditor();
    void rebuildExpenseHistoryFilters(const QStringList &activeCategories);
    void rebuildExpenseHistoryDates(const QVector<ExpenseRow> &expenses);
    void refreshExpenseHistoryFilters();
    void updateExpenseHistoryFilterButton();
    void openExpenseSheet(QWidget *source);
    void showHome(const BudgetScreen &screen);
    void applyAppearance();
    void updateResponsiveLayout(int width);
    void saveBudget();
    void saveExpense();
    void addExpenseTag();
    void refreshExpenseTags();
    void showBudgetConflict(const QString &message);
    QWidget *makeMonthlyMoneyCard();
    QWidget *makeIncomeSetupForm();
    void openIncomeSetup();
    void saveIncomeSetup();
    void skipIncomeSetup();
    QWidget *makeRecurringPage();
    void openRecurringPage();
    void closeRecurringPage();
    void saveRecurring();
    void showDeleteConfirmation(const QString &message);

    BudgetController &controller_;
    BudgetPageStack *pages_;
    QWidget *mainPage_;
    QWidget *budgetOverviewPage_;
    QWidget *budgetEditorPage_;
    int overviewRow_ = -1;
    int editingRow_ = -1;
    QWidget *budgetManagement_;
    QPushButton *editBudgetAction_;
    QPushButton *newBudgetAction_;
    QLabel *editorTitle_;
    QLabel *editorFeedback_;
    QLabel *overviewFeedback_;
    QPushButton *saveBudgetAction_;
    QVBoxLayout *budgetCards_;
    QWidget *expenseHistoryPage_;
    QWidget *expenseEditorPage_ = nullptr;
    QLabel *expenseEditFeedback_ = nullptr;
    ExpenseSheet *expenseSheet_ = nullptr;
    ExpenseSheet *incomeSetupSheet_ = nullptr;
    IncomePlanForm *incomeSetupForm_;
    QLabel *incomeSetupFeedback_;
    QWidget *recurringPage_;
    IncomePlanForm *recurringForm_;
    QLabel *recurringFeedback_;
    QLabel *monthlyTotals_;
    QLabel *leftAfterBills_;
    QLabel *leftThisMonth_;
    QLabel *monthlyMoneyHint_;
    QPushButton *monthlyMoneyAction_;
    QPushButton *budgetOverviewBack_;
    QPointer<QPushButton> budgetOverviewSource_;
    QLabel *budgetOverviewTitle_;
    QLabel *budgetOverviewPeriod_;
    QLabel *budgetOverviewAmount_;
    QLabel *budgetOverviewSpent_;
    QLabel *budgetOverviewBalance_;
    QTableWidget *budgetOverviewTransactions_;
    QWidget *budgetOverviewEmpty_;
    QTabWidget *tabs_;
    QComboBox *category_;
    QLineEdit *budgetAmount_;
    QDateEdit *startDate_;
    QDateEdit *endDate_;
    QComboBox *expenseCategory_;
    QLineEdit *expenseName_;
    QLineEdit *expenseAmount_;
    QDateEdit *expenseDate_;
    QWidget *expenseTags_;
    QHBoxLayout *expenseTagsLayout_;
    QStringList pendingExpenseTags_;
    QLabel *allowanceHeading_;
    QLabel *heroAmount_;
    QLabel *heroDetail_;
    QHBoxLayout *homeColumns_ = nullptr;
    QVBoxLayout *activeBudgetRows_;
    QWidget *activeBudgetsEmpty_;
    QLabel *activeBudgetsEmptyTitle_;
    QPushButton *addBudgetAction_;
    // The graph card: one graph at a time, swiped sideways. Its weekly graph opens the
    // daily breakdown card in its place.
    QWidget *graphCard_;
    ChartCarousel *homeGraphs_;
    QLabel *weeklySummary_;
    BarChart *weeklyChart_;
    QLabel *weeklySpendingEmpty_;
    QLabel *weekHint_;
    RingChart *homeRing_ = nullptr;
    QLabel *homeRingEmpty_ = nullptr;
    BarChart *homeIncomeChart_ = nullptr;  // only while the student has an income plan
    QLabel *homeIncomeSummary_ = nullptr;
    // Opens the Spending tab on this month, with one bar selected or -1 for all of it.
    void openSpendingMonth(int selected);
    QWidget *dailyCard_;
    QPushButton *backToWeeks_;

    // The Spending page.
    int spendingTab_ = -1;
    SpendingPeriod spendingPeriod_ = SpendingPeriod::Month;
    QDate spendingAnchor_;
    int spendingSelected_ = -1;
    QButtonGroup *spendingPeriods_ = nullptr;
    QLabel *spendingTitle_ = nullptr;
    QPushButton *spendingEarlier_ = nullptr;
    QPushButton *spendingLater_ = nullptr;
    BarChart *spendingChart_ = nullptr;
    QLabel *spendingHint_ = nullptr;
    QLabel *spendingTotalsTitle_ = nullptr;
    QLabel *spendingIncomeLabel_ = nullptr;
    QLabel *spendingIncome_ = nullptr;
    QLabel *spendingSpendLabel_ = nullptr;
    QLabel *spendingSpend_ = nullptr;
    QLabel *spendingNetLabel_ = nullptr;
    QLabel *spendingNet_ = nullptr;
    QPushButton *spendingAddIncome_ = nullptr;
    QCheckBox *spendingIncludeBills_ = nullptr;
    SpendingCompare spendingCompare_ = SpendingCompare::ThisPeriod;
    QToolButton *spendingCompareButton_ = nullptr;
    QLabel *spendingCompareNote_ = nullptr;
    QLabel *spendingCompareTotal_ = nullptr;
    QPushButton *spendingRingToggle_ = nullptr;
    RingChart *spendingRing_ = nullptr;
    CategoryBars *spendingBars_ = nullptr;
    QLabel *spendingEmpty_ = nullptr;
    struct DailyRowWidgets {
        QLabel *day;
        QProgressBar *bar;
        QLabel *amount;
    };
    std::array<DailyRowWidgets, 7> dailyRows_;
    QLabel *dailyTotal_;
    QLabel *dailyPeriod_;
    QPushButton *earlierWeek_;
    QPushButton *laterWeek_;
    QDate dailyAsOf_;
    int dailyWeekOffset_ = 0;
    QWidget *makeDailySpendingCard();
    void refreshDailyWeek();
    std::array<RecentExpenseRow, 5> recentExpenses_;
    QLabel *recentExpensesEmpty_;
    QPushButton *recentExpensesAction_;
    QLabel *feedback_;
    QLabel *expenseFeedback_;
    QLabel *historyFeedback_;
    QPushButton *historyFiltersButton_;
    QPushButton *showHistoryResults_;
    QTableWidget *expensesTable_;
    QLineEdit *historyTagSearch_ = nullptr;
    QLineEdit *historyMinAmount_ = nullptr;
    QLineEdit *historyMaxAmount_ = nullptr;
    QLabel *historyAmountFeedback_ = nullptr;
    QComboBox *historyYearFilter_ = nullptr;
    QComboBox *historyMonthFilter_ = nullptr;
    QComboBox *historyDayFilter_ = nullptr;
    QGridLayout *historyCategoryFilters_ = nullptr;
    QPushButton *historyToggleAllCategories_ = nullptr;
    QHash<QString, QCheckBox *> historyCategoryChecks_;
    QCheckBox *historyUncategorizedCheck_ = nullptr;
    QCheckBox *historyNoActiveBudgetCheck_ = nullptr;
    QStringList historyActiveCategories_;
    QVector<ExpenseRow> historyExpenses_;
    QWidget *budgetsEmpty_;
    QWidget *expensesEmpty_;
    QPalette appearancePalette_;
};
