// Home: what can be spent today and this week, the graphs, bills coming up, recent expenses and
// the budgets closest to their limit. Each card only summarizes; its link opens the tab with
// the details.
#include "BudgetView.h"

#include "AlertBanner.h"
#include "BudgetPageStack.h"
#include "BudgetsPage.h"
#include "ChartCarousel.h"
#include "Charts.h"
#include "DiningSheets.h"
#include "ExpenseSheet.h"
#include "SpendingPage.h"
#include "SpendingWidgets.h"
#include "Theme.h"

namespace {
// Remembers which graph the student starred, so it shows first next time.
const QString kHomeDefaultGraph = QStringLiteral("home/defaultGraph");

// A link that looks like the other pages' flat blue buttons.
QPushButton *makeHomeLink(const QString &name, const QString &text, const QString &accessibleName) {
    auto *link = new QPushButton(text);
    link->setObjectName(name);
    link->setProperty("pageBack", true);
    link->setFlat(true);
    link->setAccessibleName(accessibleName);
    return link;
}

// A card that starts with a 17 pt heading; link, when given, sits at the right of it.
QVBoxLayout *makeHomeCard(QWidget *card, const QString &name, const QString &title, QWidget *link) {
    card->setObjectName(name);
    card->setProperty("pageCard", true);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 12, 16, 12);
    layout->setSpacing(0);
    auto *heading = new QHBoxLayout;
    auto *titleLabel = makeLabel(title, 17, true);
    titleLabel->setWordWrap(true);
    heading->addWidget(titleLabel, 1);
    if (link) heading->addWidget(link);
    layout->addLayout(heading);
    return layout;
}
}  // namespace

QWidget *BudgetView::makeHomePage() {
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("homeScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("homePage"));
    auto *layout = makePageLayout(page);
    alertBanner_ = new AlertBanner;
    layout->addWidget(alertBanner_);

    // The hero: each amount first and large with its muted caption under it. Today's block is
    // the big one; the week's follows, stacked so a 42 pt amount has the card's full width.
    auto *balanceCard = new QWidget;
    balanceCard->setObjectName(QStringLiteral("balanceCard"));
    auto *balance = new QVBoxLayout(balanceCard);
    balance->setContentsMargins(20, 16, 20, 18);
    balance->setSpacing(4);
    heroHeading_ = makeLabel({}, 13, false, true);
    heroHeading_->setObjectName(QStringLiteral("homeHeroHeading"));
    heroAmount_ = makeLabel({}, 42, true);
    heroAmount_->setObjectName(QStringLiteral("homeHeroAmount"));
    heroDetail_ = makeLabel({}, 12, false, true);
    heroDetail_->setObjectName(QStringLiteral("homeHeroDetail"));
    weekHeading_ = makeLabel({}, 12, false, true);
    weekHeading_->setObjectName(QStringLiteral("homeWeekHeading"));
    weekAmount_ = makeLabel({}, 26, true);
    weekAmount_->setObjectName(QStringLiteral("homeWeekAmount"));
    for (QLabel *label : {heroHeading_, heroDetail_, weekHeading_}) label->setWordWrap(true);
    balance->addWidget(heroAmount_);
    balance->addWidget(heroHeading_);
    balance->addWidget(heroDetail_);
    // The gap above the week block is the amount's own top margin, so it goes away with the block
    // when there is no week to show.
    weekAmount_->setContentsMargins(0, 14, 0, 0);
    balance->addWidget(weekAmount_);
    balance->addWidget(weekHeading_);
    layout->addWidget(balanceCard);
    layout->addWidget(makeHomeDiningCard());

    // The graph card: pace, weekly spending, the category ring, and monthly money against
    // expenses, one at a time.
    auto *graphCard = new QWidget;
    graphCard->setObjectName(QStringLiteral("graphCard"));
    graphCard->setProperty("pageCard", true);
    auto *graphLayout = new QVBoxLayout(graphCard);
    graphLayout->setContentsMargins(16, 14, 16, 10);
    graphLayout->setSpacing(0);
    homeGraphs_ = new ChartCarousel;
    graphLayout->addWidget(homeGraphs_);
    auto *graphLink = makeHomeLink(QStringLiteral("graphCardLink"), QStringLiteral("Open in Spending"),
                                   QStringLiteral("Open Spending"));
    connect(graphLink, &QPushButton::clicked, this, [this] { openSpendingMonth(-1); });
    graphLayout->addWidget(graphLink, 0, Qt::AlignRight);

    // Graph 1: this month's spending against the budgeted pace.
    auto *pace = new QWidget;
    auto *paceLayout = new QVBoxLayout(pace);
    paceLayout->setContentsMargins(0, 0, 0, 0);
    paceLayout->setSpacing(6);
    homePaceSummary_ = makeLabel(QString(), 11, false, true);
    homePaceSummary_->setObjectName(QStringLiteral("homePaceSummary"));
    homePaceSummary_->setWordWrap(true);
    paceLayout->addWidget(homePaceSummary_);
    homePace_ = new LineChart;
    homePace_->setObjectName(QStringLiteral("homePaceChart"));
    // The line has no parts of its own to tap, so a tap anywhere on it opens Spending. Installed
    // before the carousel adds the graph, so a swipe is the carousel's and never reaches here.
    homePace_->installEventFilter(this);
    paceLayout->addWidget(homePace_);
    paceLayout->addStretch(1);
    homeGraphs_->addChart(QStringLiteral("month-pace"), QStringLiteral("Pace this month"), pace);

    // Graph 2: the past four weeks. A bar opens that week on Spending.
    auto *weekly = new QWidget;
    weekly->setObjectName(QStringLiteral("weeklySpending"));
    auto *weeklyLayout = new QVBoxLayout(weekly);
    weeklyLayout->setContentsMargins(0, 0, 0, 0);
    weeklyLayout->setSpacing(6);
    weeklySummary_ = makeLabel(QString(), 11, false, true);
    weeklySummary_->setObjectName(QStringLiteral("weeklySpendingSummary"));
    weeklySummary_->setWordWrap(true);
    weeklyLayout->addWidget(weeklySummary_);
    weeklyChart_ = new BarChart;
    weeklyChart_->setObjectName(QStringLiteral("homeWeeklyChart"));
    weeklyChart_->setAccessibleName(QStringLiteral("Weekly spending chart, oldest week first"));
    weeklyLayout->addWidget(weeklyChart_);
    weeklySpendingEmpty_ = makeLabel(QStringLiteral("No spending in the past four weeks."),
                                    11, false, true);
    weeklySpendingEmpty_->setWordWrap(true);
    weeklyLayout->addWidget(weeklySpendingEmpty_);
    weekHint_ = makeLabel(QStringLiteral("Select a week to open it in Spending"), 11, false, true);
    weeklyLayout->addWidget(weekHint_);
    weeklyLayout->addStretch(1);
    connect(weeklyChart_, &BarChart::groupSelected, this, [this](int i) {
        weeklyChart_->setSelectedGroup(-1);
        openSpendingWeek(homeWeekStarts_.at(i));
    });
    homeGraphs_->addChart(QStringLiteral("weekly-spending"), QStringLiteral("Weekly spending"), weekly);

    // Graph 3: this month by category, with what the colors of the top three mean.
    // "Monthly money vs. expenses" joins when there is monthly money.
    auto *categories = new QWidget;
    auto *categoryLayout = new QVBoxLayout(categories);
    categoryLayout->setContentsMargins(0, 0, 0, 0);
    categoryLayout->setSpacing(6);
    homeRing_ = new RingChart;
    homeRing_->setObjectName(QStringLiteral("homeRing"));
    homeRing_->setAccessibleName(QStringLiteral("This month's spending by category"));
    homeRing_->setMinimumHeight(190);
    categoryLayout->addWidget(homeRing_);
    homeRingKey_ = new ChartKey;
    homeRingKey_->setObjectName(QStringLiteral("homeRingKey"));
    categoryLayout->addWidget(homeRingKey_);
    homeRingEmpty_ = makeLabel(QString(), 11, false, true);
    homeRingEmpty_->setWordWrap(true);
    categoryLayout->addWidget(homeRingEmpty_);
    categoryLayout->addStretch(1);
    connect(homeRing_, &RingChart::sliceSelected, this, [this] { openSpendingMonth(-1); });
    homeGraphs_->addChart(QStringLiteral("category-ring"), QStringLiteral("Spending by category"),
                          categories);

    homeGraphs_->setDefaultId(navigationSettings().value(kHomeDefaultGraph).toString());
    homeGraphs_->showDefault();
    connect(homeGraphs_, &ChartCarousel::defaultChanged, this, [](const QString &id) {
        auto settings = navigationSettings();
        if (id.isEmpty()) settings.remove(kHomeDefaultGraph);
        else settings.setValue(kHomeDefaultGraph, id);
    });

    // Upcoming: fixed bills due in the next 14 days, then the ones with no due day.
    auto *upcomingCard = new QWidget;
    auto *upcomingLink = makeHomeLink(QStringLiteral("homeUpcomingLink"), QStringLiteral("View all"),
                                      QStringLiteral("View all bills in Budgets"));
    auto *upcoming = makeHomeCard(upcomingCard, QStringLiteral("homeUpcomingCard"),
                                  QStringLiteral("Upcoming"), upcomingLink);
    homeUpcomingRows_ = new QVBoxLayout;
    homeUpcomingRows_->setSpacing(0);
    upcoming->addLayout(homeUpcomingRows_);
    homeUpcomingEmpty_ = makeLabel(QString(), 12, false, true);
    homeUpcomingEmpty_->setObjectName(QStringLiteral("homeUpcomingEmpty"));
    homeUpcomingEmpty_->setWordWrap(true);
    upcoming->addWidget(homeUpcomingEmpty_);
    connect(upcomingLink, &QPushButton::clicked, this, [this] { tabs_->setCurrentIndex(budgetsTab_); });

    // Recent: the latest five expenses; a row opens Transactions.
    auto *recentCard = new QWidget;
    recentExpensesAction_ = new QPushButton;
    recentExpensesAction_->setObjectName(QStringLiteral("recentExpensesAction"));
    recentExpensesAction_->setFlat(true);
    auto *recent = makeHomeCard(recentCard, QStringLiteral("homeRecentCard"),
                                QStringLiteral("Recent transactions"), recentExpensesAction_);
    homeRecentRows_ = new QVBoxLayout;
    homeRecentRows_->setSpacing(0);
    recent->addLayout(homeRecentRows_);
    recentExpensesEmpty_ = makeLabel(QStringLiteral("No expenses yet."), 12, false, true);
    recent->addWidget(recentExpensesEmpty_);

    // Budgets: the three closest to their limit; a row opens that budget from the Budgets tab.
    auto *budgetCard = new QWidget;
    auto *budgetLink = makeHomeLink(QStringLiteral("homeBudgetLink"), QStringLiteral("View all"),
                                    QStringLiteral("View all budgets"));
    auto *budgets = makeHomeCard(budgetCard, QStringLiteral("homeBudgetCard"), QStringLiteral("Budgets"),
                                 budgetLink);
    connect(budgetLink, &QPushButton::clicked, this, [this] { tabs_->setCurrentIndex(budgetsTab_); });
    homeBudgetRows_ = new QVBoxLayout;
    homeBudgetRows_->setSpacing(0);
    budgets->addLayout(homeBudgetRows_);
    homeBudgetsEmpty_ = new QWidget;
    auto *empty = new QVBoxLayout(homeBudgetsEmpty_);
    empty->setContentsMargins(0, 5, 0, 4);
    empty->setSpacing(5);
    homeBudgetsEmptyTitle_ = makeLabel(QString(), 12, true);
    empty->addWidget(homeBudgetsEmptyTitle_);
    addBudgetAction_ = makeButton(QStringLiteral("Add a budget"), true);
    empty->addWidget(addBudgetAction_, 0, Qt::AlignLeft);
    budgets->addWidget(homeBudgetsEmpty_);

    // Two columns on a wide window; the left one comes first on a narrow one.
    homeColumns_ = new QHBoxLayout;
    homeColumns_->setSpacing(12);
    auto *left = new QWidget;
    auto *leftCards = new QVBoxLayout(left);
    leftCards->setContentsMargins(0, 0, 0, 0);
    leftCards->setSpacing(12);
    leftCards->addWidget(graphCard);
    leftCards->addWidget(upcomingCard);
    auto *right = new QWidget;
    auto *rightCards = new QVBoxLayout(right);
    rightCards->setContentsMargins(0, 0, 0, 0);
    rightCards->setSpacing(12);
    rightCards->addWidget(recentCard);
    rightCards->addWidget(budgetCard);
    homeColumns_->addWidget(left, 6, Qt::AlignTop);
    homeColumns_->addWidget(right, 5, Qt::AlignTop);
    layout->addLayout(homeColumns_);
    layout->addStretch(1);
    scroll->setWidget(page);
    return scroll;
}

// Dining points, right under the hero: the points left and what they allow, or the offer to track
// them. The quarter state opens the Dining page; the prompt state has its own two buttons.
QWidget *BudgetView::makeHomeDiningCard() {
    homeDiningCard_ = new QWidget;
    homeDiningCard_->setObjectName(QStringLiteral("homeDiningCard"));
    homeDiningCard_->setProperty("pageCard", true);
    auto *card = new QVBoxLayout(homeDiningCard_);
    card->setContentsMargins(16, 12, 16, 12);
    card->setSpacing(0);

    homeDiningQuarter_ = new BudgetCard;
    homeDiningQuarter_->setObjectName(QStringLiteral("homeDiningQuarter"));
    homeDiningQuarter_->setProperty("pageBack", true);
    homeDiningQuarter_->setCursor(Qt::PointingHandCursor);
    homeDiningQuarter_->setAccessibleDescription(QStringLiteral("Open dining points."));
    // The heading keeps the full width; the badge sits beside the amount.
    auto *quarter = new QVBoxLayout(homeDiningQuarter_);
    quarter->setContentsMargins(2, 4, 2, 4);
    quarter->setSpacing(2);
    homeDiningHeading_ = makeRowLabel({}, 13, true, false);
    homeDiningHeading_->setObjectName(QStringLiteral("homeDiningHeading"));
    homeDiningAmount_ = makeLabel({}, 22, true);
    homeDiningAmount_->setObjectName(QStringLiteral("homeDiningAmount"));
    homeDiningLine_ = makeRowLabel({}, 11, false, true);
    homeDiningLine_->setObjectName(QStringLiteral("homeDiningLine"));
    quarter->addWidget(homeDiningHeading_);
    auto *amountRow = new QHBoxLayout;
    amountRow->setSpacing(10);
    amountRow->addWidget(homeDiningAmount_, 1);
    homeDiningStatus_ = new QHBoxLayout;
    amountRow->addLayout(homeDiningStatus_);
    quarter->addLayout(amountRow);
    quarter->addWidget(homeDiningLine_);
    for (auto *child : homeDiningQuarter_->findChildren<QWidget *>())
        child->setAttribute(Qt::WA_TransparentForMouseEvents);
    connect(homeDiningQuarter_, &QPushButton::clicked, this, &BudgetView::openDiningPage);
    card->addWidget(homeDiningQuarter_);

    homeDiningPrompt_ = new QWidget;
    auto *prompt = new QVBoxLayout(homeDiningPrompt_);
    prompt->setContentsMargins(0, 0, 0, 0);
    prompt->setSpacing(6);
    auto *promptTitle = makeRowLabel(QStringLiteral("Have an SCU meal plan?"), 13, true, false);
    promptTitle->setObjectName(QStringLiteral("homeDiningPromptTitle"));
    auto *promptLine = makeRowLabel(QStringLiteral("Track your points"), 11, false, true);
    promptLine->setObjectName(QStringLiteral("homeDiningPromptLine"));
    prompt->addWidget(promptTitle);
    prompt->addWidget(promptLine);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    homeDiningSetUp_ = makeButton(QStringLiteral("Set up"), true);
    homeDiningSetUp_->setObjectName(QStringLiteral("homeDiningSetUp"));
    homeDiningSetUp_->setMinimumHeight(44);
    auto *notNow = makeButton(QStringLiteral("Not now"));
    notNow->setObjectName(QStringLiteral("homeDiningNotNow"));
    notNow->setMinimumHeight(44);
    buttons->addWidget(homeDiningSetUp_, 1);
    buttons->addWidget(notNow, 1);
    prompt->addLayout(buttons);
    connect(homeDiningSetUp_, &QPushButton::clicked, this,
            [this] { diningSheets_->openSetup(homeDiningSetUp_, false); });
    // Hides the card for good; Settings brings it back.
    connect(notNow, &QPushButton::clicked, this, [this] { controller_.setDiningCardHidden(true); });
    card->addWidget(homeDiningPrompt_);
    return homeDiningCard_;
}

void BudgetView::showHomeDining(const DiningCard &dining) {
    homeDiningCard_->setVisible(dining.state != DiningCard::State::Hidden);
    const bool hasQuarter = dining.state == DiningCard::State::Quarter;
    homeDiningQuarter_->setVisible(hasQuarter);
    homeDiningPrompt_->setVisible(dining.state == DiningCard::State::Prompt);
    if (!hasQuarter) return;
    setUnbrokenDate(homeDiningHeading_, dining.heading);
    homeDiningAmount_->setText(dining.amount);
    setLabelNegative(homeDiningAmount_, dining.negative);
    homeDiningLine_->setText(dining.line);
    clearRows(homeDiningStatus_);
    QLabel *badge = Theme::statusBadge(statusFor(dining.status));
    badge->setAttribute(Qt::WA_TransparentForMouseEvents);
    homeDiningStatus_->addWidget(badge, 0, Qt::AlignVCenter);
    homeDiningQuarter_->setAccessibleName(QStringLiteral("%1, %2, %3, %4")
                                              .arg(dining.heading, dining.amount, dining.line, dining.statusText));
}

QWidget *BudgetView::makeUpcomingRow(const UpcomingBillRow &bill) {
    auto *row = new QWidget;
    row->setObjectName(QStringLiteral("homeUpcomingRow"));
    row->setProperty("recentExpenseRow", true);
    row->setAccessibleName(QStringLiteral("%1, %2, %3").arg(bill.name, bill.amount, bill.due));
    row->setMinimumHeight(44);
    auto *line = new QHBoxLayout(row);
    line->setContentsMargins(2, 8, 2, 8);
    line->setSpacing(10);
    auto *text = new QVBoxLayout;
    text->setSpacing(2);
    text->addWidget(makeRowLabel(bill.name, 12, false, false));
    text->addWidget(makeRowLabel(bill.due, 11, false, true));
    line->addLayout(text, 1);
    if (bill.subscription) {
        auto *tag = makeLabel(QStringLiteral("Subscription"), 11);
        tag->setObjectName(QStringLiteral("homeUpcomingSubscriptionTag"));
        tag->setFixedHeight(22);
        tag->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        line->addWidget(tag, 0, Qt::AlignVCenter);
    }
    auto *amount = makeRowLabel(bill.amount, 12, true, false);
    amount->setWordWrap(false);
    amount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    line->addWidget(amount);
    return row;
}

QWidget *BudgetView::makeRecentRow(const TransactionRow &expense) {
    // The Transactions page's row: a list row with no button fill, inside a divider.
    auto *container = new QWidget;
    container->setProperty("recentExpenseRow", true);
    auto *outer = new QVBoxLayout(container);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *button = new BudgetCard;
    button->setObjectName(QStringLiteral("homeRecentRow"));
    button->setProperty("pageBack", true);
    button->setCursor(Qt::PointingHandCursor);
    button->setAccessibleName(QStringLiteral("%1, %2, %3, %4")
                                  .arg(expense.title, expense.category, expense.date, expense.amount));
    button->setAccessibleDescription(QStringLiteral("Open Transactions."));
    auto *line = new QHBoxLayout(button);
    line->setContentsMargins(2, 8, 2, 8);
    line->setSpacing(10);
    auto *glyph = new CategoryGlyph;
    glyph->setIcon(category_->itemIcon(category_->findText(expense.category)));
    line->addWidget(glyph);
    auto *text = new QVBoxLayout;
    text->setSpacing(2);
    auto *title = new ElidedLabel(expense.title);
    QFont titleFont = title->font();
    titleFont.setPointSize(12);
    title->setFont(titleFont);
    text->addWidget(title);
    text->addWidget(makeRowLabel(QStringLiteral("%1 · %2").arg(expense.category, expense.date), 11, false, true));
    line->addLayout(text, 1);
    auto *amount = makeRowLabel(expense.amount, 12, true, false);
    amount->setWordWrap(false);
    amount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    line->addWidget(amount);
    outer->addWidget(button);
    container->setMinimumHeight(qMax(44, line->minimumSize().height()));
    for (auto *child : button->findChildren<QWidget *>())
        child->setAttribute(Qt::WA_TransparentForMouseEvents);
    connect(button, &QPushButton::clicked, this, [this] { openTransactions({}); });
    return container;
}

QPushButton *BudgetView::makeHomeBudgetRow(const BudgetMonthRow &row, bool dark, const QColor &track) {
    QPushButton *button = makeBudgetRow(row, category_->itemIcon(category_->findText(row.category)), dark, track);
    button->setObjectName(QStringLiteral("homeBudgetRow"));
    // Back from the overview lands on the Budgets tab, whose Add budget button takes the focus.
    connect(button, &QPushButton::clicked, this, [this, shownRow = row.shownRow] {
        tabs_->setCurrentIndex(budgetsTab_);
        openBudgetOverview(shownRow, newBudgetAction_, true);
    });
    return button;
}

void BudgetView::showHome(const BudgetScreen &screen) {
    const HomeScreen home = controller_.homeScreen(screen.asOf);
    homeToday_ = home.today;
    setUnbrokenDate(heroHeading_, home.heroHeading);
    heroAmount_->setText(home.heroAmount);
    heroDetail_->setText(home.heroDetail);
    heroDetail_->setVisible(!home.heroDetail.isEmpty());
    setLabelNegative(heroAmount_, home.heroNegative);
    setUnbrokenDate(weekHeading_, home.weekHeading);
    weekAmount_->setText(home.weekAmount);
    weekHeading_->setVisible(!home.weekHeading.isEmpty());
    weekAmount_->setVisible(!home.weekHeading.isEmpty());

    // Bills are left out of Home's ring: they cost the same every month and would hide the
    // categories. The Spending page has a switch for them.
    showHomeDining(home.dining);
    showHomeGraphs(home, controller_.spendingScreen(SpendingPeriod::Month, home.today, -1, false));
    showHomeLists(home, screen);
    alertBanner_->showAlerts(controller_.alerts(home.today, alertThresholdPercent()), home.today);
}

void BudgetView::showHomePace(const PaceGraph &pace, bool dark) {
    LineChartData line;
    line.dayCount = pace.dayCount;
    line.values = pace.spent;
    line.comparison = pace.lastMonth;
    line.reference = pace.target;
    line.top = pace.top;
    line.topTick = pace.topTick;
    line.middleTick = pace.middleTick;
    line.firstLabel = pace.firstDay;
    line.lastLabel = pace.lastDay;
    line.valuesName = QStringLiteral("Spent");
    if (!pace.lastMonth.isEmpty()) line.comparisonName = QStringLiteral("Last month");
    if (pace.target > 0) line.referenceName = pace.targetName + QStringLiteral(" pace");
    homePace_->setColors(chartCategoryColors(dark).at(0), QColor(dark ? "#77777f" : "#9a9aa3"),
                         Theme::gridColor(dark), Theme::mutedColor(dark));
    homePace_->setData(line);
    homePaceSummary_->setText(pace.paceLine.isEmpty()
                                  ? QStringLiteral("%1 spent").arg(pace.spentSoFar)
                                  : QStringLiteral("%1 spent · %2").arg(pace.spentSoFar, pace.paceLine));
}

void BudgetView::showHomeWeekly(const WeeklySpending &weekly) {
    weeklySummary_->setText(QStringLiteral("%1 · %2 total").arg(weekly.period, weekly.total));
    BarChartData weeks;
    weeks.seriesNames = {QStringLiteral("Spent")};
    weeks.topTick = weekly.topTick;
    weeks.middleTick = weekly.middleTick;
    for (qsizetype i = 0; i < qsizetype(weekly.weeks.size()); ++i) {
        const WeeklySpendingBar &week = weekly.weeks[i];
        homeWeekStarts_[i] = week.start;
        weeks.groups.append({week.startLabel, {{week.fraction, week.amount}}});
    }
    weeklyChart_->setData(weeks);
    weeklyChart_->setVisible(weekly.hasSpending);
    weeklySpendingEmpty_->setVisible(!weekly.hasSpending);
    weekHint_->setVisible(weekly.hasSpending);
    homeGraphs_->setAnimated(navigationSettings().value(kAnimateTabChanges, true).toBool() &&
                             allowsNavigationAnimation(*homeGraphs_));
}

void BudgetView::showHomeRing(const SpendingScreen &month, bool dark) {
    const RingParts ring = spendingRingParts(month.slices, dark);
    homeRing_->setSlices(ring.slices);
    homeRing_->setCenter(month.breakdownLabel, month.breakdownTotal);
    homeRing_->setColors(ring.colors, Theme::gridColor(dark), Theme::mutedColor(dark));
    homeRing_->setVisible(!month.slices.isEmpty());
    QVector<ChartKeyItem> key;
    for (qsizetype i = 0; i < qMin<qsizetype>(3, ring.slices.size()); ++i) {
        const RingSlice &slice = ring.slices.at(i);
        key.append({ring.colors.at(i), category_->itemIcon(category_->findText(slice.label)), slice.label,
                    slice.amount});
    }
    homeRingKey_->setItems(key);
    homeRingKey_->setVisible(!key.isEmpty());
    homeRingEmpty_->setText(QStringLiteral("Nothing spent in %1 yet.").arg(month.title));
    homeRingEmpty_->setVisible(month.slices.isEmpty());
}

void BudgetView::showHomeMoney(const SpendingScreen &month, bool dark) {
    const QString moneyId = QStringLiteral("income-vs-spend");
    if (month.hasIncome && !homeMoneyChart_) {
        auto *moneyGraph = new QWidget;
        auto *moneyLayout = new QVBoxLayout(moneyGraph);
        moneyLayout->setContentsMargins(0, 0, 0, 0);
        moneyLayout->setSpacing(6);
        homeMoneySummary_ = makeLabel(QString(), 11, false, true);
        homeMoneySummary_->setObjectName(QStringLiteral("homeMoneySummary"));
        homeMoneySummary_->setWordWrap(true);
        moneyLayout->addWidget(homeMoneySummary_);
        homeMoneyChart_ = new BarChart;
        homeMoneyChart_->setObjectName(QStringLiteral("homeMoneyChart"));
        homeMoneyChart_->setAccessibleName(QStringLiteral("Monthly money and expenses this month, by week"));
        moneyLayout->addWidget(homeMoneyChart_);
        moneyLayout->addStretch(1);
        connect(homeMoneyChart_, &BarChart::groupSelected, this, [this](int i) { openSpendingMonth(i); });
        homeGraphs_->addChart(moneyId, QStringLiteral("Monthly money vs. expenses"), moneyGraph);
    } else if (!month.hasIncome && homeMoneyChart_) {
        homeGraphs_->removeChart(moneyId);
        homeMoneyChart_ = nullptr;
        homeMoneySummary_ = nullptr;
    }
    if (homeMoneyChart_) {
        const QVector<QColor> palette = chartCategoryColors(dark);
        homeMoneyChart_->setColors({palette.at(2), palette.at(0)}, Theme::gridColor(dark),
                                   Theme::mutedColor(dark));
        homeMoneyChart_->setData(spendingBarData(month));
        homeMoneySummary_->setText(
            QStringLiteral("%1 · %2 monthly money, %3 expenses").arg(month.title, month.income, month.spend));
        homeMoneyChart_->setSelectedGroup(-1);
    }
}

void BudgetView::showHomeGraphs(const HomeScreen &home, const SpendingScreen &month) {
    const bool dark = appearanceIsDark();
    showHomePace(home.pace, dark);
    showHomeWeekly(home.weeks);
    showHomeRing(month, dark);
    showHomeMoney(month, dark);
    // Until the window opens, every fill picks the starred graph again: Home is first filled
    // before the saved data loads, and the money graph only exists once monthly money does.
    // After that, the card stays where the student left it.
    if (!isVisible()) homeGraphs_->showDefault();
}

void BudgetView::showHomeLists(const HomeScreen &home, const BudgetScreen &screen) {
    clearRows(homeUpcomingRows_);
    for (const UpcomingBillRow &bill : home.upcoming) homeUpcomingRows_->addWidget(makeUpcomingRow(bill));
    homeUpcomingEmpty_->setText(home.hasBills || home.hasSubscriptions
                                    ? QStringLiteral("Nothing due in the next %1 days.").arg(home.upcomingDays)
                                    : QStringLiteral("No fixed bills yet."));
    homeUpcomingEmpty_->setVisible(home.upcoming.isEmpty());

    clearRows(homeRecentRows_);
    for (const TransactionRow &expense : home.recent) homeRecentRows_->addWidget(makeRecentRow(expense));
    recentExpensesEmpty_->setVisible(home.recent.isEmpty());
    const bool hasExpenses = !screen.expenses.isEmpty();
    // Expenses can exist yet all be dated after today, so the card is empty but "View all" still applies.
    recentExpensesEmpty_->setText(hasExpenses ? QStringLiteral("No expenses up to today.")
                                              : QStringLiteral("No expenses yet."));
    recentExpensesAction_->setText(hasExpenses ? QStringLiteral("View all")
                                               : QStringLiteral("Log your first expense"));
    recentExpensesAction_->setAccessibleName(hasExpenses ? QStringLiteral("View all transactions")
                                                         : recentExpensesAction_->text());

    const bool dark = appearanceIsDark();
    clearRows(homeBudgetRows_);
    for (const BudgetMonthRow &budget : home.closestBudgets)
        homeBudgetRows_->addWidget(makeHomeBudgetRow(budget, dark, Theme::gridColor(dark)));
    homeBudgetsEmpty_->setVisible(home.closestBudgets.isEmpty());
    homeBudgetsEmptyTitle_->setText(screen.budgets.isEmpty() ? QStringLiteral("No budgets yet.")
                                                                           : QStringLiteral("No budgets this month."));
}

void BudgetView::openSpendingMonth(int selected) {
    spendingPeriod_ = SpendingPeriod::Month;
    spendingAnchor_ = homeToday_;
    spendingSelected_ = selected;
    refreshSpending();
    tabs_->setCurrentIndex(spendingTab_);
}

void BudgetView::openSpendingWeek(const QDate &start) {
    spendingPeriod_ = SpendingPeriod::Week;
    spendingAnchor_ = start;
    spendingSelected_ = -1;
    refreshSpending();
    tabs_->setCurrentIndex(spendingTab_);
}
