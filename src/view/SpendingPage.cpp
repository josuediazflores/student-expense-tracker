// Spending: income and spend over a week, month, quarter, or year, and where the money went.
#include "BudgetView.h"

#include "BudgetsPage.h"
#include "MonthSetupSheet.h"
#include "SpendingPage.h"
#include "SpendingWidgets.h"
#include "Theme.h"

#include <QButtonGroup>
#include <QPainter>
#include <QSignalBlocker>

namespace {
constexpr int kRingParts = 5;
constexpr int kAllExpenses = 0;
constexpr int kAllBudgets = 1;
constexpr int kFirstBudget = 2;

// The picker's indices match SpendingCompare.
const QStringList kCompareNames{QStringLiteral("Selected dates"), QStringLiteral("Average"),
                                QStringLiteral("vs. average"), QStringLiteral("vs. last period")};
}  // namespace

QColor spendingCategoryColor(const SpendingSlice &slice, bool dark) {
    return Theme::categoryColor(slice.isBills ? QStringLiteral("Bills") : slice.category, dark);
}

BarChartData spendingBarData(const SpendingScreen &screen) {
    BarChartData data;
    data.seriesNames = screen.hasIncome ? QStringList{QStringLiteral("Monthly money"), QStringLiteral("Expenses")}
                                        : QStringList{QStringLiteral("Expenses")};
    data.topTick = screen.topTick;
    data.middleTick = screen.middleTick;
    for (const SpendingBar &bar : screen.bars) {
        BarGroup group{bar.label, {}};
        if (screen.hasIncome) group.values.append({bar.incomeFraction, bar.income});
        group.values.append({bar.spendFraction, bar.spend});
        data.groups.append(group);
    }
    return data;
}

namespace {
// The first and last day of one bar, stepped as buildSpendingReport steps a period: the
// days of a week, the weeks of a month cut at its ends, or the months of a quarter or year.
// The screen names its bars but not their dates, and the controller's period shifts give
// the same week and month starts the report uses.
std::pair<QDate, QDate> spendingBarRange(const BudgetController &controller, SpendingPeriod period,
                                         const QDate &start, const QDate &end, int bar) {
    QDate from = start;
    for (int i = 0;; ++i) {
        QDate to = from;
        if (period == SpendingPeriod::Month)
            to = qMin(controller.shiftSpendingPeriod(SpendingPeriod::Week, from, 1).addDays(-1), end);
        else if (period != SpendingPeriod::Week)
            to = controller.shiftSpendingPeriod(SpendingPeriod::Month, from, 1).addDays(-1);
        if (i == bar || to >= end) return {from, to};
        from = to.addDays(1);
    }
}
}  // namespace

RingParts spendingRingParts(const QVector<SpendingSlice> &slices, bool dark) {
    RingParts parts;
    const bool fold = slices.size() > kRingParts;
    const int shown = fold ? kRingParts - 1 : int(slices.size());
    for (int i = 0; i < shown; ++i) {
        const SpendingSlice &slice = slices.at(i);
        parts.slices.append({slice.value, slice.category, slice.amount});
        parts.colors.append(spendingCategoryColor(slice, dark));
    }
    if (fold) {
        double rest = 0;
        for (int i = shown; i < slices.size(); ++i) rest += slices.at(i).value;
        parts.slices.append({rest, QStringLiteral("Everything else"),
                             QStringLiteral("%1 categories").arg(slices.size() - shown)});
        parts.colors.append(QColor(dark ? "#77777f" : "#9a9aa3"));
    }
    return parts;
}

QWidget *BudgetView::makeSpendingPage() {
    auto *scroll = new QScrollArea;
    spendingScroll_ = scroll;
    scroll->setObjectName(QStringLiteral("spendingScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("spendingPage"));
    auto *layout = makePageLayout(page);
    layout->setSizeConstraint(QLayout::SetMinimumSize);
    spendingAnchor_ = QDate::currentDate();
    // Changing the period, compare or bills starts the breakdown with its bars collapsed.
    const auto showFreshView = [this] {
        spendingBars_->setExpanded(false);
        refreshSpending();
    };

    // Week · Month · Quarter · Year.
    auto *segments = new QWidget;
    segments->setObjectName(QStringLiteral("periodSegments"));
    auto *segmentRow = new QHBoxLayout(segments);
    segmentRow->setContentsMargins(3, 3, 3, 3);
    segmentRow->setSpacing(2);
    auto *group = new QButtonGroup(segments);
    spendingPeriods_ = group;
    const QStringList names{QStringLiteral("Week"), QStringLiteral("Month"), QStringLiteral("Quarter"),
                            QStringLiteral("Year")};
    for (int i = 0; i < names.size(); ++i) {
        auto *button = new QPushButton(names.at(i));
        button->setProperty("periodSegment", true);
        button->setCheckable(true);
        button->setChecked(SpendingPeriod(i) == spendingPeriod_);
        button->setAccessibleName(QStringLiteral("Show by %1").arg(names.at(i).toLower()));
        group->addButton(button, i);
        segmentRow->addWidget(button, 1);
    }
    connect(group, &QButtonGroup::idClicked, this, [this, showFreshView](int id) {
        spendingPeriod_ = SpendingPeriod(id);
        spendingSelected_ = -1;
        showFreshView();
    });
    layout->addWidget(segments);

    // The chart divides expenses across the days, weeks or months in the period.
    auto *chartCard = new QWidget;
    chartCard->setProperty("pageCard", true);
    auto *chartLayout = new QVBoxLayout(chartCard);
    chartLayout->setContentsMargins(16, 12, 16, 14);
    chartLayout->setSpacing(8);
    auto *periodRow = new QHBoxLayout;
    // One move of the period, shared by the arrows and the swipe.
    const auto movePeriod = [this, showFreshView](int moves) {
        spendingAnchor_ = controller_.shiftSpendingPeriod(spendingPeriod_, spendingAnchor_, moves);
        spendingSelected_ = -1;
        showFreshView();
    };
    const auto stepButton = [this, periodRow, movePeriod](const QString &text, const QString &name, int moves) {
        auto *button = new QPushButton(text);
        button->setProperty("weekButton", true);
        button->setAccessibleName(name);
        button->setToolTip(name);
        button->setFixedSize(30, 28);
        periodRow->addWidget(button);
        connect(button, &QPushButton::clicked, this, [movePeriod, moves] { movePeriod(moves); });
        return button;
    };
    spendingEarlier_ = stepButton(QStringLiteral("‹"), QStringLiteral("Earlier period"), -1);
    spendingTitle_ = makeLabel({}, 17, true);
    spendingTitle_->setAlignment(Qt::AlignCenter);
    periodRow->addWidget(spendingTitle_, 1);
    spendingLater_ = stepButton(QStringLiteral("›"), QStringLiteral("Later period"), 1);
    chartLayout->addLayout(periodRow);
    spendingChartPicker_ = new QComboBox;
    spendingChartPicker_->setObjectName(QStringLiteral("spendingChartPicker"));
    spendingChartPicker_->setAccessibleName(tr("Budget chart view"));
    spendingChartPicker_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    spendingChartPicker_->setMinimumContentsLength(12);
    spendingChartPicker_->setMaximumWidth(400);
    spendingChartPicker_->setMinimumHeight(30);
    spendingChartPicker_->addItems({tr("All expenses"), tr("All budgets")});
    auto *pickerRow = new QHBoxLayout;
    pickerRow->addStretch(1);
    pickerRow->addWidget(spendingChartPicker_, 6);
    pickerRow->addStretch(1);
    chartLayout->addLayout(pickerRow);
    connect(spendingChartPicker_, &QComboBox::currentIndexChanged, this, [this] {
        if (spendingChartPicker_->currentIndex() == kAllBudgets && spendingPeriod_ == SpendingPeriod::Week)
            spendingPeriod_ = SpendingPeriod::Month;
        spendingSelected_ = -1;
        refreshSpending();
    });
    spendingChart_ = new RingChart;
    spendingChart_->setObjectName(QStringLiteral("spendingPeriodRing"));
    spendingChart_->setAccessibleName(tr("Expenses by period"));
    spendingChart_->setWideBand(true);
    spendingChart_->setFixedHeight(208);
    chartLayout->addWidget(spendingChart_);
    connect(spendingChart_, &RingChart::selectionChanged, this, [this](int index) {
        if (spendingSelected_ == index) return;
        spendingSelected_ = index;
        refreshSpending();
    });

    auto *key = new QGridLayout;
    key->setHorizontalSpacing(12);
    key->setVerticalSpacing(2);
    for (int i = 0; i < 12; ++i) {
        auto *button = new QPushButton;
        button->setProperty("periodKey", true);
        button->setCheckable(true);
        button->setMinimumHeight(28);
        key->addWidget(button, i / 2, i % 2);
        spendingPeriodKeys_.append(button);
        connect(button, &QPushButton::clicked, this, [this, i] {
            spendingChart_->setSelectedSlice(i == spendingSelected_ ? -1 : i);
        });
    }
    key->setColumnStretch(0, 1);
    key->setColumnStretch(1, 1);
    chartLayout->addLayout(key);
    spendingCategoryKey_ = new ChartKey;
    spendingCategoryKey_->setObjectName(QStringLiteral("spendingCategoryKey"));
    spendingCategoryKey_->hide();
    chartLayout->addWidget(spendingCategoryKey_);
    budgetChartSummary_ = makeBudgetChartSummary();
    chartLayout->addWidget(budgetChartSummary_);
    layout->addWidget(chartCard);
    // A drag anywhere on the card moves the period like the arrows; there is no later
    // period to move to once the arrow is disabled.
    auto *swipe = new PeriodSwipe(chartCard);
    connect(swipe, &PeriodSwipe::swiped, this, [this, movePeriod](int moves) {
        if (moves > 0 && !spendingLater_->isEnabled()) return;
        movePeriod(moves);
    });

    // Totals for the selected period.
    auto *totalsCard = new QWidget;
    totalsCard->setProperty("pageCard", true);
    auto *totals = new QGridLayout(totalsCard);
    totals->setContentsMargins(16, 12, 16, 12);
    totals->setHorizontalSpacing(12);
    totals->setVerticalSpacing(10);
    totals->setColumnStretch(0, 1);
    spendingTotalsTitle_ = makeLabel({}, 12, false, true);
    totals->addWidget(spendingTotalsTitle_, 0, 0, 1, 2);
    const auto totalRow = [totals](int row, const QString &name, const QString &valueName, QLabel **label,
                                   QLabel **amount) {
        *label = makeLabel(name, 13);
        *amount = makeLabel({}, 13, true);
        (*amount)->setObjectName(valueName);
        totals->addWidget(*label, row, 0);
        totals->addWidget(*amount, row, 1, Qt::AlignRight);
    };
    totalRow(1, QStringLiteral("Monthly money"), QStringLiteral("spendingMoney"), &spendingIncomeLabel_,
             &spendingIncome_);
    totalRow(2, QStringLiteral("Expenses"), QStringLiteral("spendingExpenses"), &spendingSpendLabel_,
             &spendingSpend_);
    totalRow(3, QStringLiteral("Bills"), QStringLiteral("spendingBills"), &spendingBillsLabel_, &spendingBills_);
    totalRow(4, QStringLiteral("Total spent"), QStringLiteral("spendingTotalSpent"), &spendingTotalSpentLabel_,
             &spendingTotalSpent_);
    totalRow(5, QStringLiteral("Left"), QStringLiteral("spendingLeft"), &spendingNetLabel_, &spendingNet_);
    spendingAddIncome_ = new QPushButton(QStringLiteral("Add your monthly money"));
    spendingAddIncome_->setProperty("pageBack", true);
    spendingAddIncome_->setFlat(true);
    connect(spendingAddIncome_, &QPushButton::clicked, this, [this] {
        // A saved amount hides this button, so the focus goes to the period choice after.
        monthSetup_->open(spendingAddIncome_, false, spendingPeriods_->checkedButton());
    });
    totals->addWidget(spendingAddIncome_, 5, 1, Qt::AlignRight);
    layout->addWidget(totalsCard);

    // Breakdown: category bars, or a ring when there are few categories.
    auto *breakdownCard = new QWidget;
    breakdownCard->setProperty("pageCard", true);
    auto *breakdown = new QVBoxLayout(breakdownCard);
    breakdown->setContentsMargins(16, 12, 16, 14);
    breakdown->setSpacing(10);
    auto *breakdownHeader = new QHBoxLayout;
    breakdownHeader->addWidget(makeLabel(QStringLiteral("Breakdown"), 17, true));
    breakdownHeader->addStretch();
    spendingComparePicker_ = new QComboBox;
    spendingComparePicker_->setObjectName(QStringLiteral("spendingCompare"));
    spendingComparePicker_->setAccessibleName(QStringLiteral("Spending comparison"));
    spendingComparePicker_->setMinimumHeight(28);
    spendingComparePicker_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    spendingComparePicker_->addItems(kCompareNames);
    connect(spendingComparePicker_, &QComboBox::activated, this, [this, showFreshView](int index) {
        spendingCompare_ = SpendingCompare(index);
        showFreshView();
    });
    breakdownHeader->addWidget(spendingComparePicker_);
    breakdown->addLayout(breakdownHeader);
    auto *summary = new QVBoxLayout;
    summary->setSpacing(1);
    spendingBreakdownLabel_ = makeLabel({}, 12, false, true);
    spendingBreakdownLabel_->setWordWrap(true);
    spendingBreakdownAmount_ = makeLabel({}, 27, true);
    spendingBreakdownAmount_->setWordWrap(true);
    summary->addWidget(spendingBreakdownLabel_);
    summary->addWidget(spendingBreakdownAmount_);
    breakdown->addLayout(summary);
    spendingCompareNote_ = makeLabel(QString(), 12, false, true);
    spendingCompareNote_->setTextFormat(Qt::PlainText);
    spendingCompareNote_->setWordWrap(true);
    breakdown->addWidget(spendingCompareNote_);
    spendingCompareTotal_ = makeLabel(QString(), 13, true);
    spendingCompareTotal_->setTextFormat(Qt::PlainText);
    spendingCompareTotal_->setWordWrap(true);
    breakdown->addWidget(spendingCompareTotal_);
    spendingPeriodPurchases_ = makeButton({});
    spendingPeriodPurchases_->setObjectName(QStringLiteral("spendingPeriodPurchases"));
    spendingPeriodPurchases_->setProperty("pageBack", true);
    breakdown->addWidget(spendingPeriodPurchases_, 0, Qt::AlignLeft);
    spendingRing_ = new RingChart;
    spendingRing_->setAccessibleName(QStringLiteral("Spending by category"));
    spendingRing_->setMinimumHeight(200);
    spendingRing_->setMaximumHeight(220);
    breakdown->addWidget(spendingRing_);
    spendingBars_ = new CategoryBars;
    spendingBars_->setObjectName(QStringLiteral("spendingBars"));
    breakdown->addWidget(spendingBars_);
    // A category row opens Transactions for that category over what the breakdown shows:
    // the selected bar, or the whole period.
    const auto openPurchases = [this](const QString &category) {
        TransactionFilter filter;
        if (!category.isEmpty()) filter.categories = {category};
        filter.from = controller_.shiftSpendingPeriod(spendingPeriod_, spendingAnchor_, 0);
        filter.to = controller_.shiftSpendingPeriod(spendingPeriod_, spendingAnchor_, 1).addDays(-1);
        if (spendingSelected_ >= 0)
            std::tie(filter.from, filter.to) =
                spendingBarRange(controller_, spendingPeriod_, filter.from, filter.to, spendingSelected_);
        openTransactions(filter);
    };
    connect(spendingPeriodPurchases_, &QPushButton::clicked, this, [openPurchases] { openPurchases({}); });
    connect(spendingBars_, &CategoryBars::rowActivated, this, [this, openPurchases](int index) {
        const SpendingScreen screen = controller_.spendingScreen(
            spendingPeriod_, spendingAnchor_, spendingSelected_, spendingIncludeBills_->isChecked(),
            spendingCompare_);
        if (index >= 0 && index < screen.slices.size() && !screen.slices.at(index).isBills)
            openPurchases(screen.slices.at(index).category);
    });
    spendingEmpty_ = makeLabel(QString(), 12, false, true);
    spendingEmpty_->setWordWrap(true);
    breakdown->addWidget(spendingEmpty_);
    auto *options = new QHBoxLayout;
    spendingRingToggle_ = new QPushButton;
    spendingRingToggle_->setObjectName(QStringLiteral("spendingRingToggle"));
    spendingRingToggle_->setProperty("pageBack", true);
    spendingRingToggle_->setIcon(QIcon::fromTheme(QStringLiteral("chart.pie")));
    spendingRingToggle_->setCheckable(true);
    connect(spendingRingToggle_, &QPushButton::toggled, this, [this] { refreshSpending(); });
    options->addWidget(spendingRingToggle_, 0, Qt::AlignLeft);
    options->addStretch();
    spendingIncludeBills_ = new QPushButton(QStringLiteral("Leave out bills"));
    spendingIncludeBills_->setObjectName(QStringLiteral("spendingIncludeBills"));
    spendingIncludeBills_->setProperty("pageBack", true);
    spendingIncludeBills_->setAccessibleName(QStringLiteral("Leave out bills"));
    spendingIncludeBills_->setCheckable(true);
    spendingIncludeBills_->setChecked(true);
    // The text names the action the next click does, and the accessible name repeats it (label in name).
    connect(spendingIncludeBills_, &QPushButton::toggled, this, [this, showFreshView](bool included) {
        const QString action = included ? QStringLiteral("Leave out bills") : QStringLiteral("Include bills");
        spendingIncludeBills_->setText(action);
        spendingIncludeBills_->setAccessibleName(action);
        showFreshView();
    });
    options->addWidget(spendingIncludeBills_);
    breakdown->addLayout(options);
    layout->addWidget(breakdownCard);
    budgetsPage_ = makeBudgetsSection();
    layout->addWidget(budgetsPage_);
    layout->addStretch(1);
    scroll->setWidget(page);
    return scroll;
}

void BudgetView::openBudgets() {
    tabs_->setCurrentIndex(spendingTab_);
    spendingScroll_->widget()->layout()->activate();
    budgetsPage_->setFocus();
    spendingScroll_->verticalScrollBar()->setValue(budgetsPage_->y());
}

void BudgetView::scrollToSpending() {
    spendingPeriods_->checkedButton()->setFocus();
    spendingScroll_->verticalScrollBar()->setValue(0);
}

void BudgetView::openSpendingFromHome(SpendingPeriod period, const QDate &anchor, int selected) {
    const QSignalBlocker blocker(spendingChartPicker_);
    spendingChartPicker_->setCurrentIndex(kAllExpenses);
    spendingPeriod_ = period;
    spendingAnchor_ = anchor;
    spendingSelected_ = selected;
    refreshSpending();
    tabs_->setCurrentIndex(spendingTab_);
    scrollToSpending();
}

void BudgetView::updateSpendingChartPicker(const QVector<SpendingChartBudget> &budgets) {
    const auto key = [](const SpendingChartBudget &budget) {
        return QVariantList{budget.category.toCaseFolded(),
                            budget.grouped ? QDate() : budget.startDate,
                            budget.grouped ? QDate() : budget.endDate};
    };
    if (spendingChartPicker_->count() == kFirstBudget + budgets.size()) {
        bool sameChoices = true;
        for (int i = 0; i < budgets.size(); ++i) {
            if (spendingChartPicker_->itemData(kFirstBudget + i) != QVariant(key(budgets.at(i)))) {
                sameChoices = false;
                break;
            }
        }
        if (sameChoices) return;
    }

    const int previous = spendingChartPicker_->currentIndex();
    const QVariant selectedBudget = spendingChartPicker_->currentData();
    const QSignalBlocker blocker(spendingChartPicker_);
    while (spendingChartPicker_->count() > kFirstBudget) spendingChartPicker_->removeItem(kFirstBudget);
    for (const SpendingChartBudget &budget : budgets)
        spendingChartPicker_->addItem(budget.label, key(budget));
    // Keep the chosen category and dates across edits or when it still covers the new period.
    const int fallback = spendingPeriod_ == SpendingPeriod::Week ? kAllExpenses : kAllBudgets;
    int matching = spendingChartPicker_->findData(selectedBudget);
    if (previous >= kFirstBudget && matching < kFirstBudget) {
        const auto category = selectedBudget.toList().value(0);
        for (int index = 0; index < budgets.size(); ++index) {
            if (key(budgets.at(index)).first() != category) continue;
            if (matching >= kFirstBudget) {
                matching = -1;
                break;
            }
            matching = kFirstBudget + index;
        }
    }
    spendingChartPicker_->setCurrentIndex(previous < kFirstBudget ? previous
        : matching >= kFirstBudget ? matching : fallback);
}

void BudgetView::refreshSpending() {
    if (!spendingChart_) return;
    const SpendingScreen screen = controller_.spendingScreen(
        spendingPeriod_, spendingAnchor_, spendingSelected_, spendingIncludeBills_->isChecked(),
        spendingCompare_);
    spendingSelected_ = screen.selected;
    const auto budgets = controller_.spendingChartBudgets(spendingPeriod_, spendingAnchor_);
    updateSpendingChartPicker(budgets);
    const int source = spendingChartPicker_->currentIndex();
    const bool allBudgets = source == kAllBudgets;
    const bool grouped = spansMultipleBudgetMonths(spendingPeriod_);
    spendingPeriods_->button(int(SpendingPeriod::Week))->setEnabled(!allBudgets);
    const SpendingChartBudget *selectedBudget = source >= kFirstBudget
        ? &budgets.at(source - kFirstBudget) : nullptr;
    std::optional<BudgetSpendingChart> budgetChart;
    if (selectedBudget)
        budgetChart = controller_.budgetSpendingChart(spendingPeriod_, spendingAnchor_, screen.selected,
                                                     *selectedBudget);
    spendingChartPicker_->setToolTip(spendingChartPicker_->currentText());
    if (auto *segment = spendingPeriods_->button(int(spendingPeriod_))) segment->setChecked(true);
    const bool dark = appearanceIsDark();
    const QColor grid(dark ? "#414148" : "#dcdce3");
    const QColor muted(dark ? "#b5b5bf" : "#60606b");

    spendingTitle_->setText(source == kAllExpenses ? screen.selectionTitle : screen.title);
    const QDate next = controller_.shiftSpendingPeriod(spendingPeriod_, spendingAnchor_, 1);
    spendingLater_->setEnabled(next <= QDate::currentDate());
    if (budgetChart) refreshSpendingTimeline(screen, *budgetChart, grid, muted);
    else if (!allBudgets) refreshExpenseCategoryRing(screen, dark, grid, muted);

    if (grouped) {
        const auto period = controller_.groupedBudgetChart(spendingPeriod_, spendingAnchor_);
        if (allBudgets) refreshGroupedBudgetAllocationRing(period, dark, grid, muted);
        refreshGroupedBudgetChartSummary(period, selectedBudget, screen.title, allBudgets);
    } else {
        const QDate progressDate = selectedBudget ? selectedBudget->startDate : spendingAnchor_;
        const auto month = controller_.budgetMonthScreen(progressDate.year(), progressDate.month(),
            allBudgets ? BudgetSpendScope::BudgetedExpenses : BudgetSpendScope::AllExpenses);
        if (allBudgets) refreshBudgetAllocationRing(month, dark, grid, muted);
        refreshBudgetChartSummary(month, selectedBudget, allBudgets);
    }
    budgetsPage_->setMonth(spendingAnchor_);

    spendingTotalsTitle_->setText(screen.selectionTitle);
    spendingIncomeLabel_->setVisible(screen.hasIncome);
    spendingIncome_->setVisible(screen.hasIncome);
    QString moneyLabel = tr("Monthly money");
    if (screen.selected < 0) {
        if (spendingPeriod_ == SpendingPeriod::Year) moneyLabel = tr("Yearly money");
        else if (spendingPeriod_ == SpendingPeriod::Quarter) moneyLabel = tr("Quarterly money");
    }
    spendingIncomeLabel_->setText(moneyLabel);
    spendingIncome_->setText(screen.income);
    spendingSpendLabel_->setText(source == kAllExpenses ? tr("Expenses") : tr("All expenses"));
    spendingSpend_->setText(screen.spend);
    // Keep the selected period's totals here when the breakdown has only history or no rows.
    const bool breakdownShowsPeriod = screen.compare != SpendingCompare::Average &&
                                      !screen.notEnoughHistory && !screen.slices.isEmpty();
    const bool showBillTotals = !screen.bills.isEmpty() && !breakdownShowsPeriod;
    spendingBillsLabel_->setVisible(showBillTotals);
    spendingBills_->setVisible(showBillTotals);
    spendingBills_->setText(screen.bills);
    spendingTotalSpentLabel_->setVisible(showBillTotals);
    spendingTotalSpent_->setVisible(showBillTotals);
    spendingTotalSpent_->setText(screen.totalSpent);
    spendingNetLabel_->setVisible(screen.hasIncome);
    spendingNet_->setVisible(screen.hasIncome);
    spendingNet_->setText(screen.net);
    spendingNet_->setProperty("negative", screen.netNegative);
    spendingNet_->style()->unpolish(spendingNet_);
    spendingNet_->style()->polish(spendingNet_);
    spendingAddIncome_->setVisible(!screen.hasIncome);

    spendingIncludeBills_->setVisible(screen.hasBills);
    refreshSpendingBreakdown(screen, dark, grid, muted);
}

void BudgetView::refreshBudgetAllocationRing(const BudgetMonthScreen &screen, bool dark,
                                            const QColor &grid, const QColor &muted) {
    QHash<QString, int> categoryCounts;
    for (const BudgetMonthRow &row : screen.categories) {
        ++categoryCounts[row.category.toCaseFolded()];
    }
    QVector<RingSlice> slices;
    QVector<ChartKeyItem> legend;
    for (const BudgetMonthRow &row : screen.categories) {
        QString name = row.category;
        if (categoryCounts.value(row.category.toCaseFolded()) > 1 && !row.covers.isEmpty())
            name = tr("%1 · %2").arg(name, row.covers);
        const QColor color = Theme::categoryColor(row.category, dark);
        slices.append({static_cast<double>(row.budgetedCents), name, row.budgeted});
        legend.append({color, QIcon::fromTheme(Theme::categoryIconName(row.category)), name, row.budgeted});
    }
    showSpendingCategoryRing(slices, legend, tr("Monthly budget limits"),
                             slices.isEmpty() ? tr("No budgets") : tr("Total budgeted"),
                             slices.isEmpty() ? QString() : screen.budgeted, grid, muted);
}

void BudgetView::refreshExpenseCategoryRing(const SpendingScreen &screen, bool dark,
                                            const QColor &grid, const QColor &muted) {
    QVector<RingSlice> slices;
    QVector<ChartKeyItem> legend;
    for (const SpendingSlice &expense : screen.expenseSlices) {
        const QColor color = spendingCategoryColor(expense, dark);
        const QIcon icon = QIcon::fromTheme(Theme::categoryIconName(expense.category));
        slices.append({expense.value, expense.category, expense.amount});
        legend.append({color, icon, expense.category, expense.amount});
    }
    showSpendingCategoryRing(slices, legend, tr("Expenses by category"), tr("Expenses"),
                             screen.spend, grid, muted);
}

void BudgetView::refreshGroupedBudgetAllocationRing(const BudgetChartPeriod &screen, bool dark,
                                                    const QColor &grid, const QColor &muted) {
    QVector<RingSlice> slices;
    QVector<ChartKeyItem> legend;
    for (const BudgetChartCategory &entry : screen.categories) {
        const QColor color = Theme::categoryColor(entry.category, dark);
        const QIcon icon = QIcon::fromTheme(Theme::categoryIconName(entry.category));
        slices.append({entry.totals.limitCents, entry.category, entry.totals.budgeted});
        legend.append({color, icon, entry.category, entry.totals.budgeted});
    }
    showSpendingCategoryRing(slices, legend, tr("Budget limits for the selected period"),
                             slices.isEmpty() ? tr("No budgets") : tr("Total budgeted"),
                             slices.isEmpty() ? QString() : screen.totals.budgeted, grid, muted);
}

void BudgetView::showSpendingCategoryRing(const QVector<RingSlice> &slices, const QVector<ChartKeyItem> &legend,
                                          const QString &name, const QString &centerLabel, const QString &centerAmount,
                                          const QColor &grid, const QColor &muted) {
    for (auto *key : spendingPeriodKeys_) key->hide();
    const QSignalBlocker blocker(spendingChart_);
    spendingChart_->setAccessibleName(name);
    spendingChart_->setFocusPolicy(Qt::NoFocus);
    spendingChart_->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    spendingChart_->setSelectedSlice(-1);
    QVector<QColor> colors;
    for (const auto &item : legend) colors.append(item.color);
    spendingChart_->setSlices(slices);
    spendingChart_->setColors(colors, grid, muted);
    spendingChart_->setCenter(centerLabel, centerAmount);
    spendingCategoryKey_->setItems(legend);
    spendingCategoryKey_->setVisible(!legend.isEmpty());
}

void BudgetView::refreshSpendingTimeline(const SpendingScreen &screen, const BudgetSpendingChart &budgetChart,
                                         const QColor &grid, const QColor &muted) {
    spendingCategoryKey_->hide();
    spendingChart_->setAccessibleName(tr("Expenses by period"));
    spendingChart_->setFocusPolicy(Qt::StrongFocus);
    spendingChart_->setAttribute(Qt::WA_TransparentForMouseEvents, false);
    static const QVector<QColor> palette{
        QColor("#2464e9"), QColor("#2799f0"), QColor("#9856d4"), QColor("#ee578f"),
        QColor("#198d9e"), QColor("#e38c31"), QColor("#6273be"), QColor("#4aa573"),
        QColor("#ba6277"), QColor("#5f9abd"), QColor("#aa8047"), QColor("#9284ad")
    };
    QVector<RingSlice> slices;
    QVector<QColor> colors;
    int colorIndex = 0;
    for (int i = 0; i < spendingPeriodKeys_.size(); ++i) {
        auto *button = spendingPeriodKeys_.at(i);
        button->setVisible(i < screen.bars.size());
        if (i >= screen.bars.size()) continue;
        const auto &bar = screen.bars.at(i);
        const QString label = spendingPeriod_ == SpendingPeriod::Month ? bar.period : bar.label;
        const auto &step = budgetChart.steps.at(i);
        const double value = step.value;
        const QString &amount = step.amount;
        const QColor color = value > 0 ? palette.at(colorIndex++) : grid;
        slices.append({value, label, amount});
        colors.append(color);
        QPixmap dot(24, 24);
        dot.fill(Qt::transparent);
        QPainter painter(&dot);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QRectF(2, 2, 20, 20));
        painter.end();
        button->setIcon(QIcon(dot));
        button->setIconSize(QSize(12, 12));
        button->setText(tr("%1   %2").arg(label, amount));
        button->setAccessibleName(tr("%1, %2 in expenses").arg(bar.period, amount));
        button->setChecked(i == screen.selected);
    }
    spendingChart_->setSlices(slices);
    spendingChart_->setColors(colors, grid, muted);
    spendingChart_->setCenter(tr("Expenses"), budgetChart.amount);
    spendingChart_->setSelectedSlice(screen.selected);
}

void BudgetView::refreshSpendingBreakdown(const SpendingScreen &screen, bool dark, const QColor &grid,
                                          const QColor &muted) {
    spendingComparePicker_->setItemText(int(SpendingCompare::ThisPeriod), screen.selectionTitle);
    spendingComparePicker_->setCurrentIndex(int(screen.compare));
    spendingComparePicker_->setEnabled(screen.compareAvailable);
    spendingComparePicker_->setToolTip(screen.compareAvailable
                                           ? QString()
                                           : QStringLiteral("Clear the selected period to compare whole periods"));
    // With not enough history the note is the page's message instead, below.
    const bool average = screen.compare == SpendingCompare::Average && !screen.notEnoughHistory;
    QString purchaseAction;
    if (average) {
        const QString destination = screen.period == SpendingPeriod::Month
            ? tr("%1 purchases").arg(screen.anchor.toString(QStringLiteral("MMMM")))
            : tr("purchases for %1").arg(screen.title);
        purchaseAction = tr("View %1").arg(destination);
        spendingPeriodPurchases_->setText(tr("View all %1").arg(destination));
        spendingPeriodPurchases_->setAccessibleDescription(tr("All categories for %1").arg(screen.title));
    }
    spendingPeriodPurchases_->setVisible(average);
    spendingCompareNote_->setText(average
        ? tr("%1. Select a category to see its purchases for %2.").arg(screen.compareNote, screen.title)
        : screen.compareNote);
    spendingCompareNote_->setVisible(!screen.compareNote.isEmpty() && !screen.notEnoughHistory);
    spendingCompareTotal_->setText(screen.compareTotal);
    spendingCompareTotal_->setVisible(!screen.compareTotal.isEmpty() && screen.compare != SpendingCompare::Average);

    // The ring has no way to show a change, so only the two plain splits can use it.
    const bool plainSplit = screen.compare == SpendingCompare::ThisPeriod ||
                            screen.compare == SpendingCompare::Average;
    const bool ringFits = plainSplit && !screen.notEnoughHistory && !screen.slices.isEmpty() &&
                          screen.slices.size() <= kRingParts;
    spendingRingToggle_->setVisible(ringFits);
    const bool showRing = ringFits && spendingRingToggle_->isChecked();
    // The text says what a press does: the checked state has no style of its own. The choice
    // is kept while the ring isn't allowed, so it comes back with the next allowed view.
    const QString ringText = showRing ? QStringLiteral("Hide ring chart") : QStringLiteral("Show ring chart");
    spendingRingToggle_->setText(ringText);
    spendingRingToggle_->setAccessibleName(ringText);
    // The ring is a summary above the bars; the bars are what name each category.
    const bool showBars = !screen.slices.isEmpty() && !screen.notEnoughHistory;
    spendingBreakdownLabel_->setText(screen.breakdownLabel);
    spendingBreakdownAmount_->setText(screen.breakdownTotal);
    spendingBreakdownLabel_->setVisible(plainSplit && showBars && !showRing);
    spendingBreakdownAmount_->setVisible(plainSplit && showBars && !showRing);

    const RingParts ring = spendingRingParts(screen.slices, dark);
    spendingRing_->setSlices(ring.slices);
    spendingRing_->setCenter(screen.breakdownLabel, screen.breakdownTotal);
    spendingRing_->setColors(ring.colors, grid, muted);
    spendingRing_->setVisible(showRing);

    QVector<CategoryBarRow> rows;
    for (const SpendingSlice &slice : screen.slices) {
        // Bills are not expenses, so their row has no transactions to open.
        rows.append({slice.category, slice.amount, slice.change.isEmpty() ? slice.percent : slice.change,
                     slice.fraction, spendingCategoryColor(slice, dark), !slice.isBills, slice.otherAmount,
                     slice.otherFraction});
    }
    CompareKey key;
    if (!screen.compareCurrentName.isEmpty())
        key = {screen.compareCurrentName, screen.compareCurrentTotal, screen.compareOtherName,
               screen.compareOtherTotal};
    spendingBars_->setRows(rows, key, purchaseAction);
    spendingBars_->setVisible(showBars);

    spendingEmpty_->setText(screen.notEnoughHistory
                                ? screen.compareNote
                                : QStringLiteral("Nothing spent in %1.").arg(screen.selectionTitle));
    spendingEmpty_->setVisible(screen.slices.isEmpty() || screen.notEnoughHistory);
}
