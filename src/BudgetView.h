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

class AlertBanner;
class BudgetPageStack;
class BudgetsPage;
class CategoryGlyph;
class DecisionSheet;
class DiningPage;
class DiningSheets;
class ExpenseSheet;
class MonthSetupSheet;
class SubscriptionSheet;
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
class QTimer;
class QTableWidget;
class QVBoxLayout;
class BarChart;
class CategoryBars;
class ChartCarousel;
class ChartKey;
class LineChart;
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
    // Opens the three-choice question about a Dining Plus top-up and its expense.
    void askLinkedDelete(const LinkedDeletePrompt &prompt) override;
    // An editor calls this just before a controller call that may ask a decision. The answer
    // then goes through resolve, which calls resolveDecision and, when the change saved,
    // finishes like the editor's own save; without one, the screen the controller shows
    // finishes it. Unless the change saved, focus returns to field, which takes the prompt's
    // fitAmount when it has one.
    void expectDecision(QWidget *field, std::function<bool(DecisionChoice)> resolve = {});
    // Switches to the Transactions tab and shows it with this filter.
    void openTransactions(const TransactionFilter &filter);
    // Where Home's alert banner sends a system notification for each new alert; none by default.
    void setAlertNotifier(std::function<void(const QString &, const QString &)> notifier);

protected:
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    QWidget *makeHomePage();
    QWidget *makeSpendingPage();
    // Fills the Spending page for its period, selected bar, and bills switch.
    void refreshSpending();
    void refreshSpendingBreakdown(const SpendingScreen &screen, bool dark, const QColor &grid,
                                  const QColor &muted);
    // Home's rows. Each is rebuilt with the screen; the budget row is the Budgets tab's own.
    QWidget *makeUpcomingRow(const UpcomingBillRow &bill);
    QWidget *makeRecentRow(const TransactionRow &row);
    QPushButton *makeHomeBudgetRow(const BudgetMonthRow &row, bool dark, const QColor &track);
    void showHomeGraphs(const HomeScreen &home, const SpendingScreen &month);
    void showHomePace(const PaceGraph &pace, bool dark);
    void showHomeWeekly(const WeeklySpending &weekly);
    void showHomeRing(const SpendingScreen &month, bool dark);
    void showHomeMoney(const SpendingScreen &month, bool dark);
    void showHomeLists(const HomeScreen &home, const BudgetScreen &screen);
    // Home's dining points card, and the Dining page it opens.
    QWidget *makeHomeDiningCard();
    void showHomeDining(const DiningCard &dining);
    void openDiningPage();
    void closeDiningPage();
    QWidget *makeBudgetOverviewPage();
    void openBudgetOverview(int row, QPushButton *source, bool fromBudgets);
    void closeBudgetOverview();
    QWidget *makeBudgetsPage();
    QWidget *makeBudgetEditor();
    void openBudgetEditor(int row);
    void cancelBudgetEditor();
    QWidget *makeExpenseForm();
    // category, when given, is the one the sheet opens with.
    void openExpenseSheet(QWidget *source, const QString &category = {});
    // Opens the detail page of the expense shown at row, as the Transactions list does; Back
    // returns to the Dining page.
    void openExpenseDetail(int row);
    // Fills the expense sheet's category from the rules as the name is typed.
    void suggestExpenseCategory();
    // Dining points shows the Points / Dining Plus switch (when Dining Plus is in use) and
    // takes Repeats every month away; every other category is the other way round.
    void updateExpenseWallet();
    // Shows or hides the Repeats every month hint and keeps its day in step with the date.
    void updateExpenseRepeats();
    // Adds the subscription charges now due and returns how many; runs again at the next local midnight.
    int postDueSubscriptions();
    void armMidnightPost();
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
    void showLinkedDelete(const LinkedDeletePrompt &prompt);
    void showDecision(const DecisionPrompt &prompt);
    void answerDecision(DecisionChoice choice);
    // Every sheet that covers the pages, for docking and for keeping the pages disabled.
    QList<ExpenseSheet *> sheets() const;

    BudgetController &controller_;
    BudgetPageStack *pages_;
    QWidget *mainPage_;
    QWidget *budgetOverviewPage_;
    QWidget *budgetEditorPage_;
    DiningPage *diningPage_ = nullptr;
    DiningSheets *diningSheets_ = nullptr;
    SubscriptionSheet *subscriptionSheet_ = nullptr;
    QTimer *midnightPost_ = nullptr;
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
    QPushButton *expenseRepeats_;
    QWidget *expenseWallet_ = nullptr;
    QPushButton *expenseWalletPoints_ = nullptr;
    QPushButton *expenseWalletPlus_ = nullptr;
    QLabel *expenseRepeatsHint_;
    QWidget *expenseTags_;
    QHBoxLayout *expenseTagsLayout_;
    QStringList pendingExpenseTags_;
    CategoryAutofill expenseAutofill_;
    AlertBanner *alertBanner_ = nullptr;
    QLabel *heroHeading_;
    QLabel *heroAmount_;
    QLabel *heroDetail_;
    QLabel *weekHeading_;
    QLabel *weekAmount_;
    QWidget *homeDiningCard_ = nullptr;
    QPushButton *homeDiningQuarter_ = nullptr;
    QWidget *homeDiningPrompt_ = nullptr;
    QPushButton *homeDiningSetUp_ = nullptr;
    QLabel *homeDiningHeading_ = nullptr;
    QLabel *homeDiningAmount_ = nullptr;
    QLabel *homeDiningLine_ = nullptr;
    QHBoxLayout *homeDiningStatus_ = nullptr;
    QHBoxLayout *homeColumns_ = nullptr;
    QVBoxLayout *homeBudgetRows_;
    QWidget *homeBudgetsEmpty_;
    QLabel *homeBudgetsEmptyTitle_;
    QPushButton *addBudgetAction_;
    QVBoxLayout *homeUpcomingRows_;
    QLabel *homeUpcomingEmpty_;
    QVBoxLayout *homeRecentRows_;
    QLabel *recentExpensesEmpty_;
    QPushButton *recentExpensesAction_;
    // The graph card: one graph at a time, swiped sideways, each opening Spending when tapped.
    ChartCarousel *homeGraphs_;
    LineChart *homePace_;
    QLabel *homePaceSummary_;
    QLabel *weeklySummary_;
    BarChart *weeklyChart_;
    QLabel *weeklySpendingEmpty_;
    QLabel *weekHint_;
    RingChart *homeRing_ = nullptr;
    ChartKey *homeRingKey_ = nullptr;
    QLabel *homeRingEmpty_ = nullptr;
    BarChart *homeMoneyChart_ = nullptr;  // only while the student has monthly money saved
    QLabel *homeMoneySummary_ = nullptr;
    // The Sunday each weekly bar starts, and today, as of the last Home fill.
    std::array<QDate, WeeklySpending::weekCount> homeWeekStarts_;
    QDate homeToday_;
    // Opens the Spending tab on this month, with one bar selected or -1 for all of it.
    void openSpendingMonth(int selected);
    // Opens the Spending tab on the Sunday-Saturday week that starts on this day.
    void openSpendingWeek(const QDate &start);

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
    QComboBox *spendingComparePicker_ = nullptr;
    QLabel *spendingBreakdownLabel_ = nullptr;
    QLabel *spendingBreakdownAmount_ = nullptr;
    QLabel *spendingCompareNote_ = nullptr;
    QLabel *spendingCompareTotal_ = nullptr;
    QPushButton *spendingPeriodPurchases_ = nullptr;
    QPushButton *spendingRingToggle_ = nullptr;
    RingChart *spendingRing_ = nullptr;
    CategoryBars *spendingBars_ = nullptr;
    QLabel *spendingEmpty_ = nullptr;
    QLabel *feedback_;
    QLabel *expenseFeedback_;
    QPalette appearancePalette_;
};
