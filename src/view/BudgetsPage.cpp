// Budgets: the month page, a budget's overview and editor, and the first-run month setup.
#include "BudgetView.h"

#include "BudgetPageStack.h"
#include "BudgetsPage.h"
#include "Charts.h"
#include "MonthSetupSheet.h"
#include "SpendingWidgets.h"
#include "SubscriptionSheet.h"
#include "Theme.h"
#include "TransactionsPage.h"

#include <QSignalBlocker>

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

QWidget *BudgetView::makeBudgetsPage() {
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("budgetsScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // Fade only the visible list. Cards stay clickable and keep their scroll position.
    auto *opacity = new QGraphicsOpacityEffect(scroll);
    opacity->setEnabled(false);
    scroll->viewport()->setGraphicsEffect(opacity);
    auto *entrance = new QPropertyAnimation(opacity, "opacity", scroll);
    entrance->setDuration(kBudgetEntranceDuration);
    entrance->setStartValue(0.15);
    entrance->setEndValue(1.0);
    entrance->setEasingCurve(QEasingCurve::OutQuad);
    connect(entrance, &QAbstractAnimation::stateChanged, opacity,
            [opacity](QAbstractAnimation::State state) {
                opacity->setEnabled(state == QAbstractAnimation::Running);
            });
    connect(tabs_, &QTabWidget::currentChanged, scroll, [this, scroll, entrance](int tab) {
        entrance->stop();
        if (tabs_->widget(tab) == scroll && scroll->isVisible() &&
            navigationSettings().value(kAnimateTabChanges, true).toBool() &&
            allowsNavigationAnimation(*scroll))
            entrance->start();
    });
    budgetsPage_ = new BudgetsPage(
        controller_,
        {[this](int row, QPushButton *source) { openBudgetOverview(row, source, true); },
         [this] { openBudgetEditor(-1); },
         [this](QWidget *source, const QDate &month) {
             monthSetup_->open(source, false, nullptr, month);
         },
         [this](int row, QWidget *source) { subscriptionSheet_->openEdit(source, row); },
         [this](QWidget *source) { subscriptionSheet_->openAdd(source); }});
    scroll->setWidget(budgetsPage_);
    return scroll;
}

BudgetsPage::BudgetsPage(BudgetController &controller, BudgetsPageActions actions)
    : controller_(controller), actions_(std::move(actions)) {
    setObjectName(QStringLiteral("budgetsPage"));
    const QDate today = QDate::currentDate();
    month_ = QDate(today.year(), today.month(), 1);
    currentMonth_ = month_;
    icons_ = makeCategoryPicker();
    icons_->setParent(this);
    icons_->hide();
    auto *layout = makePageLayout(this);
    layout->setSpacing(12);

    // ‹ December 2026 ›
    auto *monthRow = new QHBoxLayout;
    const auto stepButton = [this, monthRow](const QString &text, const QString &name,
                                             const QString &objectName, int moves) {
        auto *button = new QPushButton(text);
        button->setObjectName(objectName);
        button->setProperty("weekButton", true);
        button->setAccessibleName(name);
        button->setToolTip(name);
        button->setFixedSize(36, 32);
        monthRow->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, moves] { moveMonth(moves); });
    };
    stepButton(QStringLiteral("‹"), QStringLiteral("Earlier month"),
               QStringLiteral("budgetMonthEarlier"), -1);
    title_ = makeLabel(QString(), 17, true);
    title_->setObjectName(QStringLiteral("budgetMonthTitle"));
    title_->setTextFormat(Qt::PlainText);
    title_->setAlignment(Qt::AlignCenter);
    title_->setWordWrap(true);
    monthRow->addWidget(title_, 1);
    stepButton(QStringLiteral("›"), QStringLiteral("Later month"), QStringLiteral("budgetMonthLater"),
               1);
    layout->addLayout(monthRow);
    // A sideways drag anywhere on the page moves the month like the arrows.
    auto *swipe = new PeriodSwipe(this);
    connect(swipe, &PeriodSwipe::swiped, this, [this](int moves) { moveMonth(moves); });

    layout->addWidget(makeSummaryCard());
    layout->addWidget(makeCategoriesCard());
    auto *add = makeButton(QStringLiteral("Add budget"), true);
    add->setObjectName(QStringLiteral("budgetAddBottom"));
    add->setAccessibleName(QStringLiteral("Add a budget"));
    add->setMinimumHeight(44);
    connect(add, &QPushButton::clicked, this, [this] { actions_.addBudget(); });
    layout->addWidget(add);
    layout->addWidget(makePlanCard());
    layout->addWidget(makeSubscriptionsCard());
    layout->addStretch();
}

void BudgetsPage::moveMonth(int moves) {
    month_ = month_.addMonths(moves);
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

QWidget *BudgetsPage::makeSummaryCard() {
    auto *card = new QWidget;
    auto *layout = makeCardLayout(card, QStringLiteral("budgetSummaryCard"));
    auto *pickerRow = new QHBoxLayout;
    const auto stepButton = [this](const QString &glyph, const QString &name,
                                   const QString &objectName, int offset) {
        auto *button = new QPushButton(glyph);
        button->setObjectName(objectName);
        button->setProperty("weekButton", true);
        button->setAccessibleName(name);
        button->setToolTip(name);
        button->setFixedSize(36, 32);
        connect(button, &QPushButton::clicked, this, [this, offset] {
            chartPicker_->setCurrentIndex(chartPicker_->currentIndex() + offset);
        });
        return button;
    };
    chartPrevious_ = stepButton(QStringLiteral("‹"), QStringLiteral("Previous budget"),
                                QStringLiteral("budgetChartPrevious"), -1);
    pickerRow->addWidget(chartPrevious_);
    chartPicker_ = new QComboBox;
    chartPicker_->setObjectName(QStringLiteral("budgetChartPicker"));
    chartPicker_->setAccessibleName(QStringLiteral("Budget shown in the chart"));
    chartPicker_->setMinimumHeight(32);
    chartPicker_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    connect(chartPicker_, &QComboBox::currentIndexChanged, this, &BudgetsPage::fillSummary);
    pickerRow->addWidget(chartPicker_, 1);
    chartNext_ = stepButton(QStringLiteral("›"), QStringLiteral("Next budget"),
                            QStringLiteral("budgetChartNext"), 1);
    pickerRow->addWidget(chartNext_);
    layout->addLayout(pickerRow);

    ring_ = new RingChart;
    ring_->setObjectName(QStringLiteral("budgetSummaryRing"));
    ring_->setFixedSize(176, 176);
    layout->addWidget(ring_, 0, Qt::AlignHCenter);
    leftOf_ = makeLabel(QString(), 12, false, true);
    leftOf_->setTextFormat(Qt::PlainText);
    leftOf_->setAlignment(Qt::AlignCenter);
    layout->addWidget(leftOf_);
    pace_ = makeLabel(QString(), 12);
    pace_->setObjectName(QStringLiteral("budgetPaceLine"));
    pace_->setTextFormat(Qt::PlainText);
    pace_->setAlignment(Qt::AlignCenter);
    pace_->setWordWrap(true);
    layout->addWidget(pace_);
    layout->addSpacing(4);

    auto *grid = makeAmountGrid();
    addAmountRow(grid, 0, QStringLiteral("Budgeted"), nullptr, &budgeted_);
    addAmountRow(grid, 1, QStringLiteral("Spent"), nullptr, &spent_);
    addAmountRow(grid, 2, QStringLiteral("Left to budget"), &leftToBudgetLabel_, &leftToBudget_);
    leftToBudget_->setObjectName(QStringLiteral("budgetLeftToBudget"));
    // The badge is rebuilt with each status, so it sits in a slot of its own.
    statusSlot_ = new QHBoxLayout;
    statusSlot_->setContentsMargins(0, 0, 0, 0);
    grid->addLayout(statusSlot_, 1, 1, Qt::AlignLeft | Qt::AlignVCenter);
    layout->addLayout(grid);
    leftToBudgetLine_ = makeLabel(QString(), 12, true);
    leftToBudgetLine_->setObjectName(QStringLiteral("budgetLeftToBudgetLine"));
    leftToBudgetLine_->setTextFormat(Qt::PlainText);
    leftToBudgetLine_->setWordWrap(true);
    // Shown only when the month is over its money, so it is always red.
    leftToBudgetLine_->setProperty("negative", true);
    layout->addWidget(leftToBudgetLine_);
    return card;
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
    layout->addWidget(makeLabel(QStringLiteral("Budgets"), 17, true));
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
    // A student left on this month moves on with the calendar; one who chose another stays.
    const QDate today = QDate::currentDate();
    const QDate thisMonth(today.year(), today.month(), 1);
    if (month_ == currentMonth_) month_ = thisMonth;
    currentMonth_ = thisMonth;
    const bool sameMonth = month_.year() == monthScreen_.year && month_.month() == monthScreen_.month;
    const QVariant chartSelection = sameMonth ? chartPicker_->currentData() : QVariant();
    monthScreen_ = controller_.budgetMonthScreen(month_.year(), month_.month());
    title_->setText(monthScreen_.title);
    updateChartPicker(chartSelection);
    fillSummary();
    fillPlan(monthScreen_);
    fillSubscriptions();
    const bool dark = appearanceIsDark();
    fillCategories(monthScreen_, dark, Theme::gridColor(dark));
}

void BudgetsPage::updateChartPicker(const QVariant &selection) {
    const QSignalBlocker blocker(chartPicker_);
    chartPicker_->clear();
    chartPicker_->addItem(QStringLiteral("All budgets"));
    for (const BudgetMonthRow &budget : monthScreen_.categories) {
        const QString label = budget.covers.isEmpty() ? budget.category
            : QStringLiteral("%1 · %2").arg(budget.category, budget.covers);
        chartPicker_->addItem(label, QVariantList{budget.category, budget.covers});
    }
    // Category and dates survive a refresh even if an earlier row was removed.
    chartPicker_->setCurrentIndex(qMax(0, chartPicker_->findData(selection)));
    chartPicker_->setEnabled(chartPicker_->count() > 1);
}

void BudgetsPage::fillSummary() {
    const int chartIndex = chartPicker_->currentIndex();
    chartPrevious_->setEnabled(chartIndex > 0);
    chartNext_->setEnabled(chartIndex + 1 < chartPicker_->count());
    chartPicker_->setToolTip(chartPicker_->currentText());

    const BudgetMonthScreen &screen = monthScreen_;
    const BudgetMonthRow *budget = chartIndex > 0 ? &screen.categories.at(chartIndex - 1) : nullptr;
    const Theme::Status status = themeStatus(budget ? budget->status : screen.status);
    const QString &budgeted = budget ? budget->budgeted : screen.budgeted;
    const QString &spent = budget ? budget->actual : screen.spent;
    const double fraction = budget ? (budget->status == BudgetStatus::Over ? 1.0 : budget->spentFraction)
                                   : screen.spentFraction;
    const QString centerLabel = budget
        ? (budget->status == BudgetStatus::Over ? QStringLiteral("Over budget") : QStringLiteral("Left to spend"))
        : screen.leftToSpendLabel;
    ring_->setAccessibleName(budget ? QStringLiteral("%1 budget progress").arg(budget->category)
                                    : QStringLiteral("Monthly budget progress"));
    ring_->setSlices({{fraction, QStringLiteral("Spent"), spent}}, 1.0);
    ring_->setCenter(centerLabel, budget ? budget->balanceAmount : screen.leftToSpend);
    const bool dark = appearanceIsDark();
    ring_->setColors({Theme::statusColor(status, dark)}, Theme::gridColor(dark), Theme::mutedColor(dark));
    leftOf_->setText(budget ? QStringLiteral("of %1 budgeted").arg(budgeted) : screen.leftOf);
    pace_->setText(budget ? budget->paceLine : screen.paceLine);
    budgeted_->setText(budgeted);
    spent_->setText(spent);

    const bool showLeftToBudget = !budget && !screen.leftToBudget.isEmpty();
    leftToBudgetLabel_->setVisible(showLeftToBudget);
    leftToBudget_->setVisible(showLeftToBudget);
    leftToBudget_->setText(screen.leftToBudget);
    setNegative(leftToBudget_, screen.leftToBudgetNegative);
    // Only the combined chart shows the remaining unassigned monthly money.
    leftToBudgetLine_->setText(screen.leftToBudgetNegative ? screen.leftToBudgetLine : QString());
    leftToBudgetLine_->setVisible(showLeftToBudget && screen.leftToBudgetNegative &&
                                  !screen.leftToBudgetLine.isEmpty());
    while (auto *item = statusSlot_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    statusSlot_->addWidget(Theme::statusBadge(status));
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
