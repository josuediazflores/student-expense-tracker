// Home: the balance, this week's spending, active budgets, and recent expenses.
#include "BudgetView.h"

#include "BudgetPageStack.h"
#include "BudgetsPage.h"
#include "ExpenseSheet.h"
#include "HomePage.h"
#include "Theme.h"

QWidget *BudgetView::makeDailySpendingCard() {
    auto *card = new QWidget;
    card->setObjectName(QStringLiteral("dailySpendingCard"));
    card->setProperty("pageCard", true);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 14, 16, 16);
    layout->setSpacing(4);
    auto *header = new QHBoxLayout;
    header->setSpacing(4);
    backToWeeks_ = new QPushButton(QStringLiteral("‹  Back to weeks"));
    backToWeeks_->setProperty("pageBack", true);
    backToWeeks_->setFlat(true);
    header->addWidget(backToWeeks_, 0, Qt::AlignLeft);
    header->addStretch();
    connect(backToWeeks_, &QPushButton::clicked, this, [this] {
        dailyCard_->hide();
        weeklyCard_->show();
        const int i = qBound(0, WeeklySpending::weekCount - 1 + dailyWeekOffset_,
                             WeeklySpending::weekCount - 1);
        weeklySpendingPlot_->weekButton(i)->setFocus();
    });
    auto weekButton = [this, header](const QString &text, const QString &name, int step) {
        auto *button = new QPushButton(text);
        button->setProperty("weekButton", true);
        button->setAccessibleName(name);
        button->setToolTip(name);
        button->setFixedSize(30, 28);
        header->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, step] {
            dailyWeekOffset_ += step;
            refreshDailyWeek();
        });
        return button;
    };
    earlierWeek_ = weekButton(QStringLiteral("‹"), QStringLiteral("Previous seven days"), -1);
    laterWeek_ = weekButton(QStringLiteral("›"), QStringLiteral("Next seven days"), 1);
    layout->addLayout(header);
    layout->addWidget(makeLabel(QStringLiteral("Daily spending"), 17, true));
    dailyTotal_ = makeLabel({}, 24, true);
    dailyTotal_->setAccessibleName(QStringLiteral("Spending for the seven-day period"));
    layout->addWidget(dailyTotal_);
    dailyPeriod_ = makeLabel({}, 11, false, true);
    layout->addWidget(dailyPeriod_);
    layout->addSpacing(6);
    auto *rows = new QGridLayout;
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setHorizontalSpacing(10);
    rows->setVerticalSpacing(5);
    rows->setColumnStretch(1, 1);
    for (int i = 0; i < 7; ++i) {
        auto &row = dailyRows_[i];
        row.day = makeLabel({}, 12);
        row.amount = makeLabel({}, 12);
        row.bar = makeSpendingProgress({}, 6);
        rows->addWidget(row.day, i, 0);
        rows->addWidget(row.bar, i, 1);
        rows->addWidget(row.amount, i, 2, Qt::AlignRight);
    }
    layout->addLayout(rows);
    return card;
}

void BudgetView::refreshDailyWeek() {
    const auto week = controller_.dailySpending(dailyAsOf_.addDays(7LL * dailyWeekOffset_));
    dailyTotal_->setText(week.total);
    dailyPeriod_->setText(week.period);
    earlierWeek_->setEnabled(week.hasEarlier);
    laterWeek_->setEnabled(dailyWeekOffset_ < 0);
    for (int i = 0; i < 7; ++i) {
        auto &row = dailyRows_[i];
        const auto &day = week.days[i];
        row.day->setText(day.day);
        row.amount->setText(day.amount);
        row.bar->setValue(day.percentOfPeak);
        row.bar->setAccessibleName(QStringLiteral("%1, %2 spent").arg(day.day, day.amount));
        for (QLabel *label : {row.day, row.amount}) {
            label->setProperty("muted", day.percentOfPeak == 0);
            label->style()->unpolish(label);
            label->style()->polish(label);
        }
    }
}

QWidget *BudgetView::makeHomePage() {
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("homeScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("homePage"));
    auto *layout = makePageLayout(page);

    auto *balanceCard = new QWidget;
    balanceCard->setObjectName(QStringLiteral("balanceCard"));
    auto *balance = new QVBoxLayout(balanceCard);
    balance->setContentsMargins(20, 16, 20, 18);
    balance->setSpacing(4);
    allowanceHeading_ = makeLabel({}, 13, true);
    heroAmount_ = makeLabel({}, 42, true);
    heroDetail_ = makeLabel({}, 12, false, true);
    heroDetail_->setWordWrap(true);
    balance->addWidget(allowanceHeading_);
    balance->addWidget(heroAmount_);
    balance->addWidget(heroDetail_);
    layout->addWidget(balanceCard);

    homeColumns_ = new QHBoxLayout;
    homeColumns_->setSpacing(12);
    auto *budgetPanel = new QWidget;
    budgetPanel->setProperty("pageCard", true);
    auto *budgets = new QVBoxLayout(budgetPanel);
    budgets->setContentsMargins(16, 14, 16, 12);
    budgets->setSpacing(6);
    budgets->addWidget(makeLabel(QStringLiteral("Active budgets"), 17, true));
    activeBudgetRows_ = new QVBoxLayout;
    activeBudgetRows_->setSpacing(0);
    budgets->addLayout(activeBudgetRows_);

    activeBudgetsEmpty_ = new QWidget;
    auto *empty = new QHBoxLayout(activeBudgetsEmpty_);
    empty->setContentsMargins(0, 5, 0, 4);
    empty->setSpacing(10);
    homeMascot_ = new QLabel;
    homeMascot_->setPixmap(QPixmap(QStringLiteral(":/ui/student-mascot.png")));
    homeMascot_->setScaledContents(true);
    homeMascot_->setFixedSize(54, 54);
    empty->addWidget(homeMascot_);
    auto *emptyContent = new QVBoxLayout;
    emptyContent->setSpacing(5);
    activeBudgetsEmptyTitle_ = makeLabel(QString(), 12, true);
    emptyContent->addWidget(activeBudgetsEmptyTitle_);
    addBudgetAction_ = makeButton(QStringLiteral("Add a budget"), true);
    emptyContent->addWidget(addBudgetAction_, 0, Qt::AlignLeft);
    empty->addLayout(emptyContent);
    empty->addStretch();
    budgets->addWidget(activeBudgetsEmpty_);

    auto *budgetColumn = new QWidget;
    auto *budgetCards = new QVBoxLayout(budgetColumn);
    budgetCards->setContentsMargins(0, 0, 0, 0);
    budgetCards->setSpacing(12);
    budgetCards->addWidget(budgetPanel);
    homeColumns_->addWidget(budgetColumn, 6, Qt::AlignTop);

    weeklyCard_ = new QWidget;
    weeklyCard_->setObjectName(QStringLiteral("weeklySpending"));
    weeklyCard_->setProperty("pageCard", true);
    auto *weeklyLayout = new QVBoxLayout(weeklyCard_);
    weeklyLayout->setContentsMargins(16, 14, 16, 14);
    weeklyLayout->setSpacing(5);

    auto *weeklyHeader = new QHBoxLayout;
    auto *weeklyHeading = new QVBoxLayout;
    weeklyHeading->setSpacing(2);
    weeklyHeading->addWidget(makeLabel(QStringLiteral("Weekly spending"), 17, true));
    weeklySpendingPeriod_ = makeLabel(QString(), 11, false, true);
    weeklySpendingPeriod_->setObjectName(QStringLiteral("weeklySpendingPeriod"));
    weeklySpendingPeriod_->setWordWrap(true);
    weeklyHeading->addWidget(weeklySpendingPeriod_);
    weeklyHeader->addLayout(weeklyHeading);
    weeklySpendingTotal_ = makeLabel(QString(), 11, false, true);
    weeklySpendingTotal_->setObjectName(QStringLiteral("weeklySpendingTotal"));
    weeklySpendingTotal_->setWordWrap(true);
    weeklySpendingTotal_->setAlignment(Qt::AlignRight | Qt::AlignTop);
    weeklyHeader->addWidget(weeklySpendingTotal_, 1, Qt::AlignTop);
    weeklyLayout->addLayout(weeklyHeader);

    weeklySpendingPlot_ = new WeeklySpendingPlot;
    weeklyLayout->addWidget(weeklySpendingPlot_);
    weeklySpendingEmpty_ = makeLabel(QStringLiteral("No spending in the past four weeks."),
                                    11, false, true);
    weeklySpendingEmpty_->setWordWrap(true);
    weeklyLayout->addWidget(weeklySpendingEmpty_);
    weekHint_ = makeLabel(QStringLiteral("Select a week to see daily spending"), 11, false, true);
    weeklyLayout->addWidget(weekHint_);
    budgetCards->addWidget(weeklyCard_);
    dailyCard_ = makeDailySpendingCard();
    budgetCards->addWidget(dailyCard_);
    dailyCard_->hide();
    for (int i = 0; i < WeeklySpending::weekCount; ++i) {
        connect(weeklySpendingPlot_->weekButton(i), &QPushButton::clicked, this, [this, i] {
            dailyWeekOffset_ = i - (WeeklySpending::weekCount - 1);
            refreshDailyWeek();
            weeklyCard_->hide();
            dailyCard_->show();
            backToWeeks_->setFocus();
        });
    }

    auto *activityPanel = new QWidget;
    activityPanel->setProperty("pageCard", true);
    auto *activity = new QVBoxLayout(activityPanel);
    activity->setContentsMargins(16, 12, 16, 14);
    activity->setSpacing(0);
    auto *heading = new QHBoxLayout;
    auto *recentTitle = makeLabel(QStringLiteral("Recent transactions"), 17, true);
    recentTitle->setWordWrap(true);
    heading->addWidget(recentTitle);
    heading->addStretch();
    recentExpensesAction_ = new QPushButton;
    recentExpensesAction_->setObjectName(QStringLiteral("recentExpensesAction"));
    recentExpensesAction_->setFlat(true);
    heading->addWidget(recentExpensesAction_);
    activity->addLayout(heading);

    for (auto &expense : recentExpenses_) {
        expense.container = new QWidget;
        expense.container->setProperty("recentExpenseRow", true);
        auto *row = new QHBoxLayout(expense.container);
        row->setContentsMargins(0, 9, 0, 9);
        row->setSpacing(10);
        expense.glyph = new CategoryGlyph;
        row->addWidget(expense.glyph);
        expense.category = makeLabel(QString(), 12);
        expense.category->setTextFormat(Qt::PlainText);
        expense.date = makeLabel(QString(), 11, false, true);
        expense.amount = makeLabel(QString(), 12, true);
        auto *details = new QVBoxLayout;
        details->setSpacing(2);
        details->addWidget(expense.category);
        details->addWidget(expense.date);
        expense.tags = new ExpenseTagStrip;
        expense.tags->setFixedHeight(24);
        details->addWidget(expense.tags);
        row->addLayout(details, 1);
        row->addWidget(expense.amount);
        activity->addWidget(expense.container);
    }
    recentExpensesEmpty_ = makeLabel(QStringLiteral("No expenses yet."), 12, false, true);
    activity->addWidget(recentExpensesEmpty_);
    homeColumns_->addWidget(activityPanel, 5, Qt::AlignTop);
    layout->addLayout(homeColumns_);
    layout->addStretch(1);
    scroll->setWidget(page);
    return scroll;
}

QWidget *BudgetView::makeActiveBudgetRow(const ActiveBudgetRow &budget) {
    auto *widget = new QWidget;
    widget->setProperty("homeBudgetRow", true);
    auto *layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 6, 0, 8);
    layout->setSpacing(4);

    auto *heading = new QHBoxLayout;
    QString categoryText = budget.category;
    categoryText.replace(QStringLiteral("&"), QStringLiteral("&&"));
    auto *category = new QPushButton(categoryText);
    category->setObjectName(QStringLiteral("homeBudgetLink"));
    category->setFlat(true);
    category->setIcon(category_->itemIcon(category_->findText(budget.category)));
    category->setIconSize(QSize(16, 16));
    category->setAccessibleName(QStringLiteral("View budget overview for %1").arg(budget.category));
    connect(category, &QPushButton::clicked, this, [this, category, row = budget.shownRow] {
        openBudgetOverview(row, category, false);
    });
    heading->addWidget(category, 0, Qt::AlignLeft);
    heading->addStretch();
    auto *amount = makeLabel(budget.balance, 12, true);
    amount->setProperty("negative", budget.overBudget);
    amount->setProperty("warning", budget.nearLimit);
    if (budget.nearLimit) amount->setToolTip(QStringLiteral("Near this budget's limit."));
    heading->addWidget(amount);
    layout->addLayout(heading);

    auto *progress = makeSpendingProgress(QStringLiteral("%1 budget used").arg(budget.category), 4);
    progress->setProperty("negative", budget.overBudget);
    progress->setProperty("warning", budget.nearLimit);
    progress->setValue(budget.spendingPercent);
    layout->addWidget(progress);
    return widget;
}

void BudgetView::showHome(const BudgetScreen &screen) {
    const bool hasAllowance = !screen.dailyAllowance.isEmpty();
    allowanceHeading_->setText(hasAllowance ? QStringLiteral("Available to spend today")
                                           : QStringLiteral("Remaining budget"));
    heroAmount_->setText(hasAllowance ? screen.dailyAllowance : screen.remaining);
    heroDetail_->setText(hasAllowance ? QStringLiteral("%1 remaining across all budgets").arg(screen.remaining)
                                      : QStringLiteral("No active budgets today"));

    const bool hasPlan = !screen.monthlyIncome.isEmpty() || !screen.monthlyBills.isEmpty();
    QStringList totals;
    if (!screen.monthlyIncome.isEmpty())
        totals << QStringLiteral("Income %1").arg(screen.monthlyIncome);
    if (!screen.monthlyBills.isEmpty())
        totals << QStringLiteral("Fixed bills %1").arg(screen.monthlyBills);
    monthlyTotals_->setText(totals.join(QStringLiteral(" · ")) + QStringLiteral(" per month"));
    monthlyTotals_->setVisible(hasPlan);
    leftAfterBills_->setText(QStringLiteral("%1 left after bills").arg(screen.leftAfterBills));
    leftAfterBills_->setVisible(!screen.leftAfterBills.isEmpty());
    leftAfterBills_->setProperty("negative", screen.billsExceedIncome);
    leftAfterBills_->style()->unpolish(leftAfterBills_);
    leftAfterBills_->style()->polish(leftAfterBills_);
    leftThisMonth_->setText(QStringLiteral("This month: %1 left after %2 spent")
                                .arg(screen.leftThisMonth, screen.monthSpending));
    leftThisMonth_->setVisible(!screen.leftThisMonth.isEmpty());
    monthlyMoneyHint_->setVisible(!hasPlan);
    monthlyMoneyAction_->setText(hasPlan ? QStringLiteral("Edit") : QStringLiteral("Add income && bills"));
    monthlyMoneyAction_->setAccessibleName(hasPlan ? QStringLiteral("Edit income and bills")
                                                   : QStringLiteral("Add income and bills"));

    while (auto *item = activeBudgetRows_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (const ActiveBudgetRow &budget : screen.activeBudgets)
        activeBudgetRows_->addWidget(makeActiveBudgetRow(budget));
    const bool noBudgets = screen.budgets.isEmpty();
    activeBudgetsEmpty_->setVisible(screen.activeBudgets.isEmpty());
    activeBudgetsEmptyTitle_->setText(noBudgets ? QStringLiteral("No budgets yet.")
                                              : QStringLiteral("No active budgets."));
    homeMascot_->setVisible(noBudgets);

    dailyAsOf_ = screen.asOf;
    if (!dailyCard_->isHidden()) refreshDailyWeek();
    const auto &weekly = screen.weeklySpending;
    weeklySpendingPeriod_->setText(weekly.period);
    weeklySpendingTotal_->setText(QStringLiteral("%1 total").arg(weekly.total));
    weeklySpendingPlot_->setSpending(weekly);
    weeklySpendingPlot_->setVisible(weekly.hasSpending);
    weeklySpendingEmpty_->setVisible(!weekly.hasSpending);
    weekHint_->setVisible(weekly.hasSpending);
    if (!weekly.hasSpending) {
        dailyCard_->hide();
        weeklyCard_->show();
    }

    const bool noExpenses = screen.expenses.isEmpty();
    recentExpensesEmpty_->setVisible(noExpenses);
    recentExpensesAction_->setText(noExpenses ? QStringLiteral("Log your first expense")
                                              : QStringLiteral("View all"));
    recentExpensesAction_->setAccessibleName(noExpenses ? recentExpensesAction_->text()
                                                         : QStringLiteral("View all transactions"));
    for (qsizetype index = 0; index < static_cast<qsizetype>(recentExpenses_.size()); ++index) {
        auto &row = recentExpenses_[index];
        const bool hasExpense = index < screen.expenses.size();
        row.container->setVisible(hasExpense);
        if (hasExpense) {
            const auto &expense = screen.expenses.at(index);
            row.glyph->setIcon(category_->itemIcon(category_->findText(expense.category)));
            row.category->setText(expense.category);
            row.date->setText(expense.date);
            row.tags->setExpense(expense);
            row.tags->setVisible(!expense.tags.isEmpty());
            row.amount->setText(expense.amount);
        }
    }
}
