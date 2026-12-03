// The Spending page's two helper widgets: the category bar list (collapsed to six rows with
// a Show all button) and the sideways swipe that moves the period.
#include "doctest.h"

#include "Charts.h"
#include "SpendingWidgets.h"

#include <QApplication>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace {
QVector<CategoryBarRow> sampleRows(int count) {
    static const QStringList names = {"Groceries", "Rent",   "Dining", "Transport", "Fun",
                                      "Health",    "Travel", "Gifts",  "Other"};
    QVector<CategoryBarRow> rows;
    for (int i = 0; i < count; ++i) {
        CategoryBarRow row;
        row.label = names.value(i % names.size());
        row.amount = QStringLiteral("$%1.00").arg(120 - i * 10);
        row.detail = QStringLiteral("%1%").arg(42 - i * 3);
        row.fraction = 1.0 - i * 0.1;
        row.color = QColor(Qt::blue);
        rows.append(row);
    }
    return rows;
}

void process() { QApplication::processEvents(); }

// Sends one mouse event to `target`; `areaPoint` is in the swipe area's coordinates.
void sendMouse(QWidget *area, QWidget *target, QEvent::Type type, const QPoint &areaPoint) {
    const QPointF local = target->mapFrom(area, areaPoint);
    const QPointF global = area->mapToGlobal(areaPoint);
    const bool release = type == QEvent::MouseButtonRelease;
    QMouseEvent event(type, local, global, Qt::LeftButton,
                      release ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &event);
}

void drag(QWidget *area, QWidget *target, const QPoint &from, const QPoint &to) {
    sendMouse(area, target, QEvent::MouseButtonPress, from);
    sendMouse(area, target, QEvent::MouseMove, (from + to) / 2);
    sendMouse(area, target, QEvent::MouseMove, to);
    sendMouse(area, target, QEvent::MouseButtonRelease, to);
    process();
}

// An area with a label (a plain place to start a drag) and a button.
struct SwipeFixture {
    QWidget area;
    QLabel *label;
    QPushButton *button;
    SwipeFixture() {
        auto *layout = new QVBoxLayout(&area);
        label = new QLabel("Period", &area);
        label->setMinimumHeight(60);
        button = new QPushButton("Tap me", &area);
        button->setMinimumHeight(60);
        layout->addWidget(label);
        layout->addWidget(button);
        area.resize(400, 400);
        area.show();
        process();
    }
    QPoint labelCenter() const { return label->geometry().center(); }
    QPoint buttonCenter() const { return button->geometry().center(); }
};

// A scroll area whose content is wider than the view, inside the swipe area.
struct ScrollFixture {
    QWidget area;
    QScrollArea *scroll;
    QWidget *content;
    ScrollFixture() {
        auto *layout = new QVBoxLayout(&area);
        scroll = new QScrollArea(&area);
        content = new QWidget;
        content->setFixedSize(1200, 100);
        scroll->setWidget(content);
        scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        layout->addWidget(scroll);
        area.resize(400, 200);
        area.show();
        process();
    }
    QPoint center() const { return area.mapFromGlobal(content->mapToGlobal(QPoint(200, 50))); }
};
}  // namespace

TEST_CASE("Category bars: keeps the given order and row texts") {
    CategoryBars bars;
    bars.resize(390, 400);
    bars.setRows(sampleRows(3));
    bars.show();
    process();
    REQUIRE(bars.rowCount() == 3);
    CHECK(bars.rowText(0) == "Groceries, $120.00, 42%");
    CHECK(bars.rowText(1) == "Rent, $110.00, 39%");
    CHECK(bars.rowText(2) == "Dining, $100.00, 36%");
}

TEST_CASE("Category bars: shows six rows and Show all (9) when there are nine") {
    CategoryBars bars;
    bars.resize(390, 600);
    bars.setRows(sampleRows(9));
    bars.show();
    process();
    CHECK(bars.rowCount() == 9);
    CHECK(CategoryBars::collapsedRows == 6);
    CHECK_FALSE(bars.expanded());
    CHECK(bars.visibleRowCount() == 6);
    REQUIRE(bars.showAllButton() != nullptr);
    CHECK(bars.showAllButton()->isVisible());
    CHECK(bars.showAllButton()->text() == "Show all (9)");
}

TEST_CASE("Category bars: expanding shows all nine rows and says Show fewer") {
    CategoryBars bars;
    bars.resize(390, 600);
    bars.setRows(sampleRows(9));
    bars.show();
    process();

    bars.showAllButton()->click();
    process();
    CHECK(bars.expanded());
    CHECK(bars.visibleRowCount() == 9);
    CHECK(bars.showAllButton()->text() == "Show fewer");

    bars.showAllButton()->click();
    process();
    CHECK_FALSE(bars.expanded());
    CHECK(bars.visibleRowCount() == 6);
    CHECK(bars.showAllButton()->text() == "Show all (9)");

    bars.setExpanded(true);
    CHECK(bars.visibleRowCount() == 9);
}

TEST_CASE("Category bars: no Show all button with six rows or fewer") {
    CategoryBars bars;
    bars.resize(390, 600);
    bars.show();
    for (int count : {0, 1, 6}) {
        bars.setRows(sampleRows(count));
        process();
        CAPTURE(count);
        CHECK(bars.rowCount() == count);
        CHECK(bars.visibleRowCount() == count);
        REQUIRE(bars.showAllButton() != nullptr);
        CHECK_FALSE(bars.showAllButton()->isVisible());
    }
}

TEST_CASE("Category bars: row widgets are named label, amount, detail") {
    CategoryBars bars;
    bars.resize(390, 400);
    CategoryBarRow row;
    row.label = "Groceries";
    row.amount = "$120.00";
    row.detail = "+$12.00 more";
    row.fraction = 0.5;
    row.color = QColor(Qt::red);
    CategoryBarRow fresh = row;
    fresh.label = "Gifts";
    fresh.amount = "$3.00";
    fresh.detail = "New";
    bars.setRows({row, fresh});
    bars.show();
    process();
    REQUIRE(bars.rowWidget(0) != nullptr);
    CHECK(bars.rowWidget(0)->accessibleName() == "Groceries, $120.00, +$12.00 more");
    CHECK(bars.rowWidget(1)->accessibleName() == "Gifts, $3.00, New");
    CHECK(bars.rowText(1) == bars.rowWidget(1)->accessibleName());
}

TEST_CASE("Category bars: setRows again replaces the rows") {
    CategoryBars bars;
    bars.resize(390, 600);
    bars.setRows(sampleRows(9));
    bars.show();
    process();
    bars.setRows(sampleRows(2));
    process();
    CHECK(bars.rowCount() == 2);
    CHECK(bars.visibleRowCount() == 2);
    CHECK(bars.rowText(0) == "Groceries, $120.00, 42%");
    CHECK_FALSE(bars.showAllButton()->isVisible());
}

TEST_CASE("Period swipe: dragging left 100px moves to the later period") {
    SwipeFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> spy;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { spy.append(m); });
    const QPoint from = f.labelCenter();
    drag(&f.area, f.label, from, from + QPoint(-100, 0));
    REQUIRE(spy.size() == 1);
    CHECK(spy.at(0) == 1);
}

TEST_CASE("Period swipe: dragging right 100px moves to the earlier period") {
    SwipeFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> spy;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { spy.append(m); });
    const QPoint from = f.labelCenter();
    drag(&f.area, f.label, from, from + QPoint(100, 0));
    REQUIRE(spy.size() == 1);
    CHECK(spy.at(0) == -1);
}

TEST_CASE("Period swipe: a mostly vertical drag emits nothing") {
    SwipeFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> spy;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { spy.append(m); });
    const QPoint from = f.labelCenter();
    drag(&f.area, f.label, from, from + QPoint(60, 100));  // sideways is under 2x vertical
    CHECK(spy.size() == 0);
}

TEST_CASE("Period swipe: a drag shorter than 48px emits nothing") {
    SwipeFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> spy;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { spy.append(m); });
    CHECK(PeriodSwipe::threshold == 48);
    const QPoint from = f.labelCenter();
    drag(&f.area, f.label, from, from + QPoint(-47, 0));
    CHECK(spy.size() == 0);
}

TEST_CASE("Period swipe: a drag that starts on a button swipes without clicking it") {
    SwipeFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> swiped;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { swiped.append(m); });
    int clicked = 0;
    QObject::connect(f.button, &QPushButton::clicked, [&] { ++clicked; });
    const QPoint from = f.buttonCenter();
    drag(&f.area, f.button, from, from + QPoint(-100, 0));
    CHECK(swiped.size() == 1);
    CHECK(clicked == 0);
}

TEST_CASE("Period swipe: a plain click on a button still clicks it") {
    SwipeFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> swiped;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { swiped.append(m); });
    int clicked = 0;
    QObject::connect(f.button, &QPushButton::clicked, [&] { ++clicked; });
    const QPoint at = f.buttonCenter();
    sendMouse(&f.area, f.button, QEvent::MouseButtonPress, at);
    sendMouse(&f.area, f.button, QEvent::MouseButtonRelease, at);
    process();
    CHECK(clicked == 1);
    CHECK(swiped.size() == 0);
}

TEST_CASE("Period swipe: a short drag on a button still clicks it") {
    SwipeFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> swiped;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { swiped.append(m); });
    int clicked = 0;
    QObject::connect(f.button, &QPushButton::clicked, [&] { ++clicked; });
    const QPoint from = f.buttonCenter();
    drag(&f.area, f.button, from, from + QPoint(10, 0));
    CHECK(clicked == 1);
    CHECK(swiped.size() == 0);
}

TEST_CASE("Period swipe: a widget added after construction is watched too") {
    SwipeFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> swiped;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { swiped.append(m); });

    auto *late = new QPushButton("Late", &f.area);
    late->setGeometry(20, 300, 200, 50);
    late->show();
    int clicked = 0;
    QObject::connect(late, &QPushButton::clicked, [&] { ++clicked; });
    process();

    const QPoint from = late->geometry().center();
    drag(&f.area, late, from, from + QPoint(100, 0));
    REQUIRE(swiped.size() == 1);
    CHECK(swiped.at(0) == -1);
    CHECK(clicked == 0);
}

TEST_CASE("Period swipe: a drag in a scroll area that can still scroll that way is left alone") {
    ScrollFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> spy;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { spy.append(m); });
    REQUIRE(f.scroll->horizontalScrollBar()->maximum() > 0);
    f.scroll->horizontalScrollBar()->setValue(f.scroll->horizontalScrollBar()->maximum() / 2);
    process();
    const QPoint from = f.center();
    const int mid = f.scroll->horizontalScrollBar()->value();
    drag(&f.area, f.content, from, from + QPoint(-100, 0));  // can scroll further right
    CHECK(spy.size() == 0);
    CHECK(f.scroll->horizontalScrollBar()->value() == mid + 100);
    drag(&f.area, f.content, f.center(), f.center() + QPoint(100, 0));  // and back left
    CHECK(spy.size() == 0);
    CHECK(f.scroll->horizontalScrollBar()->value() == mid);
}

TEST_CASE("Period swipe: a drag in a scroll area already at that edge swipes") {
    ScrollFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> spy;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { spy.append(m); });
    f.scroll->horizontalScrollBar()->setValue(0);
    process();
    const QPoint from = f.center();
    drag(&f.area, f.content, from, from + QPoint(100, 0));  // already at the left edge
    REQUIRE(spy.size() == 1);
    CHECK(spy.at(0) == -1);

    f.scroll->horizontalScrollBar()->setValue(f.scroll->horizontalScrollBar()->maximum());
    process();
    drag(&f.area, f.content, f.center(), f.center() + QPoint(-100, 0));  // at the right edge
    REQUIRE(spy.size() == 2);
    CHECK(spy.at(1) == 1);
}

namespace {
QPoint areaPointOf(const QWidget *area, QWidget *w) {
    return area->mapFromGlobal(w->mapToGlobal(w->rect().center()));
}

// One trackpad wheel event with a pixel delta, sent to `target`; returns whether it was accepted.
bool sendWheel(QWidget *target, int dx, int dy, Qt::ScrollPhase phase) {
    const QPointF local = target->rect().center();
    const QPointF global = target->mapToGlobal(target->rect().center());
    QWheelEvent event(local, global, QPoint(dx, dy), QPoint(dx, dy), Qt::NoButton,
                      Qt::NoModifier, phase, false);
    event.setAccepted(false);
    QApplication::sendEvent(target, &event);
    return event.isAccepted();
}

void wheelGesture(QWidget *target, int dx, int dy, int events) {
    for (int i = 0; i < events; ++i) {
        const Qt::ScrollPhase phase = i == 0 ? Qt::ScrollBegin
                                      : i == events - 1 ? Qt::ScrollEnd : Qt::ScrollUpdate;
        sendWheel(target, dx, dy, phase);
    }
    process();
}
}  // namespace

TEST_CASE("Period swipe: a right drag on a button in a scroll area at its maximum scrolls it back") {
    ScrollFixture f;
    auto *inner = new QPushButton("Bar", f.content);
    inner->setGeometry(100, 20, 200, 50);
    inner->show();
    PeriodSwipe swipe(&f.area);
    QVector<int> spy;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { spy.append(m); });
    int clicked = 0;
    QObject::connect(inner, &QPushButton::clicked, [&] { ++clicked; });
    QScrollBar *bar = f.scroll->horizontalScrollBar();
    bar->setValue(bar->maximum());
    process();
    const int before = bar->value();
    REQUIRE(before > 100);
    const QPoint from = areaPointOf(&f.area, inner);
    drag(&f.area, inner, from, from + QPoint(100, 0));
    CHECK(spy.size() == 0);
    CHECK(clicked == 0);
    CHECK(bar->value() == before - 100);
}

TEST_CASE("Period swipe: a left drag in a scroll area near its maximum scrolls only to the end") {
    ScrollFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> spy;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { spy.append(m); });
    QScrollBar *bar = f.scroll->horizontalScrollBar();
    bar->setValue(bar->maximum() - 30);
    process();
    drag(&f.area, f.content, f.center(), f.center() + QPoint(-100, 0));
    CHECK(spy.size() == 0);
    CHECK(bar->value() == bar->maximum());
}

TEST_CASE("Period swipe: a right drag in a scroll area already at its minimum swipes earlier") {
    ScrollFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> spy;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { spy.append(m); });
    f.scroll->horizontalScrollBar()->setValue(0);
    process();
    drag(&f.area, f.content, f.center(), f.center() + QPoint(100, 0));
    REQUIRE(spy.size() == 1);
    CHECK(spy.at(0) == -1);
    CHECK(f.scroll->horizontalScrollBar()->value() == 0);
}

TEST_CASE("Period swipe: a sideways wheel gesture over a non-scrolling area swipes exactly once") {
    SwipeFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> spy;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { spy.append(m); });
    wheelGesture(f.label, 20, 0, 6);  // 120 px in total, in one gesture
    REQUIRE(spy.size() == 1);
    CHECK(spy.at(0) == -1);  // content moving right is the earlier period
    wheelGesture(f.label, -20, 0, 6);
    REQUIRE(spy.size() == 2);
    CHECK(spy.at(1) == 1);
}

TEST_CASE("Period swipe: a sideways wheel gesture below the threshold emits nothing") {
    SwipeFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> spy;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { spy.append(m); });
    wheelGesture(f.label, -10, 0, 4);  // 40 px
    CHECK(spy.size() == 0);
}

TEST_CASE("Period swipe: vertical wheel events emit nothing and are not consumed") {
    SwipeFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> spy;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { spy.append(m); });
    for (int i = 0; i < 6; ++i) {
        // Nothing else handles it, so an accepted event would mean the swipe filter ate it.
        CHECK_FALSE(sendWheel(f.label, 0, 30, i == 0 ? Qt::ScrollBegin : Qt::ScrollUpdate));
    }
    process();
    CHECK(spy.size() == 0);
}

TEST_CASE("Period swipe: a sideways wheel gesture over a scroll area that can still scroll is left alone") {
    ScrollFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> spy;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { spy.append(m); });
    QScrollBar *bar = f.scroll->horizontalScrollBar();
    bar->setValue(bar->maximum() / 2);
    process();
    wheelGesture(f.content, 20, 0, 6);
    CHECK(spy.size() == 0);
    wheelGesture(f.content, -20, 0, 6);
    CHECK(spy.size() == 0);
}

TEST_CASE("Period swipe: overflowing bar chart bars scroll, then swipe") {
    QWidget card;
    auto *layout = new QVBoxLayout(&card);
    auto *chart = new BarChart(&card);
    layout->addWidget(chart);
    BarChartData data;
    for (int i = 0; i < 12; ++i) {
        BarGroup group;
        group.label = QStringLiteral("M%1").arg(i);
        BarValue value;
        value.fraction = 0.1 + 0.07 * i;
        value.amount = QStringLiteral("$%1.00").arg(10 + i);
        group.values.append(value);
        data.groups.append(group);
    }
    data.topTick = QStringLiteral("$100");
    data.middleTick = QStringLiteral("$50");
    chart->setData(data);
    chart->setColors({QColor(Qt::blue)}, QColor(Qt::gray), QColor(Qt::gray));
    card.resize(320, 300);
    card.show();
    process();
    process();

    PeriodSwipe swipe(&card);
    QVector<int> swipes;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { swipes.append(m); });
    QVector<int> selected;
    QObject::connect(chart, &BarChart::groupSelected, [&](int i) { selected.append(i); });

    auto *scroll = chart->findChild<QScrollArea *>("barChartScroll");
    REQUIRE(scroll);
    QScrollBar *bar = scroll->horizontalScrollBar();
    REQUIRE(bar->maximum() > 0);
    CHECK(bar->value() == bar->maximum());

    QPushButton *button = chart->groupButton(10);
    REQUIRE(button);
    int drags = 0;
    while (bar->value() > bar->minimum() && drags < 20) {
        const int before = bar->value();
        const QPoint from = areaPointOf(&card, button);
        drag(&card, button, from, from + QPoint(100, 0));
        ++drags;
        CHECK(bar->value() < before);
        CHECK(swipes.isEmpty());
        CHECK(selected.isEmpty());
    }
    REQUIRE(bar->value() == bar->minimum());

    const QPoint from = areaPointOf(&card, button);
    drag(&card, button, from, from + QPoint(100, 0));
    REQUIRE(swipes.size() == 1);
    CHECK(swipes.at(0) == -1);
    CHECK(selected.isEmpty());
}

TEST_CASE("Period swipe: a wheel gesture that scrolls the bars to the edge doesn't also swipe") {
    ScrollFixture f;
    PeriodSwipe swipe(&f.area);
    QVector<int> spy;
    QObject::connect(&swipe, &PeriodSwipe::swiped, [&](int m) { spy.append(m); });
    QScrollBar *bar = f.scroll->horizontalScrollBar();
    bar->setValue(30);
    process();
    REQUIRE(bar->value() == 30);
    // The viewport is where a real wheel event lands; the scroll area moves the bar by half
    // of each 20 px event. 8 events to the right: the first few scroll the area to 0, the
    // rest arrive in the same gesture with nothing left to scroll.
    QWidget *viewport = f.scroll->viewport();
    wheelGesture(viewport, 20, 0, 8);
    CHECK(bar->value() == bar->minimum());
    CHECK(spy.size() == 0);
    // A new gesture over the same area at its edge swipes once.
    wheelGesture(viewport, 20, 0, 4);  // 80 px
    REQUIRE(spy.size() == 1);
    CHECK(spy.at(0) == -1);
}
