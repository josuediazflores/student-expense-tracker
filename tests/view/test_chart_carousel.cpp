// The graph card: one graph at a time, moved by swipe, arrows, or dots, with one starred
// graph that shows first.
#include "doctest.h"

#include "ChartCarousel.h"
#include "Charts.h"

#include <QAbstractButton>
#include <QApplication>
#include <QElapsedTimer>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>

namespace {
struct Card {
    ChartCarousel carousel;
    QVector<QWidget *> charts;

    explicit Card(int graphs = 3) {
        carousel.setAnimated(false);
        carousel.resize(390, 300);
        const QStringList ids{"weekly", "income", "categories", "budget"};
        for (int i = 0; i < graphs; ++i) {
            auto *chart = new QWidget;
            chart->setMinimumHeight(160);
            charts.append(chart);
            carousel.addChart(ids.at(i), QStringLiteral("Graph %1").arg(i + 1), chart);
        }
        carousel.show();
        QApplication::processEvents();
    }

    QToolButton *button(const char *name) { return carousel.findChild<QToolButton *>(name); }
    QString title() { return carousel.findChild<QLabel *>("chartCarouselTitle")->text(); }
    QList<QAbstractButton *> dots() {
        QList<QAbstractButton *> found;
        for (QAbstractButton *button : carousel.findChildren<QAbstractButton *>())
            if (!qobject_cast<QToolButton *>(button) && !qobject_cast<QPushButton *>(button))
                found.append(button);
        return found;
    }
};

// global is where the pointer is on screen; by default, the local point's spot right now.
// time is the event's timestamp in ms; 0 leaves it unset, like a synthetic event.
void mouse(QWidget *target, QEvent::Type type, const QPoint &local, QPoint global = {},
           quint64 time = 0) {
    if (global.isNull()) global = target->mapToGlobal(local);
    QMouseEvent event(type, QPointF(local), QPointF(global), Qt::LeftButton,
                      type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                      Qt::NoModifier);
    if (time) event.setTimestamp(time);
    QApplication::sendEvent(target, &event);
}

// A drag of dx pixels in four even steps that takes ms milliseconds from press to release.
void timedDrag(QWidget *target, int dx, quint64 ms) {
    const QPoint start(target->width() / 2, target->height() / 2);
    // The graph slides under the pointer, so the screen position is fixed at the press.
    const QPoint origin = target->mapToGlobal(start);
    const quint64 t0 = 1000;
    mouse(target, QEvent::MouseButtonPress, start, origin, t0);
    for (int step = 1; step <= 4; ++step) {
        const QPoint moved(dx * step / 4, 0);
        mouse(target, QEvent::MouseMove, start + moved, origin + moved, t0 + ms * step / 4);
    }
    mouse(target, QEvent::MouseButtonRelease, start + QPoint(dx, 0), origin + QPoint(dx, 0),
          t0 + ms);
}

void waitMs(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) QApplication::processEvents(QEventLoop::AllEvents, 5);
}

// Drags across target by dx pixels in a few steps, with no speed, so only the distance
// decides.
void drag(QWidget *target, int dx) { timedDrag(target, dx, 0); }

void swipe(QWidget *target, int dx, int dy = 0, Qt::ScrollPhase phase = Qt::ScrollUpdate,
           quint64 time = 0) {
    const QPointF at(target->width() / 2.0, target->height() / 2.0);
    QWheelEvent event(at, target->mapToGlobal(at), QPoint(dx, dy), QPoint(dx * 2, dy * 2),
                      Qt::NoButton, Qt::NoModifier, phase, false);
    if (time) event.setTimestamp(time);
    QApplication::sendEvent(target, &event);
}

// A carousel whose middle graph is a 12-month bar chart too wide for the card.
struct MonthsCard {
    ChartCarousel carousel;
    BarChart *bars = new BarChart;
    QScrollBar *scroll = nullptr;

    MonthsCard() {
        carousel.setAnimated(false);
        carousel.resize(300, 300);
        BarChartData data;
        data.seriesNames = {"Income", "Spent"};
        data.topTick = "$10";
        data.middleTick = "$5";
        for (int i = 0; i < 12; ++i)
            data.groups.append({QString::number(i), {{0.5, "$5"}, {0.4, "$4"}}});
        bars->setData(data);
        carousel.addChart("first", "First", new QWidget);
        carousel.addChart("months", "Months", bars);
        carousel.addChart("last", "Last", new QWidget);
        carousel.next();
        carousel.show();
        QApplication::processEvents();
        scroll = bars->findChild<QScrollArea *>("barChartScroll")->horizontalScrollBar();
    }
};
}  // namespace

TEST_CASE("Graph card: starts on the first graph with its title") {
    Card card;
    CHECK(card.carousel.count() == 3);
    CHECK(card.carousel.currentIndex() == 0);
    CHECK(card.title() == "Graph 1");
    CHECK(card.carousel.accessibleDescription() == "Graph 1 of 3: Graph 1");
}

TEST_CASE("Graph card: the arrows step through the graphs and stop at the ends") {
    Card card;
    int changes = 0;
    QObject::connect(&card.carousel, &ChartCarousel::currentChanged, [&] { ++changes; });
    QToolButton *previous = card.button("chartPrevious");
    QToolButton *next = card.button("chartNext");
    REQUIRE(previous != nullptr);
    REQUIRE(next != nullptr);
    CHECK_FALSE(previous->isEnabled());
    CHECK(next->isEnabled());

    next->click();
    CHECK(card.carousel.currentIndex() == 1);
    CHECK(card.title() == "Graph 2");
    next->click();
    CHECK(card.carousel.currentIndex() == 2);
    CHECK_FALSE(next->isEnabled());
    card.carousel.next();
    CHECK(card.carousel.currentIndex() == 2);
    previous->click();
    CHECK(card.carousel.currentIndex() == 1);
    CHECK(changes == 3);
}

TEST_CASE("Graph card: the shown graph fills the card and the others sit off to the side") {
    Card card;
    const auto onScreen = [&](int i) {
        const QRect shown = card.charts.at(i)->geometry().translated(
            card.charts.at(i)->parentWidget()->pos());
        return shown.left() == 0;
    };
    CHECK(onScreen(0));
    CHECK_FALSE(onScreen(1));
    card.carousel.next();
    CHECK(onScreen(1));
    CHECK_FALSE(onScreen(0));
}

TEST_CASE("Graph card: the viewport fits the visible graph after a slide") {
    ChartCarousel carousel;
    auto *shortGraph = new QWidget;
    shortGraph->setMinimumHeight(150);
    carousel.addChart("short", "Weekly", shortGraph);
    auto *tallGraph = new QWidget;
    tallGraph->setMinimumHeight(240);
    carousel.addChart("tall", "Pace", tallGraph);
    carousel.resize(390, 300);
    carousel.show();
    QApplication::processEvents();

    auto *viewport = carousel.findChild<QWidget *>("chartCarouselViewport");
    REQUIRE(viewport != nullptr);
    CHECK(viewport->height() == 150);

    carousel.next();
    QApplication::processEvents();
    CHECK(viewport->height() == 240);
    waitMs(750);
    CHECK(tallGraph->mapTo(viewport, QPoint()).x() == 0);

    carousel.previous();
    CHECK(viewport->height() == 240);
    waitMs(750);
    CHECK(viewport->height() == 150);
    CHECK(shortGraph->mapTo(viewport, QPoint()).x() == 0);
}

TEST_CASE("Graph card: one dot per graph, and a dot jumps to its graph") {
    Card card;
    const auto dots = card.dots();
    REQUIRE(dots.size() == 3);
    CHECK(dots.at(2)->accessibleName() == "Graph 3 of 3: Graph 3");
    dots.at(2)->click();
    CHECK(card.carousel.currentIndex() == 2);
}

TEST_CASE("Graph card: with one graph there are no arrows, dots, or star") {
    Card card(1);
    CHECK_FALSE(card.button("chartPrevious")->isVisible());
    CHECK_FALSE(card.button("chartNext")->isVisible());
    CHECK_FALSE(card.button("chartDefaultStar")->isVisible());
}

TEST_CASE("Graph card: the star makes the shown graph the only default") {
    Card card;
    QStringList saved;
    QObject::connect(&card.carousel, &ChartCarousel::defaultChanged,
                     [&](const QString &id) { saved.append(id); });
    QToolButton *star = card.button("chartDefaultStar");
    REQUIRE(star != nullptr);
    CHECK(star->text() == "☆");

    card.carousel.next();
    star->click();
    CHECK(card.carousel.defaultId() == "income");
    CHECK(star->text() == "★");

    // Starring another graph moves the star; the first loses it.
    card.carousel.next();
    CHECK(star->text() == "☆");
    star->click();
    CHECK(card.carousel.defaultId() == "categories");
    card.carousel.previous();
    CHECK(star->text() == "☆");

    // Starring the default again clears it.
    card.carousel.next();
    star->click();
    CHECK(card.carousel.defaultId().isEmpty());
    CHECK(saved == QStringList{"income", "categories", ""});
}

TEST_CASE("Graph card: a saved default shows first, without the slide or a save") {
    Card card;
    int saves = 0;
    QObject::connect(&card.carousel, &ChartCarousel::defaultChanged, [&] { ++saves; });
    card.carousel.setDefaultId("categories");
    card.carousel.showDefault();
    CHECK(card.carousel.currentIndex() == 2);
    CHECK(card.button("chartDefaultStar")->text() == "★");
    CHECK(saves == 0);

    // A default that no longer exists falls back to the first graph.
    card.carousel.setDefaultId("removed");
    card.carousel.showDefault();
    CHECK(card.carousel.currentIndex() == 0);
}

TEST_CASE("Graph card: a long enough drag swipes, a short one springs back") {
    Card card;
    QWidget *chart = card.charts.at(0);
    drag(chart, -card.carousel.width() / 2);
    CHECK(card.carousel.currentIndex() == 1);

    drag(card.charts.at(1), card.carousel.width() / 10);
    CHECK(card.carousel.currentIndex() == 1);

    drag(card.charts.at(1), card.carousel.width() / 2);
    CHECK(card.carousel.currentIndex() == 0);

    // Past the first graph there is nothing to swipe to.
    drag(card.charts.at(0), card.carousel.width() / 2);
    CHECK(card.carousel.currentIndex() == 0);
}

TEST_CASE("Graph card: swiping across a bar doesn't also tap it") {
    ChartCarousel carousel;
    carousel.setAnimated(false);
    carousel.resize(390, 300);
    auto *bars = new BarChart;
    BarChartData data;
    data.seriesNames = {"Spent"};
    data.topTick = "$10";
    data.middleTick = "$5";
    data.groups = {{"A", {{1, "$10.00"}}}, {"B", {{0.5, "$5.00"}}}};
    bars->setData(data);
    carousel.addChart("weekly", "Weekly", bars);
    carousel.addChart("other", "Other", new QWidget);
    carousel.show();
    QApplication::processEvents();
    int taps = 0;
    QObject::connect(bars, &BarChart::groupSelected, [&] { ++taps; });

    QPushButton *bar = bars->groupButton(0);
    REQUIRE(bar != nullptr);
    drag(bar, -carousel.width() / 2);
    CHECK(carousel.currentIndex() == 1);
    CHECK(taps == 0);
    CHECK_FALSE(bar->isDown());

    // A plain tap still taps.
    carousel.previous();
    mouse(bar, QEvent::MouseButtonPress, QPoint(5, 5));
    mouse(bar, QEvent::MouseButtonRelease, QPoint(5, 5));
    CHECK(taps == 1);
}

TEST_CASE("Graph card: a sideways trackpad swipe moves one graph; an up-down one doesn't") {
    Card card;
    swipe(card.charts.at(0), 0, -120);
    CHECK(card.carousel.currentIndex() == 0);
    swipe(card.charts.at(0), -80);
    CHECK(card.carousel.currentIndex() == 1);
    // Momentum right after doesn't skip ahead.
    swipe(card.charts.at(1), -80);
    CHECK(card.carousel.currentIndex() == 1);
}

TEST_CASE("Graph card: a bar chart that can still scroll takes the trackpad swipe first") {
    MonthsCard card;
    QWidget *viewport = card.bars->findChild<QScrollArea *>("barChartScroll")->viewport();
    REQUIRE(card.scroll->value() == card.scroll->maximum());

    // At the newest month, swiping toward older months scrolls the bars, not the card.
    swipe(viewport, 80);
    CHECK(card.carousel.currentIndex() == 1);
    CHECK(card.scroll->value() < card.scroll->maximum());
    // Back at the newest month, swiping the other way moves to the next graph.
    card.scroll->setValue(card.scroll->maximum());
    swipe(viewport, -80);
    CHECK(card.carousel.currentIndex() == 2);
}

TEST_CASE("Graph card: a quick short flick turns the page; the same slow drag doesn't") {
    Card card;
    // 60px is under the quarter-width a plain drag needs on a 390px card.
    timedDrag(card.charts.at(0), -60, 40);
    CHECK(card.carousel.currentIndex() == 1);
    timedDrag(card.charts.at(1), -60, 2000);
    CHECK(card.carousel.currentIndex() == 1);
    // A flick back the other way returns.
    timedDrag(card.charts.at(1), 60, 40);
    CHECK(card.carousel.currentIndex() == 0);
}

TEST_CASE("Graph card: catching a graph mid-slide holds it where it is, without a jump") {
    Card card;
    card.carousel.setAnimated(true);
    QWidget *strip = card.charts.at(0)->parentWidget();
    card.carousel.next();
    waitMs(40);
    int caught = strip->x();
    // Still on the way: neither where it started nor where it is going.
    REQUIRE(caught < 0);
    REQUIRE(caught > -card.carousel.width());

    QWidget *chart = card.charts.at(1);
    const QPoint start(chart->width() / 2, chart->height() / 2);
    const QPoint origin = chart->mapToGlobal(start);
    mouse(chart, QEvent::MouseButtonPress, start, origin);
    // The press stops it where it is.
    caught = strip->x();
    CHECK(caught < 0);
    CHECK(caught > -card.carousel.width());
    waitMs(40);
    CHECK(strip->x() == caught);
    // Past the 10px that make it a swipe, it follows the finger from there.
    mouse(chart, QEvent::MouseMove, start + QPoint(30, 0), origin + QPoint(30, 0));
    CHECK(std::abs(strip->x() - (caught + 20)) <= 1);
    mouse(chart, QEvent::MouseButtonRelease, start + QPoint(30, 0), origin + QPoint(30, 0));
}

TEST_CASE("Graph card: the slide settles exactly on the graph") {
    Card card;
    card.carousel.setAnimated(true);
    QWidget *strip = card.charts.at(0)->parentWidget();
    card.carousel.next();
    waitMs(1600);
    CHECK(strip->x() == -card.carousel.width());
}

TEST_CASE("Graph card: past the first graph the card stretches less than the finger moves") {
    Card card;
    QWidget *strip = card.charts.at(0)->parentWidget();
    QWidget *chart = card.charts.at(0);
    const QPoint start(chart->width() / 2, chart->height() / 2);
    const QPoint origin = chart->mapToGlobal(start);
    mouse(chart, QEvent::MouseButtonPress, start, origin);
    mouse(chart, QEvent::MouseMove, start + QPoint(100, 0), origin + QPoint(100, 0));
    const int small = strip->x();
    mouse(chart, QEvent::MouseMove, start + QPoint(200, 0), origin + QPoint(200, 0));
    const int large = strip->x();
    CHECK(small > 0);
    CHECK(small < 100);
    // Each extra pixel of finger moves the card less than the last.
    CHECK(large - small < small);
    mouse(chart, QEvent::MouseButtonRelease, start + QPoint(200, 0), origin + QPoint(200, 0));
    CHECK(strip->x() == 0);
}

TEST_CASE("Graph card: the dot for the shown graph is the highlighted one") {
    Card card;
    card.carousel.setColors(QColor("#ff0000"), QColor("#00ff00"), QColor("#60606b"));
    const auto dotColor = [&](int i) {
        QAbstractButton *dot = card.dots().at(i);
        const QImage image = dot->grab().toImage();
        return image.pixelColor(image.width() / 2, image.height() / 2);
    };
    // The highlighted dot is also larger: 8px across against 6px.
    const auto dotWidth = [&](int i) {
        const QImage image = card.dots().at(i)->grab().toImage();
        int width = 0;
        for (int x = 0; x < image.width(); ++x)
            if (image.pixelColor(x, image.height() / 2).alpha() == 255 &&
                image.pixelColor(x, image.height() / 2) != image.pixelColor(0, 0))
                ++width;
        return width;
    };
    for (int shown : {0, 2}) {
        card.carousel.setCurrentIndex(shown);
        for (int i = 0; i < 3; ++i) {
            CAPTURE(shown);
            CAPTURE(i);
            CHECK(dotColor(i) == QColor(i == shown ? "#ff0000" : "#00ff00"));
        }
        CHECK(dotWidth(shown) > dotWidth(shown == 0 ? 1 : 0));
    }
}

TEST_CASE("Graph card: dragging a bar chart that can scroll scrolls its months first") {
    MonthsCard card;
    REQUIRE(card.scroll->value() == card.scroll->maximum());
    const int newest = card.scroll->value();
    // Dragging right, toward older months, moves the bars and keeps the card where it is.
    drag(card.bars->groupButton(11), 100);
    CHECK(card.carousel.currentIndex() == 1);
    CHECK(card.scroll->value() < newest);
    // Back at the newest month, dragging left turns to the next graph.
    card.scroll->setValue(card.scroll->maximum());
    drag(card.bars->groupButton(11), -150);
    CHECK(card.carousel.currentIndex() == 2);
}

TEST_CASE("Graph card: one trackpad flick, momentum and all, turns one page") {
    Card card(4);
    quint64 t = 1000;
    swipe(card.charts.at(0), -30, 0, Qt::ScrollBegin, t);
    for (int i = 0; i < 4; ++i) swipe(card.charts.at(0), -40, 0, Qt::ScrollUpdate, t += 16);
    swipe(card.charts.at(0), 0, 0, Qt::ScrollEnd, t += 16);
    // macOS keeps sending the flick's momentum, well past the old 400ms pause.
    for (int speed = 120; speed > 0; speed -= 4)
        swipe(card.charts.at(1), -speed, 0, Qt::ScrollMomentum, t += 16);
    CHECK(card.carousel.currentIndex() == 1);
    // The next gesture turns the next page.
    swipe(card.charts.at(1), -30, 0, Qt::ScrollBegin, t += 300);
    swipe(card.charts.at(1), -40, 0, Qt::ScrollUpdate, t += 16);
    CHECK(card.carousel.currentIndex() == 2);
}

TEST_CASE("Graph card: a long title wraps instead of widening the card") {
    ChartCarousel carousel;
    carousel.addChart("a", "Spending by category this semester so far, week by week", new QWidget);
    carousel.addChart("b", "Short", new QWidget);
    carousel.resize(375, 300);
    carousel.show();
    QApplication::processEvents();
    CHECK(carousel.minimumSizeHint().width() <= 375);
    CHECK(carousel.width() == 375);
    auto *title = carousel.findChild<QLabel *>("chartCarouselTitle");
    REQUIRE(title != nullptr);
    const QString full = "Spending by category this semester so far, week by week";
    CHECK(title->text() == full);
    CHECK(title->wordWrap());
    CHECK(title->width() <= carousel.width());
    // Nothing is clipped: the label is tall enough for the whole wrapped title, and it did wrap.
    CHECK(title->height() >= title->heightForWidth(title->width()));
    CHECK(title->height() > title->fontMetrics().lineSpacing());
    CHECK(title->accessibleName() == full);
}

TEST_CASE("Graph card: swiping across a ring doesn't also select a slice") {
    ChartCarousel carousel;
    carousel.setAnimated(false);
    carousel.resize(390, 300);
    auto *ring = new RingChart;
    ring->setSlices({{3, "Food", "$30.00"}, {1, "Fun", "$10.00"}});
    carousel.addChart("ring", "Ring", ring);
    carousel.addChart("other", "Other", new QWidget);
    carousel.show();
    QApplication::processEvents();
    int selections = 0;
    QObject::connect(ring, &RingChart::sliceSelected, [&] { ++selections; });

    // Start the drag on the ring itself, over the first slice.
    const auto [from, to] = ring->sliceSpan(0);
    const double angle = qDegreesToRadians((from + to) / 2);
    const QRect box = ring->rect();
    const double radius = qMin(box.width(), box.height()) / 2.0 - 12;
    const QPoint onSlice(box.center().x() + int(radius * std::sin(angle)),
                         box.center().y() - int(radius * std::cos(angle)));
    REQUIRE(ring->sliceAt(onSlice) == 0);
    const QPoint origin = ring->mapToGlobal(onSlice);
    mouse(ring, QEvent::MouseButtonPress, onSlice, origin);
    for (int step = 1; step <= 4; ++step) {
        const QPoint moved(-50 * step, 0);
        mouse(ring, QEvent::MouseMove, onSlice + moved, origin + moved);
    }
    mouse(ring, QEvent::MouseButtonRelease, onSlice + QPoint(-200, 0), origin + QPoint(-200, 0));
    CHECK(carousel.currentIndex() == 1);
    CHECK(selections == 0);
    CHECK(ring->selectedSlice() == -1);

    // A plain tap on the slice still selects it.
    carousel.previous();
    mouse(ring, QEvent::MouseButtonPress, onSlice);
    mouse(ring, QEvent::MouseButtonRelease, onSlice);
    CHECK(selections == 1);
    CHECK(ring->selectedSlice() == 0);
}

TEST_CASE("Graph card: fits a graph that hides a part, without leaving a gap") {
    ChartCarousel carousel;
    carousel.setAnimated(false);
    carousel.resize(390, 400);
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    auto *chart = new QWidget;
    chart->setMinimumHeight(200);
    layout->addWidget(chart);
    layout->addWidget(new QLabel(QStringLiteral("No spending yet.")));
    carousel.addChart(QStringLiteral("weekly"), QStringLiteral("Weekly"), page);
    carousel.show();
    QApplication::processEvents();
    auto *viewport = carousel.findChild<QWidget *>("chartCarouselViewport");
    const int full = viewport->height();
    CHECK(full >= 200);

    chart->hide();
    QApplication::processEvents();
    CHECK(viewport->height() < full - 150);

    chart->show();
    QApplication::processEvents();
    CHECK(viewport->height() == full);
}

TEST_CASE("Graph card: removing a graph keeps the one showing and renumbers the dots") {
    Card card(4);
    card.carousel.setCurrentIndex(2);
    card.carousel.removeChart(QStringLiteral("income"));
    CHECK(card.carousel.count() == 3);
    CHECK(card.carousel.currentId() == QStringLiteral("categories"));
    CHECK(card.title() == QStringLiteral("Graph 3"));
    REQUIRE(card.dots().size() == 3);
    card.dots().at(0)->click();
    CHECK(card.carousel.currentId() == QStringLiteral("weekly"));
    card.dots().at(1)->click();
    CHECK(card.carousel.currentId() == QStringLiteral("categories"));
    CHECK_FALSE(card.carousel.hasChart(QStringLiteral("income")));
}

TEST_CASE("Graph card: removing the graph showing moves to the one before, and down to one hides the chrome") {
    Card card(2);
    card.carousel.setCurrentIndex(1);
    card.carousel.removeChart(QStringLiteral("income"));
    CHECK(card.carousel.currentIndex() == 0);
    CHECK(card.carousel.currentId() == QStringLiteral("weekly"));
    CHECK(card.button("chartNext")->isHidden());
    CHECK(card.button("chartDefaultStar")->isHidden());
    card.carousel.removeChart(QStringLiteral("missing"));
    CHECK(card.carousel.count() == 1);
}
