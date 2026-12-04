// Monthly budgets, a budget's overview and editor, and the first-run month setup.
#include "BudgetView.h"

#include "BudgetPageStack.h"
#include "BudgetsPage.h"
#include "Charts.h"
#include "MonthSetupSheet.h"
#include "SubscriptionSheet.h"
#include "Theme.h"
#include "TransactionsPage.h"

#include <algorithm>

QWidget *BudgetView::makeBudgetOverviewPage() {
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("budgetOverviewPage"));
    auto *layout = makePageLayout(page);

    budgetOverviewBack_ = makeButton(QStringLiteral("← Home"));
    budgetOverviewBack_->setObjectName(QStringLiteral("budgetOverviewBack"));
    budgetOverviewBack_->setAccessibleName(QStringLiteral("Back to Home"));
    budgetOverviewBack_->setFlat(true);
    layout->addWidget(budgetOverviewBack_, 0, Qt::AlignLeft);
    connect(budgetOverviewBack_, &QPushButton::clicked, this, &BudgetView::closeBudgetOverview);
    auto *backShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), page);
    backShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(backShortcut, &QShortcut::activated, this, &BudgetView::closeBudgetOverview);

    auto *heading = new QVBoxLayout;
    heading->setSpacing(4);
    budgetOverviewTitle_ = makeLabel(QString(), 23, true);
    budgetOverviewTitle_->setObjectName(QStringLiteral("budgetOverviewTitle"));
    budgetOverviewTitle_->setTextFormat(Qt::PlainText);
    budgetOverviewTitle_->setWordWrap(true);
    heading->addWidget(budgetOverviewTitle_);
    budgetOverviewPeriod_ = makeLabel(QString(), 11, false, true);
    budgetOverviewPeriod_->setWordWrap(true);
    heading->addWidget(budgetOverviewPeriod_);
    layout->addLayout(heading);

    auto *summary = new QWidget;
    summary->setObjectName(QStringLiteral("budgetOverviewSummary"));
    auto *amounts = new QVBoxLayout(summary);
    amounts->setContentsMargins(18, 14, 18, 14);
    amounts->setSpacing(8);
    amounts->addWidget(makeLabel(QStringLiteral("Budget amount"), 12, true));
    budgetOverviewAmount_ = makeLabel(QString(), 30, true);
    budgetOverviewAmount_->setObjectName(QStringLiteral("budgetOverviewAmount"));
    budgetOverviewAmount_->setWordWrap(true);
    amounts->addWidget(budgetOverviewAmount_);

    auto *totals = new QHBoxLayout;
    budgetOverviewSpent_ = makeLabel(QString(), 12, true);
    budgetOverviewSpent_->setObjectName(QStringLiteral("budgetOverviewSpent"));
    budgetOverviewSpent_->setWordWrap(true);
    totals->addWidget(budgetOverviewSpent_);
    budgetOverviewBalance_ = makeLabel(QString(), 12, true);
    budgetOverviewBalance_->setWordWrap(true);
    budgetOverviewBalance_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    totals->addWidget(budgetOverviewBalance_);
    amounts->addLayout(totals);
    layout->addWidget(summary);

    budgetManagement_ = new QWidget;
    auto *actions = new QHBoxLayout(budgetManagement_);
    actions->setContentsMargins(0, 0, 0, 0);
    editBudgetAction_ = makeButton(QStringLiteral("Edit budget"));
    auto *remove = makeButton(QStringLiteral("Delete budget"));
    remove->setProperty("destructive", true);
    actions->addWidget(editBudgetAction_);
    actions->addWidget(remove);
    connect(editBudgetAction_, &QPushButton::clicked, this, [this] { openBudgetEditor(overviewRow_); });
    connect(remove, &QPushButton::clicked, this, [this] { controller_.requestDeleteBudget(overviewRow_); });
    layout->addWidget(budgetManagement_);
    overviewFeedback_ = makeLabel(QString(), 12);
    overviewFeedback_->setWordWrap(true);
    overviewFeedback_->hide();
    layout->addWidget(overviewFeedback_);

    layout->addWidget(makeLabel(QStringLiteral("Transactions"), 17, true));
    budgetOverviewTransactions_ = makeTable(
        {QStringLiteral("Date"), QStringLiteral("Amount"), QStringLiteral("Tags")});
    budgetOverviewTransactions_->setObjectName(QStringLiteral("budgetOverviewTransactions"));
    budgetOverviewTransactions_->setAccessibleName(QStringLiteral("Budget transactions"));
    budgetOverviewTransactions_->setAccessibleDescription(QStringLiteral("Newest first."));
    budgetOverviewTransactions_->setSelectionMode(QAbstractItemView::NoSelection);
    alignColumns(budgetOverviewTransactions_, {1});
    auto *columns = budgetOverviewTransactions_->horizontalHeader();
    columns->setMinimumSectionSize(0);
    columns->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    columns->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    columns->moveSection(2, 1);
    budgetOverviewEmpty_ = makeEmptyState(budgetOverviewTransactions_,
        QStringLiteral("No transactions yet"),
        QStringLiteral("Expenses must match the category and dates."));
    layout->addWidget(budgetOverviewTransactions_, 1);
    return page;
}

void BudgetView::openBudgetOverview(int row, QPushButton *source, bool fromBudgets) {
    const auto budget = controller_.budgetDetails(row);
    if (!budget) return;

    overviewRow_ = row;
    budgetManagement_->setVisible(fromBudgets);
    budgetOverviewBack_->setText(fromBudgets ? QStringLiteral("← Budgets") : QStringLiteral("← Home"));
    budgetOverviewBack_->setAccessibleName(fromBudgets ? QStringLiteral("Back to Budgets")
                                                 : QStringLiteral("Back to Home"));
    setInlineMessage(overviewFeedback_, {}, false);
    budgetOverviewSource_ = source;
    budgetOverviewTitle_->setText(budget->category);
    budgetOverviewPeriod_->setText(fromBudgets ? QStringLiteral("%1 · %2 planned per day")
                                               .arg(budget->period, budget->plannedPerDay)
                                         : budget->period);
    budgetOverviewAmount_->setText(budget->totalBudget);
    budgetOverviewSpent_->setText(QStringLiteral("%1 spent").arg(budget->totalSpent));
    budgetOverviewBalance_->setText(budget->balance);
    budgetOverviewBalance_->setProperty("negative", budget->overBudget);
    budgetOverviewBalance_->style()->unpolish(budgetOverviewBalance_);
    budgetOverviewBalance_->style()->polish(budgetOverviewBalance_);
    fillDatedExpenses(budgetOverviewTransactions_, budget->expenses);
    budgetOverviewEmpty_->setVisible(budget->expenses.isEmpty());
    pages_->showPage(budgetOverviewPage_, fromBudgets ? kBudgetEntranceDuration : kNavigationFadeDuration);
    budgetOverviewTransactions_->scrollToTop();
    budgetOverviewBack_->setFocus();
}

void BudgetView::closeBudgetOverview() {
    pages_->showPage(mainPage_);
    if (budgetOverviewSource_) budgetOverviewSource_->setFocus();
    budgetOverviewSource_.clear();
    overviewRow_ = -1;
}

BudgetsPage *BudgetView::makeBudgetsSection() {
    return new BudgetsPage(
        controller_,
        {[this](int row, QPushButton *source) { openBudgetOverview(row, source, true); },
         [this] { openBudgetEditor(-1); },
         [this](QWidget *source, const QDate &month) {
             monthSetup_->open(source, false, nullptr, month);
         },
         [this](int row, QWidget *source) { subscriptionSheet_->openEdit(source, row); },
         [this](QWidget *source) { subscriptionSheet_->openAdd(source); }});
}

BudgetsPage::BudgetsPage(BudgetController &controller, BudgetsPageActions actions)
    : controller_(controller), actions_(std::move(actions)) {
    setObjectName(QStringLiteral("budgetsPage"));
    setAccessibleName(QStringLiteral("Monthly budgets"));
    const QDate today = QDate::currentDate();
    month_ = QDate(today.year(), today.month(), 1);
    icons_ = makeCategoryPicker();
    icons_->setParent(this);
    icons_->hide();
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 6, 0, 0);
    layout->setSpacing(12);

    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Monthly budgets"), 21, true), 1);
    title_ = makeLabel(QString(), 12, false, true);
    title_->setObjectName(QStringLiteral("budgetMonthTitle"));
    title_->setTextFormat(Qt::PlainText);
    title_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    title_->setWordWrap(true);
    heading->addWidget(title_);
    layout->addLayout(heading);

    layout->addWidget(makeCategoriesCard());
    auto *add = makeButton(QStringLiteral("Add budget"), true);
    add->setObjectName(QStringLiteral("budgetAddBottom"));
    add->setAccessibleName(QStringLiteral("Add a budget"));
    add->setMinimumHeight(44);
    connect(add, &QPushButton::clicked, this, [this] { actions_.addBudget(); });
    layout->addWidget(add);
    layout->addWidget(makePlanCard());
    layout->addWidget(makeSubscriptionsCard());
}

void BudgetsPage::setMonth(const QDate &date) {
    const QDate month(date.year(), date.month(), 1);
    if (month == month_) return;
    month_ = month;
    refresh();
}

namespace {
// A card with a 17 pt heading, the way the other pages start theirs.
QVBoxLayout *makeCardLayout(QWidget *card, const QString &name) {
    card->setObjectName(name);
    card->setProperty("pageCard", true);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 12, 16, 14);
    layout->setSpacing(8);
    return layout;
}

// "Spent ........ $150.00": a name on the left and its amount on the right.
void addAmountRow(QGridLayout *grid, int row, const QString &name, QLabel **label, QLabel **amount) {
    auto *nameLabel = makeLabel(name, 13);
    if (label) *label = nameLabel;
    *amount = makeLabel(QString(), 13, true);
    (*amount)->setTextFormat(Qt::PlainText);
    (*amount)->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    grid->addWidget(nameLabel, row, 0);
    grid->addWidget(*amount, row, 2);
}

QGridLayout *makeAmountGrid() {
    auto *grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(10);
    grid->setColumnStretch(1, 1);
    return grid;
}

void setNegative(QLabel *label, bool negative) {
    label->setProperty("negative", negative);
    label->style()->unpolish(label);
    label->style()->polish(label);
}

Theme::Status themeStatus(BudgetStatus status) {
    switch (status) {
    case BudgetStatus::OnTrack: return Theme::Status::OnTrack;
    case BudgetStatus::Watch: return Theme::Status::Watch;
    case BudgetStatus::Over: break;
    }
    return Theme::Status::Over;
}
}  // namespace

QWidget *BudgetView::makeBudgetChartSummary() {
    auto *summary = new QWidget;
    summary->setObjectName(QStringLiteral("budgetChartSummary"));
    auto *layout = new QVBoxLayout(summary);
    layout->setContentsMargins(0, 6, 0, 0);
    layout->setSpacing(8);

    auto *heading = new QHBoxLayout;
    budgetChartSummaryTitle_ = makeLabel({}, 15, true);
    budgetChartSummaryTitle_->setObjectName(QStringLiteral("budgetChartSummaryTitle"));
    budgetChartSummaryTitle_->setWordWrap(true);
    heading->addWidget(budgetChartSummaryTitle_, 1);
    budgetChartStatus_ = new QHBoxLayout;
    heading->addLayout(budgetChartStatus_);
    layout->addLayout(heading);

    auto *grid = makeAmountGrid();
    addAmountRow(grid, 0, tr("Budgeted"), &budgetChartLimitLabel_, &budgetChartLimit_);
    addAmountRow(grid, 1, tr("Spent"), &budgetChartSpentLabel_, &budgetChartSpent_);
    addAmountRow(grid, 2, tr("Left to spend"), &budgetChartBalanceLabel_, &budgetChartBalance_);
    addAmountRow(grid, 3, tr("Left to budget"), &budgetChartUnassignedLabel_, &budgetChartUnassigned_);
    budgetChartLimit_->setObjectName(QStringLiteral("budgetChartLimit"));
    budgetChartSpent_->setObjectName(QStringLiteral("budgetChartSpent"));
    budgetChartBalance_->setObjectName(QStringLiteral("budgetChartBalance"));
    budgetChartUnassigned_->setObjectName(QStringLiteral("budgetLeftToBudget"));
    layout->addLayout(grid);

    budgetChartPace_ = makeLabel({}, 12, false, true);
    budgetChartPace_->setObjectName(QStringLiteral("budgetPaceLine"));
    budgetChartPace_->setWordWrap(true);
    layout->addWidget(budgetChartPace_);
    return summary;
}

void BudgetView::refreshBudgetChartSummary(const BudgetMonthScreen &screen,
                                            const SpendingChartBudget *budget, bool allBudgets) {
    const BudgetMonthRow *selected = nullptr;
    if (budget) {
        const auto row = std::find_if(screen.categories.cbegin(), screen.categories.cend(),
                                      [budget](const BudgetMonthRow &entry) {
                                          return entry.shownRow == budget->shownRow;
                                      });
        if (row != screen.categories.cend()) selected = &*row;
    }
    budgetChartSummary_->setVisible(!screen.categories.isEmpty() ||
                                   (!allBudgets && !screen.leftToBudget.isEmpty()));
    if (selected) budgetChartSummaryTitle_->setText(tr("Full budget progress"));
    else if (spendingPeriod_ == SpendingPeriod::Month)
        budgetChartSummaryTitle_->setText(tr("Monthly budget progress"));
    else budgetChartSummaryTitle_->setText(tr("%1 budget progress").arg(screen.title));
    const BudgetStatus status = selected ? selected->status : screen.status;
    const bool over = status == BudgetStatus::Over;
    budgetChartLimit_->setText(selected ? selected->budgeted : screen.budgeted);
    budgetChartLimitLabel_->setVisible(!allBudgets);
    budgetChartLimit_->setVisible(!allBudgets);
    budgetChartSpentLabel_->setText(selected || allBudgets ? tr("Spent") : tr("All expenses"));
    budgetChartSpent_->setText(selected ? selected->actual : screen.spent);
    budgetChartBalanceLabel_->setText(over ? tr("Over budget") : tr("Left to spend"));
    budgetChartBalance_->setText(selected ? selected->balanceAmount : screen.leftToSpend);
    setNegative(budgetChartBalance_, over);
    budgetChartPace_->setText(selected ? selected->paceLine : screen.paceLine);
    budgetChartPace_->setVisible(!budgetChartPace_->text().isEmpty());

    const bool showLeftToBudget = !selected && !screen.leftToBudget.isEmpty();
    budgetChartUnassignedLabel_->setVisible(showLeftToBudget);
    budgetChartUnassigned_->setVisible(showLeftToBudget);
    budgetChartUnassigned_->setText(screen.leftToBudget);
    setNegative(budgetChartUnassigned_, screen.leftToBudgetNegative);
    while (auto *item = budgetChartStatus_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    budgetChartStatus_->addWidget(Theme::statusBadge(themeStatus(status)));
}

void BudgetView::refreshGroupedBudgetChartSummary(const BudgetChartPeriod &screen,
                                                   const SpendingChartBudget *budget,
                                                   const QString &periodTitle, bool allBudgets) {
    const BudgetChartTotals *totals = &screen.totals;
    if (budget) {
        const auto category = std::find_if(screen.categories.cbegin(), screen.categories.cend(),
                                           [budget](const BudgetChartCategory &entry) {
                                               return entry.category == budget->category;
                                           });
        if (category != screen.categories.cend()) totals = &category->totals;
    }
    budgetChartSummary_->setVisible(!screen.categories.isEmpty());
    budgetChartSummaryTitle_->setText(tr("%1 budget progress").arg(periodTitle));
    budgetChartLimitLabel_->setVisible(!allBudgets);
    budgetChartLimit_->setVisible(!allBudgets);
    budgetChartLimit_->setText(totals->budgeted);
    budgetChartSpentLabel_->setText(budget ? tr("Spent") : tr("Spent in budgets"));
    budgetChartSpent_->setText(totals->spent);
    budgetChartBalanceLabel_->setText(totals->over ? tr("Over budget") : tr("Left to spend"));
    budgetChartBalance_->setText(totals->balance);
    setNegative(budgetChartBalance_, totals->over);
    budgetChartUnassignedLabel_->hide();
    budgetChartUnassigned_->hide();
    budgetChartPace_->hide();
    while (auto *item = budgetChartStatus_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    if (totals->over) budgetChartStatus_->addWidget(Theme::statusBadge(Theme::Status::Over));
}

QWidget *BudgetsPage::makePlanCard() {
    auto *card = new QWidget;
    auto *layout = makeCardLayout(card, QStringLiteral("monthlyPlanCard"));
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Monthly money"), 17, true), 1);
    planEdit_ = new QPushButton;
    planEdit_->setObjectName(QStringLiteral("monthlyPlanEdit"));
    planEdit_->setProperty("pageBack", true);
    planEdit_->setFlat(true);
    connect(planEdit_, &QPushButton::clicked, this, [this] { actions_.editPlan(planEdit_, month_); });
    heading->addWidget(planEdit_);
    layout->addLayout(heading);

    planPrompt_ = new QWidget;
    auto *prompt = new QVBoxLayout(planPrompt_);
    prompt->setContentsMargins(0, 0, 0, 0);
    prompt->setSpacing(2);
    prompt->addWidget(makeLabel(QStringLiteral("Add your monthly money"), 13, true));
    auto *hint = makeLabel(QStringLiteral("Your income, your allowance, or the most you want to "
                                          "spend this month. Bills and budgets come out of it."),
                           12, false, true);
    hint->setWordWrap(true);
    prompt->addWidget(hint);
    layout->addWidget(planPrompt_);

    auto *grid = makeAmountGrid();
    addAmountRow(grid, 0, QStringLiteral("Monthly money"), &planMoneyLabel_, &planMoney_);
    addAmountRow(grid, 1, QStringLiteral("Fixed bills"), &planBillsLabel_, &planBills_);
    layout->addLayout(grid);
    return card;
}

QWidget *BudgetsPage::makeSubscriptionsCard() {
    auto *card = new QWidget;
    auto *layout = makeCardLayout(card, QStringLiteral("subscriptionsCard"));
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Subscriptions"), 17, true), 1);
    auto *add = new QPushButton(QStringLiteral("Add"));
    add->setObjectName(QStringLiteral("subscriptionsAdd"));
    add->setAccessibleName(QStringLiteral("Add subscription"));
    add->setProperty("pageBack", true);
    add->setFlat(true);
    connect(add, &QPushButton::clicked, this, [this, add] { actions_.addSubscription(add); });
    heading->addWidget(add);
    layout->addLayout(heading);

    subscriptionsTotal_ = makeRowLabel(QString(), 12, false, true);
    subscriptionsTotal_->setObjectName(QStringLiteral("subscriptionsTotal"));
    layout->addWidget(subscriptionsTotal_);
    subscriptionRows_ = new QVBoxLayout;
    subscriptionRows_->setContentsMargins(0, 0, 0, 0);
    subscriptionRows_->setSpacing(0);
    layout->addLayout(subscriptionRows_);
    subscriptionsEmpty_ = makeRowLabel(
        QStringLiteral("No subscriptions yet. Turn on Repeats every month when you log an expense, "
                       "or add one here."),
        12, false, true);
    subscriptionsEmpty_->setObjectName(QStringLiteral("subscriptionsEmpty"));
    layout->addWidget(subscriptionsEmpty_);
    return card;
}

QWidget *BudgetsPage::makeCategoriesCard() {
    auto *card = new QWidget;
    auto *layout = makeCardLayout(card, QStringLiteral("budgetCategoriesCard"));
    rows_ = new QVBoxLayout;
    rows_->setContentsMargins(0, 0, 0, 0);
    rows_->setSpacing(0);
    layout->addLayout(rows_);

    empty_ = new QWidget;
    empty_->setObjectName(QStringLiteral("budgetCategoriesEmpty"));
    auto *empty = new QVBoxLayout(empty_);
    empty->setContentsMargins(0, 0, 0, 0);
    empty->setSpacing(2);
    empty->addWidget(makeLabel(QStringLiteral("No budgets this month"), 13, true));
    auto *hint = makeLabel(QStringLiteral("Choose Add budget to set a spending limit for a "
                                          "category."), 12, false, true);
    hint->setWordWrap(true);
    empty->addWidget(hint);
    layout->addWidget(empty_);
    return card;
}

void BudgetsPage::refresh() {
    const auto screen = controller_.budgetMonthScreen(month_.year(), month_.month());
    title_->setText(screen.title);
    fillPlan(screen);
    fillSubscriptions();
    const bool dark = appearanceIsDark();
    fillCategories(screen, dark, Theme::gridColor(dark));
}

void BudgetsPage::fillPlan(const BudgetMonthScreen &screen) {
    planEdit_->setText(screen.hasPlan ? QStringLiteral("Edit") : QStringLiteral("Set up"));
    planEdit_->setAccessibleName(screen.hasPlan ? QStringLiteral("Edit monthly plan")
                                                : QStringLiteral("Set up your month"));
    planPrompt_->setVisible(screen.monthlyMoney.isEmpty());
    const auto showRow = [](QLabel *label, QLabel *amount, const QString &text) {
        amount->setText(text);
        label->setVisible(!text.isEmpty());
        amount->setVisible(!text.isEmpty());
    };
    showRow(planMoneyLabel_, planMoney_, screen.monthlyMoney);
    showRow(planBillsLabel_, planBills_, screen.fixedBills);
}

void BudgetsPage::fillSubscriptions() {
    const SubscriptionsScreen screen = controller_.subscriptionsScreen(QDate::currentDate());
    const bool hasRows = !screen.rows.isEmpty();
    subscriptionsTotal_->setText(QStringLiteral("%1 · %2").arg(screen.monthlyTotal, screen.yearlyTotal));
    subscriptionsTotal_->setVisible(hasRows);
    clearRows(subscriptionRows_);
    int shownRow = 0;
    for (const SubscriptionRow &row : screen.rows) {
        auto *button = new BudgetCard;
        button->setObjectName(QStringLiteral("subscriptionRow"));
        // Drawn like a list row, as the Categories rows are.
        button->setProperty("pageBack", true);
        button->setProperty("recentExpenseRow", true);
        button->setFocusPolicy(Qt::StrongFocus);
        button->setCursor(Qt::PointingHandCursor);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
        button->setAccessibleName(QStringLiteral("%1, %2, %3").arg(row.name, row.amount, row.nextCharge));
        button->setAccessibleDescription(QStringLiteral("Edit subscription."));
        auto *line = new QHBoxLayout(button);
        line->setContentsMargins(2, 10, 2, 10);
        line->setSpacing(10);
        auto *text = new QVBoxLayout;
        text->setSpacing(2);
        text->addWidget(makeRowLabel(row.name, 13, true, false));
        text->addWidget(makeRowLabel(QStringLiteral("%1 · %2").arg(row.category, row.nextCharge), 11,
                                     false, true));
        line->addLayout(text, 1);
        auto *amount = makeRowLabel(row.amount, 13, true, false);
        amount->setWordWrap(false);
        amount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        line->addWidget(amount);
        for (auto *child : button->findChildren<QWidget *>())
            child->setAttribute(Qt::WA_TransparentForMouseEvents);
        connect(button, &QPushButton::clicked, this,
                [this, button, shownRow] { actions_.openSubscription(shownRow, button); });
        subscriptionRows_->addWidget(button);
        ++shownRow;
    }
    subscriptionsEmpty_->setVisible(!hasRows);
}

void BudgetsPage::fillCategories(const BudgetMonthScreen &screen, bool dark, const QColor &track) {
    while (auto *item = rows_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (const BudgetMonthRow &row : screen.categories) {
        QPushButton *button = makeBudgetRow(row, categoryIcon(icons_, row.category), dark, track);
        connect(button, &QPushButton::clicked, this,
                [this, button, shownRow = row.shownRow] { actions_.openBudget(shownRow, button); });
        rows_->addWidget(button);
    }
    empty_->setVisible(screen.categories.isEmpty());
}

QPushButton *makeBudgetRow(const BudgetMonthRow &row, const QIcon &icon, bool dark, const QColor &track) {
    const Theme::Status status = themeStatus(row.status);
    auto *button = new BudgetCard;
    button->setObjectName(QStringLiteral("budgetCategoryRow"));
    // Drawn like a list row: no button fill, and the accent border when it has focus.
    button->setProperty("pageBack", true);
    button->setProperty("recentExpenseRow", true);
    button->setFocusPolicy(Qt::StrongFocus);
    button->setCursor(Qt::PointingHandCursor);
    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    const QString spending = QStringLiteral("%1 of %2 spent").arg(row.actual, row.budgeted);
    button->setAccessibleName(QStringLiteral("%1, %2, %3, %4")
                                  .arg(row.category, spending, row.remaining, Theme::statusWord(status)));
    button->setAccessibleDescription(row.covers.isEmpty()
                                         ? QStringLiteral("Open budget details.")
                                         : QStringLiteral("%1. Open budget details.").arg(row.covers));
    auto *content = new QVBoxLayout(button);
    content->setContentsMargins(2, 10, 2, 10);
    content->setSpacing(6);

    auto *heading = new QHBoxLayout;
    heading->setSpacing(10);
    auto *glyph = new CategoryGlyph;
    glyph->setIcon(icon);
    heading->addWidget(glyph, 0, Qt::AlignTop);
    auto *names = new QVBoxLayout;
    names->setSpacing(1);
    auto *name = makeLabel(row.category, 13, true);
    name->setTextFormat(Qt::PlainText);
    name->setWordWrap(true);
    names->addWidget(name);
    if (!row.covers.isEmpty()) {
        auto *covers = makeLabel(row.covers, 11, false, true);
        covers->setTextFormat(Qt::PlainText);
        covers->setWordWrap(true);
        names->addWidget(covers);
    }
    heading->addLayout(names, 1);
    heading->addWidget(Theme::statusBadge(status), 0, Qt::AlignTop);
    content->addLayout(heading);

    auto *bar = new BulletBar;
    bar->setFixedHeight(12);
    bar->setValues(row.spentFraction, row.paceFraction);
    bar->setColors(Theme::statusColor(status, dark), track,
                   QApplication::palette().color(QPalette::WindowText));
    content->addWidget(bar);

    auto *amounts = new QHBoxLayout;
    auto *caption = makeLabel(spending, 12, false, true);
    caption->setTextFormat(Qt::PlainText);
    caption->setWordWrap(true);
    amounts->addWidget(caption, 1);
    auto *remaining = makeLabel(row.remaining, 12, true);
    remaining->setTextFormat(Qt::PlainText);
    remaining->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    remaining->setProperty("negative", row.status == BudgetStatus::Over);
    amounts->addWidget(remaining);
    content->addLayout(amounts);

    for (auto *child : button->findChildren<QWidget *>())
        child->setAttribute(Qt::WA_TransparentForMouseEvents);
    return button;
}

QWidget *BudgetView::makeBudgetEditor() {
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("budgetEditor"));
    auto *layout = makePageLayout(page);
    auto *cancel = makeButton(QStringLiteral("Cancel"));
    cancel->setProperty("pageBack", true);
    layout->addWidget(cancel, 0, Qt::AlignLeft);
    connect(cancel, &QPushButton::clicked, this, &BudgetView::cancelBudgetEditor);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), page);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &BudgetView::cancelBudgetEditor);
    editorTitle_ = makeLabel(QString(), 23, true);
    layout->addWidget(editorTitle_);
    auto *box = new QWidget;
    box->setProperty("pageCard", true);
    auto *fields = new QVBoxLayout(box);
    fields->setContentsMargins(16, 16, 16, 16);
    fields->setSpacing(12);
    auto *form = makeForm();
    category_ = makeCategoryPicker();
    budgetAmount_ = new QLineEdit;
    budgetAmount_->setProperty("amountField", true);
    budgetAmount_->setPlaceholderText(QStringLiteral("250.00"));
    startDate_ = makeDateEdit(QDate::currentDate());
    endDate_ = makeDateEdit(QDate::currentDate().addMonths(1));
    addField(form, QStringLiteral("Category"), category_);
    addField(form, QStringLiteral("Amount ($)"), budgetAmount_);
    addField(form, QStringLiteral("Start date"), startDate_);
    addField(form, QStringLiteral("End date"), endDate_);
    fields->addLayout(form);
    editorFeedback_ = makeLabel(QString(), 12);
    editorFeedback_->setWordWrap(true);
    fields->addWidget(editorFeedback_);
    saveBudgetAction_ = makeButton(QString(), true);
    fields->addWidget(saveBudgetAction_);
    connect(saveBudgetAction_, &QPushButton::clicked, this, &BudgetView::saveBudget);
    layout->addWidget(box);
    layout->addStretch();
    return page;
}

void BudgetView::openBudgetEditor(int row) {
    const auto form = controller_.budgetForm(row);
    if (row >= 0 && !form) return;
    editingRow_ = row;
    // Some older files have a category outside the current picker.
    const int previous = category_->findData(true);
    if (previous >= 0) category_->removeItem(previous);
    if (form && category_->findText(form->category) < 0)
        category_->addItem(form->category, true);
    category_->setCurrentIndex(form ? category_->findText(form->category) : 0);
    budgetAmount_->setText(form ? form->amount : QString());
    const QDate today = QDate::currentDate();
    startDate_->setDate(form ? form->startDate : today);
    endDate_->setDate(form ? form->endDate : today.addMonths(1));
    editorTitle_->setText(form ? QStringLiteral("Edit budget") : QStringLiteral("Add budget"));
    saveBudgetAction_->setText(form ? QStringLiteral("Save changes") : QStringLiteral("Add budget"));
    setInlineMessage(editorFeedback_, {}, false);
    pages_->showPage(budgetEditorPage_);
    budgetAmount_->setFocus();
    budgetAmount_->selectAll();
}

void BudgetView::cancelBudgetEditor() {
    if (editingRow_ >= 0) {
        pages_->showPage(budgetOverviewPage_);
        editBudgetAction_->setFocus();
    } else {
        pages_->showPage(mainPage_);
        newBudgetAction_->setFocus();
    }
    editingRow_ = -1;
}

void BudgetView::saveBudget() {
    // A saved decision shows the screen, which closes the editor as a normal save does.
    expectDecision(budgetAmount_);
    if (editingRow_ < 0)
        controller_.createBudget(category_->currentText(), budgetAmount_->text(),
                                 startDate_->date(), endDate_->date());
    else
        controller_.updateBudget(editingRow_, category_->currentText(), budgetAmount_->text(),
                                 startDate_->date(), endDate_->date());
}

void BudgetView::askIncomeSetup() {
    // Queued: loadSaved runs before the window is shown, and the sheet needs its size.
    QMetaObject::invokeMethod(this, [this] { monthSetup_->open(this, true); }, Qt::QueuedConnection);
}

void BudgetView::askBudgetConflict(const QString &message) {
    // Queued so the controller's createBudget has returned before the box's event loop starts.
    QMetaObject::invokeMethod(this, [this, message] { showBudgetConflict(message); },
                              Qt::QueuedConnection);
}

void BudgetView::showBudgetConflict(const QString &message) {
    AskSheet sheet(this, QStringLiteral("Budget already exists"), message);
    sheet.setAnimated(sheetsAnimate(*this));
    QPushButton *update = sheet.addChoice(QStringLiteral("Update existing budget"),
                                          AskSheet::Role::Primary);
    QPushButton *another = sheet.addChoice(QStringLiteral("Choose another category"),
                                           AskSheet::Role::Plain);
    sheet.addChoice(QStringLiteral("Cancel"), AskSheet::Role::Cancel);
    sheet.setDefaultChoice(update);

    // Closing the sheet without a choice counts as Cancel.
    const QPushButton *clicked = sheet.ask();
    if (clicked == update) {
        controller_.resolveBudgetConflict(ConflictChoice::UpdateExisting);
    } else if (clicked == another) {
        controller_.resolveBudgetConflict(ConflictChoice::ChooseAnotherCategory);
        category_->setFocus();
    } else {
        controller_.resolveBudgetConflict(ConflictChoice::Cancel);
    }
}
