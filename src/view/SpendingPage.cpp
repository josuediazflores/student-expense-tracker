// Spending: income and spend over a week, month, quarter, or year, and where the money went.
#include "BudgetView.h"

#include "MonthSetupSheet.h"
#include "SpendingPage.h"
#include "SpendingWidgets.h"
#include "Theme.h"

#include <QButtonGroup>

namespace {
constexpr int kRingParts = 5;

// The picker's indices match SpendingCompare.
const QStringList kCompareNames{QStringLiteral("This period"), QStringLiteral("Average"),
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
    scroll->setObjectName(QStringLiteral("spendingScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("spendingPage"));
    auto *layout = makePageLayout(page);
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

    // The chart card: ‹ December 2026 › over monthly money and spend bars.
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
    spendingChart_ = new BarChart;
    spendingChart_->setAccessibleName(QStringLiteral("Monthly money and expenses chart, oldest first"));
    chartLayout->addWidget(spendingChart_);
    // Queued: the refresh rebuilds the chart's bar buttons, and the tapped one is still
    // sending its click.
    connect(spendingChart_, &BarChart::groupSelected, this, [this](int i) {
        // Tapping the selected bar again goes back to the whole period.
        spendingSelected_ = i == spendingSelected_ ? -1 : i;
        refreshSpending();
    }, Qt::QueuedConnection);
    spendingHint_ = makeLabel(QStringLiteral("Select a bar to see just that part"), 11, false, true);
    chartLayout->addWidget(spendingHint_);
    layout->addWidget(chartCard);
    // A drag anywhere on the card moves the period like the arrows; there is no later
    // period to move to once the arrow is disabled.
    auto *swipe = new PeriodSwipe(chartCard);
    connect(swipe, &PeriodSwipe::swiped, this, [this, movePeriod](int moves) {
        if (moves > 0 && !spendingLater_->isEnabled()) return;
        movePeriod(moves);
    });

    // Monthly money, Expenses, Bills, Total spent, Left, then what they mean.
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
    spendingTotalsNote_ = makeLabel({}, 12, false, true);
    spendingTotalsNote_->setObjectName(QStringLiteral("spendingTotalsNote"));
    spendingTotalsNote_->setTextFormat(Qt::PlainText);
    spendingTotalsNote_->setWordWrap(true);
    totals->addWidget(spendingTotalsNote_, 6, 0, 1, 2);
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
    layout->addStretch(1);
    scroll->setWidget(page);
    return scroll;
}

void BudgetView::refreshSpending() {
    if (!spendingChart_) return;
    const SpendingScreen screen = controller_.spendingScreen(
        spendingPeriod_, spendingAnchor_, spendingSelected_, spendingIncludeBills_->isChecked(),
        spendingCompare_);
    spendingSelected_ = screen.selected;
    if (auto *segment = spendingPeriods_->button(int(spendingPeriod_))) segment->setChecked(true);
    const bool dark = appearanceIsDark();
    const QVector<QColor> colors = chartCategoryColors(dark);
    const QColor grid(dark ? "#414148" : "#dcdce3");
    const QColor muted(dark ? "#b5b5bf" : "#60606b");

    spendingTitle_->setText(screen.title);
    const QDate next = controller_.shiftSpendingPeriod(spendingPeriod_, spendingAnchor_, 1);
    spendingLater_->setEnabled(next <= QDate::currentDate());
    spendingChart_->setColors(screen.hasIncome ? QVector<QColor>{colors.at(2), colors.at(0)}
                                               : QVector<QColor>{colors.at(0)},
                              grid, muted);
    spendingChart_->setData(spendingBarData(screen));
    spendingChart_->setSelectedGroup(screen.selected);
    spendingHint_->setText(screen.selected >= 0 ? QStringLiteral("Tap the bar again to see all of %1")
                                                      .arg(screen.title)
                                                : QStringLiteral("Select a bar to see just that part"));

    spendingTotalsTitle_->setText(screen.selectionTitle);
    spendingIncomeLabel_->setVisible(screen.hasIncome);
    spendingIncome_->setVisible(screen.hasIncome);
    spendingIncome_->setText(screen.income);
    spendingSpend_->setText(screen.spend);
    const bool showBills = !screen.bills.isEmpty();
    spendingBillsLabel_->setVisible(showBills);
    spendingBills_->setVisible(showBills);
    spendingBills_->setText(screen.bills);
    spendingTotalSpentLabel_->setVisible(showBills);
    spendingTotalSpent_->setVisible(showBills);
    spendingTotalSpent_->setText(screen.totalSpent);
    spendingNetLabel_->setVisible(screen.hasIncome);
    spendingNet_->setVisible(screen.hasIncome);
    spendingNet_->setText(screen.net);
    spendingNet_->setProperty("negative", screen.netNegative);
    spendingNet_->style()->unpolish(spendingNet_);
    spendingNet_->style()->polish(spendingNet_);
    spendingAddIncome_->setVisible(!screen.hasIncome);
    spendingTotalsNote_->setText(screen.totalsNote);
    spendingTotalsNote_->setVisible(!screen.totalsNote.isEmpty());

    spendingIncludeBills_->setVisible(screen.hasBills);
    refreshSpendingBreakdown(screen, dark, grid, muted);
}

void BudgetView::refreshSpendingBreakdown(const SpendingScreen &screen, bool dark, const QColor &grid,
                                          const QColor &muted) {
    spendingComparePicker_->setCurrentIndex(int(screen.compare));
    spendingComparePicker_->setEnabled(screen.compareAvailable);
    spendingComparePicker_->setToolTip(screen.compareAvailable
                                           ? QString()
                                           : QStringLiteral("Tap the bar again to compare whole periods"));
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
