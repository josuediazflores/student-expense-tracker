// Spending: income and spend over a week, month, quarter, or year, and where the money went.
#include "BudgetView.h"

#include "SpendingPage.h"
#include "Theme.h"

#include <QButtonGroup>

namespace {
// The ring's slots, in the category picker's order, then the two entries that aren't
// categories. A ninth category never gets a generated color; it shares "Other"'s.
const QStringList kColorOrder{
    QStringLiteral("Meal plan"), QStringLiteral("Groceries"),   QStringLiteral("Dining out"),
    QStringLiteral("Transport"), QStringLiteral("School supplies"), QStringLiteral("Other"),
    QStringLiteral("Uncategorized"), QStringLiteral("Bills"),
};
constexpr int kRingParts = 5;

// The first day of the period of this kind that holds day; weeks start on Sunday.
QDate periodStart(SpendingPeriod period, const QDate &day) {
    switch (period) {
    case SpendingPeriod::Week: return day.addDays(-(day.dayOfWeek() % 7));
    case SpendingPeriod::Month: return QDate(day.year(), day.month(), 1);
    case SpendingPeriod::Quarter: return QDate(day.year(), (day.month() - 1) / 3 * 3 + 1, 1);
    case SpendingPeriod::Year: return QDate(day.year(), 1, 1);
    }
    return day;
}

QDate movePeriod(SpendingPeriod period, const QDate &day, int moves) {
    const QDate start = periodStart(period, day);
    switch (period) {
    case SpendingPeriod::Week: return start.addDays(7LL * moves);
    case SpendingPeriod::Month: return start.addMonths(moves);
    case SpendingPeriod::Quarter: return start.addMonths(3 * moves);
    case SpendingPeriod::Year: return start.addYears(moves);
    }
    return start;
}
}  // namespace

QColor spendingCategoryColor(const SpendingSlice &slice, bool dark) {
    const QVector<QColor> colors = chartCategoryColors(dark);
    const int slot = slice.isBills ? kColorOrder.indexOf(QStringLiteral("Bills"))
                                   : kColorOrder.indexOf(slice.category);
    return colors.at(slot >= 0 ? slot : kColorOrder.indexOf(QStringLiteral("Other")));
}

BarChartData spendingBarData(const SpendingScreen &screen) {
    BarChartData data;
    data.seriesNames = screen.hasIncome ? QStringList{QStringLiteral("Income"), QStringLiteral("Spent")}
                                        : QStringList{QStringLiteral("Spent")};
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
    connect(group, &QButtonGroup::idClicked, this, [this](int id) {
        spendingPeriod_ = SpendingPeriod(id);
        spendingSelected_ = -1;
        refreshSpending();
    });
    layout->addWidget(segments);

    // The chart card: ‹ December 2026 › over income and spend bars.
    auto *chartCard = new QWidget;
    chartCard->setProperty("pageCard", true);
    auto *chartLayout = new QVBoxLayout(chartCard);
    chartLayout->setContentsMargins(16, 12, 16, 14);
    chartLayout->setSpacing(8);
    auto *periodRow = new QHBoxLayout;
    const auto stepButton = [this, periodRow](const QString &text, const QString &name, int moves) {
        auto *button = new QPushButton(text);
        button->setProperty("weekButton", true);
        button->setAccessibleName(name);
        button->setToolTip(name);
        button->setFixedSize(30, 28);
        periodRow->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, moves] {
            spendingAnchor_ = movePeriod(spendingPeriod_, spendingAnchor_, moves);
            spendingSelected_ = -1;
            refreshSpending();
        });
        return button;
    };
    spendingEarlier_ = stepButton(QStringLiteral("‹"), QStringLiteral("Earlier period"), -1);
    spendingTitle_ = makeLabel({}, 17, true);
    spendingTitle_->setAlignment(Qt::AlignCenter);
    periodRow->addWidget(spendingTitle_, 1);
    spendingLater_ = stepButton(QStringLiteral("›"), QStringLiteral("Later period"), 1);
    chartLayout->addLayout(periodRow);
    spendingChart_ = new BarChart;
    spendingChart_->setAccessibleName(QStringLiteral("Income and spending chart, oldest first"));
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

    // Income, Total spend, Net income.
    auto *totalsCard = new QWidget;
    totalsCard->setProperty("pageCard", true);
    auto *totals = new QGridLayout(totalsCard);
    totals->setContentsMargins(16, 12, 16, 12);
    totals->setHorizontalSpacing(12);
    totals->setVerticalSpacing(10);
    totals->setColumnStretch(0, 1);
    spendingTotalsTitle_ = makeLabel({}, 12, false, true);
    totals->addWidget(spendingTotalsTitle_, 0, 0, 1, 2);
    const auto totalRow = [totals](int row, const QString &name, QLabel **label, QLabel **amount) {
        *label = makeLabel(name, 13);
        *amount = makeLabel({}, 13, true);
        totals->addWidget(*label, row, 0);
        totals->addWidget(*amount, row, 1, Qt::AlignRight);
    };
    totalRow(1, QStringLiteral("Income"), &spendingIncomeLabel_, &spendingIncome_);
    totalRow(2, QStringLiteral("Total spend"), &spendingSpendLabel_, &spendingSpend_);
    totalRow(3, QStringLiteral("Net income"), &spendingNetLabel_, &spendingNet_);
    spendingAddIncome_ = new QPushButton(QStringLiteral("Add your income to see this"));
    spendingAddIncome_->setProperty("pageBack", true);
    spendingAddIncome_->setFlat(true);
    connect(spendingAddIncome_, &QPushButton::clicked, this, [this] { openIncomeSetup(); });
    totals->addWidget(spendingAddIncome_, 3, 1, Qt::AlignRight);
    layout->addWidget(totalsCard);

    // Breakdown: a ring and every category, largest first.
    auto *breakdownCard = new QWidget;
    breakdownCard->setProperty("pageCard", true);
    auto *breakdown = new QVBoxLayout(breakdownCard);
    breakdown->setContentsMargins(16, 12, 16, 14);
    breakdown->setSpacing(10);
    auto *breakdownHeader = new QHBoxLayout;
    breakdownHeader->addWidget(makeLabel(QStringLiteral("Breakdown"), 17, true));
    breakdownHeader->addStretch();
    spendingIncludeBills_ = new QCheckBox(QStringLiteral("Include bills"));
    spendingIncludeBills_->setChecked(true);
    connect(spendingIncludeBills_, &QCheckBox::toggled, this, [this] { refreshSpending(); });
    breakdownHeader->addWidget(spendingIncludeBills_);
    breakdown->addLayout(breakdownHeader);
    spendingRing_ = new RingChart;
    spendingRing_->setAccessibleName(QStringLiteral("Spending by category"));
    spendingRing_->setMinimumHeight(200);
    spendingRing_->setMaximumHeight(220);
    breakdown->addWidget(spendingRing_);
    spendingCategories_ = new QGridLayout;
    spendingCategories_->setHorizontalSpacing(10);
    spendingCategories_->setVerticalSpacing(8);
    spendingCategories_->setColumnStretch(1, 1);
    breakdown->addLayout(spendingCategories_);
    spendingEmpty_ = makeLabel(QString(), 12, false, true);
    spendingEmpty_->setWordWrap(true);
    breakdown->addWidget(spendingEmpty_);
    layout->addWidget(breakdownCard);
    layout->addStretch(1);
    scroll->setWidget(page);
    return scroll;
}

void BudgetView::refreshSpending() {
    if (!spendingChart_) return;
    const SpendingScreen screen = controller_.spendingScreen(
        spendingPeriod_, spendingAnchor_, spendingSelected_, spendingIncludeBills_->isChecked());
    spendingSelected_ = screen.selected;
    if (auto *segment = spendingPeriods_->button(int(spendingPeriod_))) segment->setChecked(true);
    const bool dark = appearanceIsDark();
    const QVector<QColor> colors = chartCategoryColors(dark);
    const QColor grid(dark ? "#414148" : "#dcdce3");
    const QColor muted(dark ? "#b5b5bf" : "#60606b");

    spendingTitle_->setText(screen.title);
    spendingLater_->setEnabled(movePeriod(spendingPeriod_, spendingAnchor_, 1) <= QDate::currentDate());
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
    spendingNet_->setVisible(screen.hasIncome);
    spendingNet_->setText(screen.net);
    spendingNet_->setProperty("negative", screen.netNegative);
    spendingNet_->style()->unpolish(spendingNet_);
    spendingNet_->style()->polish(spendingNet_);
    spendingAddIncome_->setVisible(!screen.hasIncome);

    spendingIncludeBills_->setVisible(screen.hasBills);
    const RingParts ring = spendingRingParts(screen.slices, dark);
    spendingRing_->setSlices(ring.slices);
    spendingRing_->setCenter(screen.breakdownLabel, screen.breakdownTotal);
    spendingRing_->setColors(ring.colors, grid, muted);
    spendingRing_->setVisible(!screen.slices.isEmpty());
    while (auto *item = spendingCategories_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (int row = 0; row < screen.slices.size(); ++row) {
        const SpendingSlice &slice = screen.slices.at(row);
        auto *swatch = new QFrame;
        swatch->setFixedSize(10, 10);
        swatch->setStyleSheet(QStringLiteral("background: %1; border-radius: 5px;")
                                  .arg(spendingCategoryColor(slice, dark).name()));
        auto *name = makeLabel(slice.category, 13);
        name->setTextFormat(Qt::PlainText);
        auto *percent = makeLabel(slice.percent, 12, false, true);
        auto *amount = makeLabel(slice.amount, 13, true);
        spendingCategories_->addWidget(swatch, row, 0, Qt::AlignVCenter);
        spendingCategories_->addWidget(name, row, 1);
        spendingCategories_->addWidget(percent, row, 2, Qt::AlignRight);
        spendingCategories_->addWidget(amount, row, 3, Qt::AlignRight);
    }
    spendingEmpty_->setText(QStringLiteral("Nothing spent in %1.").arg(screen.selectionTitle));
    spendingEmpty_->setVisible(screen.slices.isEmpty());
}
