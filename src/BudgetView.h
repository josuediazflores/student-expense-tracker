#pragma once

#include "BudgetController.h"
#include "CategoryRules.h"

#include <QHash>
#include <QPalette>
#include <QPointer>
#include <QStringList>
#include <QWidget>
#include <QVector>

#include <array>
#include <functional>

class BudgetPageStack;
class BudgetsPage;
class CategoryGlyph;
class DecisionSheet;
class ExpenseSheet;
class ExpenseTagStrip;
class MonthSetupSheet;
class QButtonGroup;
class QComboBox;
class QDateEdit;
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
class TransactionsPage;

// Draws the screens the controller pushes and forwards raw input to it. It holds no
// business rules and sees no BudgetModel types; CategoryRules.h, like ExpenseTagRules.h, is a
// Core-only rules header the view shares for the expense sheet's category autofill.
class BudgetView : public QWidget, public BudgetDisplay {
public:
    explicit BudgetView(BudgetController &controller, QWidget *parent = nullptr);

    void showScreen(const BudgetScreen &screen) override;
    void showMessage(const QString &text, bool isError) override;
    // Opens the question after the controller call that raised it has returned.
    void askBudgetConflict(const QString &message) override;
    void askDeleteConfirmation(const QString &message) override;
    // Opens the first-run Set up your month sheet after the event loop starts, so the window
    // is shown.
    void askIncomeSetup() override;
    // Opens the decision sheet after the controller call that asked has returned.
    void askDecision(const DecisionPrompt &prompt) override;
    // An editor calls this just before a controller call that may ask a decision. The answer
    // then goes through resolve, which calls resolveDecision and, when the change saved,
    // finishes like the editor's own save; without one, the screen the controller shows
    // finishes it. Unless the change saved, focus returns to field, which takes the prompt's
    // fitAmount when it has one.
    void expectDecision(QWidget *field, std::function<bool(DecisionChoice)> resolve = {});
    // Switches to the Transactions tab and shows it with this filter.
    void openTransactions(const TransactionFilter &filter);

protected:
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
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
    QWidget *makeBudgetEditor();
    void openBudgetEditor(int row);
    void cancelBudgetEditor();
    QWidget *makeExpenseForm();
    void openExpenseSheet(QWidget *source);
    // Fills the expense sheet's category from the rules as the name is typed.
    void suggestExpenseCategory();
    void showHome(const BudgetScreen &screen);
    void applyAppearance();
    void updateResponsiveLayout(int width);
    void saveBudget();
    void saveExpense();
    // After a saved expense: clears the sheet, closes it, and moves its message to the page.
    void closeSavedExpense();
    void addExpenseTag();
    void refreshExpenseTags();
    void showBudgetConflict(const QString &message);
    void showDeleteConfirmation(const QString &message);
    void showDecision(const DecisionPrompt &prompt);
    void answerDecision(DecisionChoice choice);
    // Every sheet that covers the pages, for docking and for keeping the pages disabled.
    QList<ExpenseSheet *> sheets() const;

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
    TransactionsPage *transactionsPage_;
    int transactionsTab_ = -1;
    ExpenseSheet *expenseSheet_ = nullptr;
    MonthSetupSheet *monthSetup_ = nullptr;
    DecisionSheet *decision_ = nullptr;
    ExpenseSheet *decisionSheet_ = nullptr;
    DecisionPrompt decisionPrompt_;
    // The editor whose controller call asked the open decision; see expectDecision.
    QPointer<QWidget> decisionField_;
    std::function<bool(DecisionChoice)> decisionResolve_;
    int budgetsTab_ = -1;
    BudgetsPage *budgetsPage_ = nullptr;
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
    CategoryAutofill expenseAutofill_;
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
    QLabel *spendingBillsLabel_ = nullptr;
    QLabel *spendingBills_ = nullptr;
    QLabel *spendingTotalSpentLabel_ = nullptr;
    QLabel *spendingTotalSpent_ = nullptr;
    QLabel *spendingTotalsNote_ = nullptr;
    QPushButton *spendingAddIncome_ = nullptr;
    QPushButton *spendingIncludeBills_ = nullptr;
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
    QPalette appearancePalette_;
};
