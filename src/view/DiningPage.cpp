// The Dining page.
#include "DiningPage.h"

#include "Charts.h"
#include "TransactionsPage.h"

namespace {
// A card with a 17 pt heading; link, when given, sits at the right of it.
QVBoxLayout *makeCard(QWidget *card, const QString &name, const QString &title, QWidget *link = nullptr) {
    card->setObjectName(name);
    card->setProperty("pageCard", true);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 12, 16, 14);
    layout->setSpacing(6);
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(title, 17, true), 1);
    if (link) heading->addWidget(link);
    layout->addLayout(heading);
    return layout;
}

QLabel *makeLine(const QString &name, int size, bool muted = false) {
    auto *label = makeRowLabel({}, size, false, muted);
    label->setObjectName(name);
    return label;
}
}  // namespace

DiningPage::DiningPage(BudgetController &controller, DiningPageActions actions)
    : controller_(controller), actions_(std::move(actions)) {
    setObjectName(QStringLiteral("diningPage"));
    auto *layout = makePageLayout(this);

    auto *top = new QHBoxLayout;
    back_ = makeButton(QStringLiteral("← Home"));
    back_->setObjectName(QStringLiteral("diningBack"));
    back_->setProperty("pageBack", true);
    back_->setAccessibleName(QStringLiteral("Back to Home"));
    back_->setFlat(true);
    top->addWidget(back_);
    top->addStretch(1);
    editQuarter_ = makeButton(QStringLiteral("Edit quarter"));
    editQuarter_->setObjectName(QStringLiteral("diningEditQuarter"));
    editQuarter_->setProperty("pageBack", true);
    editQuarter_->setFlat(true);
    top->addWidget(editQuarter_);
    layout->addLayout(top);
    connect(back_, &QPushButton::clicked, this, [this] { actions_.back(); });
    connect(editQuarter_, &QPushButton::clicked, this, [this] { actions_.editQuarter(editQuarter_); });
    auto *backShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    backShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(backShortcut, &QShortcut::activated, this, [this] { actions_.back(); });

    auto *scroll = makeClearScroll(makeContent());
    scroll->setObjectName(QStringLiteral("diningScroll"));
    layout->addWidget(scroll, 1);

    // Pinned below the scrolling cards, so the two things a student does here stay in reach.
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    updateBalance_ = makeButton(QStringLiteral("Update balance"));
    updateBalance_->setObjectName(QStringLiteral("diningUpdateBalance"));
    updateBalance_->setMinimumHeight(44);
    logPurchase_ = makeButton(QStringLiteral("Log purchase"), true);
    logPurchase_->setObjectName(QStringLiteral("diningLogPurchase"));
    logPurchase_->setMinimumHeight(44);
    buttons->addWidget(updateBalance_, 1);
    buttons->addWidget(logPurchase_, 1);
    layout->addLayout(buttons);
    connect(updateBalance_, &QPushButton::clicked, this, [this] { actions_.updateBalance(updateBalance_); });
    connect(logPurchase_, &QPushButton::clicked, this, [this] { actions_.logPurchase(logPurchase_); });
}

QWidget *DiningPage::makeContent() {
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    title_ = makeLabel({}, 23, true);
    title_->setObjectName(QStringLiteral("diningTitle"));
    title_->setTextFormat(Qt::PlainText);
    title_->setWordWrap(true);
    layout->addWidget(title_);
    feedback_ = makeFeedbackLabel(QStringLiteral("diningFeedback"));
    layout->addWidget(feedback_);

    // Points left: the number, its date, the status, and what that allows per day and week.
    auto *pointsCard = new QWidget;
    auto *points = new QVBoxLayout(pointsCard);
    pointsCard->setObjectName(QStringLiteral("diningPointsCard"));
    pointsCard->setProperty("pageCard", true);
    points->setContentsMargins(16, 14, 16, 14);
    points->setSpacing(4);
    // The badge shares the heading's row so the 36 pt amount keeps the card's whole width.
    auto *headingRow = new QHBoxLayout;
    pointsHeading_ = makeLine(QStringLiteral("diningPointsHeading"), 13, true);
    headingRow->addWidget(pointsHeading_, 1);
    statusSlot_ = new QHBoxLayout;
    headingRow->addLayout(statusSlot_);
    points->addLayout(headingRow);
    pointsLeft_ = makeLabel({}, 36, true);
    pointsLeft_->setObjectName(QStringLiteral("diningPointsLeft"));
    points->addWidget(pointsLeft_);
    safePace_ = makeLine(QStringLiteral("diningSafePace"), 12);
    points->addWidget(safePace_);
    setAside_ = makeLine(QStringLiteral("diningSetAside"), 11, true);
    points->addWidget(setAside_);
    layout->addWidget(pointsCard);

    // Pace: points left by day against SCU's line, then what that means at the student's pace.
    auto *paceCard = new QWidget;
    auto *pace = makeCard(paceCard, QStringLiteral("diningPaceCard"), QStringLiteral("Pace"));
    chart_ = new LineChart;
    chart_->setObjectName(QStringLiteral("diningPaceChart"));
    chart_->setAccessibleName(QStringLiteral("Points left against SCU pace"));
    pace->addWidget(chart_);
    yourPace_ = makeLine(QStringLiteral("diningYourPace"), 12);
    pace->addWidget(yourPace_);
    projection_ = makeLine(QStringLiteral("diningProjection"), 12);
    pace->addWidget(projection_);
    layout->addWidget(paceCard);

    headsUpCard_ = new QWidget;
    auto *headsUp = makeCard(headsUpCard_, QStringLiteral("diningHeadsUpCard"), QStringLiteral("Heads up"));
    headsUp_ = makeLine(QStringLiteral("diningHeadsUp"), 12);
    headsUp->addWidget(headsUp_);
    layout->addWidget(headsUpCard_);

    // Dining Plus never expires and is its own balance.
    auto *plusCard = new QWidget;
    addMoney_ = makeButton(QStringLiteral("Add money"));
    addMoney_->setObjectName(QStringLiteral("diningAddMoney"));
    addMoney_->setMinimumHeight(44);
    auto *plus = makeCard(plusCard, QStringLiteral("diningPlusCard"), QStringLiteral("Dining Plus"), addMoney_);
    plusBalance_ = makeLabel({}, 22, true);
    plusBalance_->setObjectName(QStringLiteral("diningPlusBalance"));
    plus->addWidget(plusBalance_);
    layout->addWidget(plusCard);
    connect(addMoney_, &QPushButton::clicked, this, [this] { actions_.addMoney(addMoney_); });

    auto *recentCard = new QWidget;
    auto *recent = makeCard(recentCard, QStringLiteral("diningRecentCard"), QStringLiteral("Recent"));
    auto *rows = new QWidget;
    rows->setObjectName(QStringLiteral("diningRecent"));
    recentRows_ = new QVBoxLayout(rows);
    recentRows_->setContentsMargins(0, 0, 0, 0);
    recentRows_->setSpacing(0);
    recent->addWidget(rows);
    recentEmpty_ = makeLine(QStringLiteral("diningRecentEmpty"), 12, true);
    recentEmpty_->setText(QStringLiteral("Nothing logged yet."));
    recent->addWidget(recentEmpty_);
    layout->addWidget(recentCard);

    // Once the quarter is over, the next one is a tap away.
    nextQuarter_ = makeButton(QStringLiteral("Set up next quarter"), true);
    nextQuarter_->setObjectName(QStringLiteral("diningNextQuarter"));
    nextQuarter_->setMinimumHeight(44);
    layout->addWidget(nextQuarter_);
    connect(nextQuarter_, &QPushButton::clicked, this, [this] { actions_.nextQuarter(nextQuarter_); });
    layout->addStretch(1);
    return content;
}

void DiningPage::refresh() {
    const DiningScreen screen = controller_.diningScreen(QDate::currentDate());
    hasQuarter_ = screen.hasQuarter;
    if (!screen.hasQuarter) return;

    title_->setText(screen.title);
    setUnbrokenDate(pointsHeading_, screen.pointsHeading);
    pointsLeft_->setText(screen.pointsLeft);
    setLabelNegative(pointsLeft_, screen.negative);
    clearRows(statusSlot_);
    statusSlot_->addWidget(Theme::statusBadge(statusFor(screen.status)), 0, Qt::AlignVCenter);
    safePace_->setText(screen.safePace);
    setAside_->setText(screen.setAside);
    setAside_->setVisible(!screen.setAside.isEmpty());

    showChart(screen.chart);
    yourPace_->setText(screen.yourPace);
    yourPace_->setVisible(!screen.yourPace.isEmpty());
    projection_->setText(screen.projection);
    projection_->setVisible(!screen.projection.isEmpty());
    headsUp_->setText(screen.headsUp);
    headsUpCard_->setVisible(!screen.headsUp.isEmpty());

    plusBalance_->setText(screen.diningPlus);
    setLabelNegative(plusBalance_, screen.diningPlusNegative);
    clearRows(recentRows_);
    for (const DiningEntryRow &entry : screen.recent) recentRows_->addWidget(makeRecentRow(entry));
    recentEmpty_->setVisible(screen.recent.isEmpty());

    nextQuarter_->setText(screen.nextQuarter);
    nextQuarter_->setVisible(!screen.nextQuarter.isEmpty());
}

void DiningPage::showChart(const DiningChart &chart) {
    const bool dark = appearanceIsDark();
    LineChartData line;
    line.dayCount = chart.dayCount;
    line.values = chart.values;
    line.reference = 0;
    line.referenceStart = chart.referenceStart;
    line.top = chart.top;
    line.topTick = chart.topTick;
    line.middleTick = chart.middleTick;
    line.bottomTick = QStringLiteral("0");
    line.firstLabel = chart.firstLabel;
    line.lastLabel = chart.lastLabel;
    line.valuesName = QStringLiteral("Points left");
    line.referenceName = QStringLiteral("SCU pace");
    chart_->setColors(chartCategoryColors(dark).at(0), QColor(dark ? "#77777f" : "#9a9aa3"),
                      Theme::gridColor(dark), Theme::mutedColor(dark));
    chart_->setData(line);
}

QWidget *DiningPage::makeRecentRow(const DiningEntryRow &entry) {
    // The Home recent rows' look: a list row with no button fill, inside a divider.
    auto *container = new QWidget;
    container->setProperty("recentExpenseRow", true);
    auto *outer = new QVBoxLayout(container);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *button = new BudgetCard;
    button->setObjectName(QStringLiteral("diningRecentRow"));
    button->setProperty("pageBack", true);
    button->setCursor(Qt::PointingHandCursor);
    button->setAccessibleName(QStringLiteral("%1, %2, %3").arg(entry.title, entry.detail, entry.amount));
    button->setAccessibleDescription(entry.expenseRow >= 0 ? QStringLiteral("Open this purchase.")
                                                           : QStringLiteral("Edit this entry."));
    auto *line = new QHBoxLayout(button);
    line->setContentsMargins(2, 8, 2, 8);
    line->setSpacing(10);
    auto *text = new QVBoxLayout;
    text->setSpacing(2);
    text->addWidget(makeRowLabel(entry.title, 12, false, false));
    text->addWidget(makeRowLabel(entry.detail, 11, false, true));
    line->addLayout(text, 1);
    auto *amount = makeRowLabel(entry.amount, 12, true, false);
    amount->setWordWrap(false);
    amount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    line->addWidget(amount);
    outer->addWidget(button);
    container->setMinimumHeight(qMax(44, line->minimumSize().height()));
    for (auto *child : button->findChildren<QWidget *>())
        child->setAttribute(Qt::WA_TransparentForMouseEvents);
    connect(button, &QPushButton::clicked, this, [this, button, entry] {
        if (entry.expenseRow >= 0) actions_.openExpense(entry.expenseRow);
        else actions_.openEntry(button, entry.row);
    });
    return container;
}

void DiningPage::setMessage(const QString &text, bool isError) {
    setInlineMessage(feedback_, text, isError);
}
