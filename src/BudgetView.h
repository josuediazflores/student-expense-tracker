#pragma once

#include "BudgetController.h"

#include <QPalette>
#include <QWidget>

#include <array>

class QComboBox;
class QDateEdit;
class QGroupBox;
class QHBoxLayout;
class QLabel;
class QAction;
class QBoxLayout;
class QButtonGroup;
class QLineEdit;
class QMenuBar;
class QProgressBar;
class QPushButton;
class QResizeEvent;
class QStackedWidget;
class QTableWidget;
class QVBoxLayout;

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
    void askIncomeSetup() override;
    // Mobile view locks the window to a phone's width and the compact layout. The choice is
    // remembered for the next launch.
    void setMobileView(bool mobile);

protected:
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    // The pages the navigation switches between, in navigation order.
    enum Page { Dashboard, Recurring, Spending, Transactions, PageCount };

    struct RecentExpenseRow {
        QWidget *container;
        QLabel *category;
        QLabel *date;
        QLabel *amount;
    };

    QMenuBar *makeMenuBar();
    // The sidebar (desktop view) or the bottom bar (mobile view). Both drive the same pages.
    QWidget *makeNavigation(bool bottomBar, QButtonGroup *&buttons);
    void showPage(Page page);
    void applyNavigationIcons();
    void applyCompactLayout(bool compact);
    QWidget *makeHomePage();
    QWidget *makeActiveBudgetRow(const ActiveBudgetRow &budget);
    QWidget *makeBudgetsPage();
    QWidget *makeRecurringPage();
    void showRecurring(const BudgetScreen &screen);
    QWidget *makeExpensesPage();
    QWidget *makeBudgetDetailsPanel();
    void toggleBudgetDetails(int row);
    void hideBudgetDetails();
    void fitBudgetColumns();
    void showHome(const BudgetScreen &screen);
    void applyAppearance();
    int controlHeight() const;
    // Gives every button and field the height for the current view.
    void applyControlHeight(QWidget *root = nullptr);
    void saveBudget();
    void updateSelectedBudget();
    void saveExpense();
    void showBudgetConflict(const QString &message);
    void showDeleteConfirmation(const QString &message);
    // firstRun offers Skip, and closing the dialog counts as skipping; otherwise it edits.
    void showIncomeSetup(bool firstRun);

    BudgetController &controller_;
    QStackedWidget *pages_;
    QLabel *pageTitle_;
    QWidget *sideNav_;
    QWidget *bottomNav_;
    QButtonGroup *sideButtons_ = nullptr;
    QButtonGroup *bottomButtons_ = nullptr;
    QComboBox *category_;
    QLineEdit *budgetAmount_;
    QDateEdit *startDate_;
    QDateEdit *endDate_;
    QComboBox *expenseCategory_;
    QLineEdit *expenseAmount_;
    QDateEdit *expenseDate_;
    QLabel *totalBudget_;
    QLabel *totalSpending_;
    QLabel *remaining_;
    QLabel *dailyAllowance_;
    QProgressBar *spendingProgress_;
    QLabel *incomePlanSummary_;
    QLabel *leftAfterBills_;
    QPushButton *incomePlanAction_;
    QLabel *recurringIncome_;
    QLabel *recurringBillsTotal_;
    QLabel *recurringLeft_;
    QVBoxLayout *recurringBillRows_;
    QLabel *recurringEmpty_;
    QPushButton *recurringAction_;
    QLabel *incomeSetupError_ = nullptr;  // set only while the income dialog is open
    QHBoxLayout *homeSummary_ = nullptr;
    QHBoxLayout *homeColumns_ = nullptr;
    QHBoxLayout *expenseColumns_ = nullptr;
    QVBoxLayout *activeBudgetRows_;
    QWidget *activeBudgetsEmpty_;
    QLabel *activeBudgetsEmptyTitle_;
    QLabel *homeMascot_;
    QPushButton *addBudgetAction_;
    std::array<RecentExpenseRow, 5> recentExpenses_;
    QLabel *recentExpensesEmpty_;
    QPushButton *recentExpensesAction_;
    QLabel *feedback_;
    QTableWidget *budgetsTable_;
    QTableWidget *expensesTable_;
    QWidget *budgetsEmpty_;
    QWidget *expensesEmpty_;
    QGroupBox *budgetDetailsPanel_;
    QLabel *budgetDetailsPeriod_;
    QLabel *budgetDetailsTotal_;
    QTableWidget *budgetDetailsTable_;
    QWidget *budgetDetailsEmpty_;
    int expandedBudgetRow_ = -1;
    std::array<int, 6> budgetHeaderHints_{};  // per budgets-table column, from fitBudgetColumns
    QPalette appearancePalette_;
    QVBoxLayout *contentLayout_ = nullptr;
    QBoxLayout *budgetButtons_ = nullptr;
    QAction *desktopViewAction_ = nullptr;
    QAction *mobileViewAction_ = nullptr;
    bool mobileView_ = false;
    QSize desktopSize_;  // the window size to return to when leaving mobile view
};
