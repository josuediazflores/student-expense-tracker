// The graph card: one graph at a time, moved by swipe, arrows, or dots, with one starred
// graph that shows first.
#include "doctest.h"

#include "ChartCarousel.h"
#include "Charts.h"

#include <QAbstractButton>
#include <QApplication>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QWheelEvent>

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
void mouse(QWidget *target, QEvent::Type type, const QPoint &local, QPoint global = {}) {
    if (global.isNull()) global = target->mapToGlobal(local);
    QMouseEvent event(type, QPointF(local), QPointF(global), Qt::LeftButton,
                      type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                      Qt::NoModifier);
    QApplication::sendEvent(target, &event);
}

// Drags across target by dx pixels in a few steps, the way a finger or mouse would.
void drag(QWidget *target, int dx) {
    const QPoint start(target->width() / 2, target->height() / 2);
    // The graph slides under the pointer, so the screen position is fixed at the press.
    const QPoint origin = target->mapToGlobal(start);
    mouse(target, QEvent::MouseButtonPress, start, origin);
    for (int step = 1; step <= 4; ++step) {
        const QPoint moved(dx * step / 4, 0);
        mouse(target, QEvent::MouseMove, start + moved, origin + moved);
    }
    mouse(target, QEvent::MouseButtonRelease, start + QPoint(dx, 0), origin + QPoint(dx, 0));
}

void swipe(QWidget *target, int dx, int dy = 0) {
    const QPointF at(target->width() / 2.0, target->height() / 2.0);
    QWheelEvent event(at, target->mapToGlobal(at), QPoint(dx, dy), QPoint(dx * 2, dy * 2),
                      Qt::NoButton, Qt::NoModifier, Qt::ScrollUpdate, false);
    QApplication::sendEvent(target, &event);
}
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
    ChartCarousel carousel;
    carousel.setAnimated(false);
    carousel.resize(300, 300);
    auto *bars = new BarChart;
    BarChartData data;
    data.seriesNames = {"Income", "Spent"};
    data.topTick = "$10";
    data.middleTick = "$5";
    for (int i = 0; i < 12; ++i) data.groups.append({QString::number(i), {{0.5, "$5"}, {0.4, "$4"}}});
    bars->setData(data);
    carousel.addChart("first", "First", new QWidget);
    carousel.addChart("months", "Months", bars);
    carousel.addChart("last", "Last", new QWidget);
    carousel.next();
    carousel.show();
    QApplication::processEvents();
    auto *scroll = bars->findChild<QScrollArea *>("barChartScroll");
    REQUIRE(scroll != nullptr);
    REQUIRE(scroll->horizontalScrollBar()->value() == scroll->horizontalScrollBar()->maximum());

    // At the newest month, swiping toward older months scrolls the bars, not the card.
    swipe(scroll->viewport(), 80);
    CHECK(carousel.currentIndex() == 1);
    // Back at the newest month, swiping the other way moves to the next graph.
    scroll->horizontalScrollBar()->setValue(scroll->horizontalScrollBar()->maximum());
    swipe(scroll->viewport(), -80);
    CHECK(carousel.currentIndex() == 2);
}
