// The bar and ring chart widgets: selection, scrolling, hit testing, and what screen
// readers hear. Rendering is checked by grabbing the widget offscreen.
#include "doctest.h"

#include "Charts.h"

#include <QApplication>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QtMath>

#include <set>

namespace {
BarChartData incomeVsSpend(int months) {
    BarChartData data;
    data.seriesNames = {"Income", "Spent"};
    data.topTick = "$1,500";
    data.middleTick = "$750";
    for (int i = 0; i < months; ++i)
        data.groups.append({QStringLiteral("M%1").arg(i + 1),
                            {{0.8, "$1,200.00"}, {0.5, "$750.00"}}});
    return data;
}

BarChartData weekly() {
    BarChartData data;
    data.seriesNames = {"Spent"};
    data.topTick = "$50";
    data.middleTick = "$25";
    data.groups = {{"Nov 5", {{0, "$0.00"}}}, {"Nov 12", {{1, "$42.50"}}}};
    return data;
}

void process() { QApplication::processEvents(); }

QPointF onRing(const RingChart &ring, double degrees) {
    // The ring's centerline sits half a thickness plus 3px inside the widget's edge.
    const qreal side = qMin(ring.width(), ring.height());
    const qreal thickness = qMax(8.0, side * 0.08);
    const qreal radius = side / 2 - thickness / 2 - 3;
    const double radians = qDegreesToRadians(degrees);
    return {ring.width() / 2.0 + radius * std::sin(radians),
            ring.height() / 2.0 - radius * std::cos(radians)};
}
}  // namespace

TEST_CASE("Chart colors: eight different colors, stepped separately for dark mode") {
    const auto light = chartCategoryColors(false);
    const auto dark = chartCategoryColors(true);
    REQUIRE(light.size() == 8);
    REQUIRE(dark.size() == 8);
    std::set<QRgb> unique;
    for (const QColor &color : light) unique.insert(color.rgb());
    CHECK(unique.size() == 8);
    CHECK(light.first() != dark.first());
}

TEST_CASE("BarChart: one button per group, named for screen readers") {
    BarChart chart;
    chart.resize(390, 180);
    chart.setData(incomeVsSpend(3));
    REQUIRE(chart.groupCount() == 3);
    REQUIRE(chart.groupButton(0) != nullptr);
    CHECK(chart.groupButton(0)->accessibleName() == "M1: Income $1,200.00, Spent $750.00");
    CHECK(chart.groupButton(3) == nullptr);
    CHECK(chart.accessibleDescription().startsWith("M1: Income $1,200.00, Spent $750.00. M2:"));

    chart.setData(weekly());
    CHECK(chart.groupCount() == 2);
    // A single series reads as just the amount.
    CHECK(chart.groupButton(1)->accessibleName() == "Nov 12: $42.50");
}

TEST_CASE("BarChart: clicking a group selects it and says which") {
    BarChart chart;
    chart.resize(390, 180);
    chart.setData(incomeVsSpend(4));
    int selected = -1;
    int emitted = 0;
    QObject::connect(&chart, &BarChart::groupSelected, [&](int index) {
        selected = index;
        ++emitted;
    });

    chart.groupButton(2)->click();

    CHECK(emitted == 1);
    CHECK(selected == 2);
    CHECK(chart.selectedGroup() == 2);
}

TEST_CASE("BarChart: an out-of-range selection clears it, and so does losing that group") {
    BarChart chart;
    chart.setData(incomeVsSpend(4));
    chart.setSelectedGroup(3);
    CHECK(chart.selectedGroup() == 3);
    chart.setSelectedGroup(9);
    CHECK(chart.selectedGroup() == -1);

    chart.setSelectedGroup(3);
    chart.setData(incomeVsSpend(2));
    CHECK(chart.selectedGroup() == -1);
}

TEST_CASE("BarChart: the legend shows only for two series") {
    BarChart chart;
    chart.resize(390, 180);
    chart.show();
    chart.setData(incomeVsSpend(2));
    process();
    auto *legend = chart.findChild<QWidget *>("chartLegend");
    REQUIRE(legend != nullptr);
    const auto legendVisible = [&] { return legend->isVisible(); };
    CHECK(legendVisible());
    chart.setData(weekly());
    process();
    CHECK_FALSE(legendVisible());
}

TEST_CASE("BarChart: twelve months scroll sideways and start at the newest") {
    BarChart chart;
    chart.resize(300, 180);
    chart.show();
    chart.setData(incomeVsSpend(12));
    process();
    auto *scroll = chart.findChild<QScrollArea *>("barChartScroll");
    REQUIRE(scroll != nullptr);
    CHECK(scroll->widget()->width() >= 12 * BarChart::minimumGroupWidth);
    CHECK(scroll->horizontalScrollBar()->maximum() > 0);
    CHECK(scroll->horizontalScrollBar()->value() == scroll->horizontalScrollBar()->maximum());

    // Selecting the oldest month scrolls it into view.
    chart.setSelectedGroup(0);
    process();
    CHECK(scroll->horizontalScrollBar()->value() == 0);
}

TEST_CASE("BarChart: four weeks fit without scrolling") {
    BarChart chart;
    chart.resize(390, 180);
    chart.show();
    chart.setData(weekly());
    process();
    auto *scroll = chart.findChild<QScrollArea *>("barChartScroll");
    REQUIRE(scroll != nullptr);
    CHECK(scroll->horizontalScrollBar()->maximum() == 0);
}

TEST_CASE("BarChart: a bar is painted in its series color, and an empty chart paints") {
    BarChart chart;
    chart.resize(390, 180);
    chart.setColors({QColor("#257de0"), QColor("#f47230")}, QColor("#dcdce3"), QColor("#60606b"));
    chart.show();
    BarChartData data = weekly();
    chart.setData(data);
    process();
    const QImage image = chart.grab().toImage();
    // Somewhere in the right half (Nov 12, a full-height bar) is the series color.
    bool found = false;
    for (int x = image.width() / 2; x < image.width() && !found; ++x)
        for (int y = image.height() / 3; y < image.height() * 2 / 3 && !found; ++y)
            found = image.pixelColor(x, y) == QColor("#257de0");
    CHECK(found);

    chart.setData({});
    CHECK(chart.groupCount() == 0);
    CHECK_FALSE(chart.grab().isNull());
}

TEST_CASE("RingChart: slices start at 12 o'clock and go clockwise in proportion") {
    RingChart ring;
    ring.setSlices({{1, "Food", "$1.00"}, {1, "Fun", "$1.00"}, {2, "Rent", "$2.00"}});
    CHECK(ring.sliceSpan(0) == std::pair<double, double>{0, 90});
    CHECK(ring.sliceSpan(1) == std::pair<double, double>{90, 180});
    CHECK(ring.sliceSpan(2) == std::pair<double, double>{180, 360});
    CHECK(ring.sliceSpan(3) == std::pair<double, double>{0, 0});
}

TEST_CASE("RingChart: a total larger than the slices leaves an empty track") {
    RingChart ring;
    ring.setSlices({{25, "Spent", "$25.00"}}, 100);
    CHECK(ring.sliceSpan(0) == std::pair<double, double>{0, 90});
    // Spending past the total fills the ring instead of wrapping around.
    ring.setSlices({{150, "Spent", "$150.00"}}, 100);
    CHECK(ring.sliceSpan(0) == std::pair<double, double>{0, 360});
}

TEST_CASE("RingChart: negative and zero values take no room, and an all-zero ring is empty") {
    RingChart ring;
    ring.setSlices({{-5, "Refund", "-$5.00"}, {3, "Food", "$3.00"}});
    CHECK(ring.sliceSpan(0) == std::pair<double, double>{0, 0});
    CHECK(ring.sliceSpan(1) == std::pair<double, double>{0, 360});
    ring.setSlices({{0, "Food", "$0.00"}});
    CHECK(ring.sliceSpan(0) == std::pair<double, double>{0, 0});
    ring.resize(200, 200);
    CHECK_FALSE(ring.grab().isNull());
}

TEST_CASE("RingChart: a point finds its slice, and the middle and the track find none") {
    RingChart ring;
    ring.resize(200, 200);
    ring.setSlices({{1, "Food", "$1.00"}, {1, "Fun", "$1.00"}}, 4);
    CHECK(ring.sliceAt(onRing(ring, 45)) == 0);
    CHECK(ring.sliceAt(onRing(ring, 135)) == 1);
    CHECK(ring.sliceAt(onRing(ring, 270)) == -1);  // the empty track
    CHECK(ring.sliceAt(QPointF(100, 100)) == -1);  // the center
    CHECK(ring.sliceAt(QPointF(2, 2)) == -1);      // the corner, outside the ring
}

TEST_CASE("RingChart: clicking a slice selects it; clicking it again clears it") {
    RingChart ring;
    ring.resize(200, 200);
    ring.setSlices({{1, "Food", "$1.00"}, {1, "Fun", "$1.00"}});
    int last = -2;
    QObject::connect(&ring, &RingChart::sliceSelected, [&](int index) { last = index; });
    const QPointF point = onRing(ring, 200);

    const auto click = [&](const QPointF &down, const QPointF &up) {
        QMouseEvent press(QEvent::MouseButtonPress, down, ring.mapToGlobal(down),
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&ring, &press);
        QMouseEvent release(QEvent::MouseButtonRelease, up, ring.mapToGlobal(up),
                            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&ring, &release);
    };
    // Pressing alone selects nothing yet; the tap counts when it is released.
    QMouseEvent press(QEvent::MouseButtonPress, point, ring.mapToGlobal(point), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&ring, &press);
    CHECK(ring.selectedSlice() == -1);
    QMouseEvent release(QEvent::MouseButtonRelease, point, ring.mapToGlobal(point),
                        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&ring, &release);
    CHECK(ring.selectedSlice() == 1);
    CHECK(last == 1);

    click(point, point);
    CHECK(ring.selectedSlice() == -1);

    // Letting go somewhere else (the middle of the ring) cancels the tap.
    click(point, QPointF(100, 100));
    CHECK(ring.selectedSlice() == -1);
}

TEST_CASE("RingChart: arrow keys move between slices and wrap; Escape clears") {
    RingChart ring;
    ring.setSlices({{1, "Food", "$1.00"}, {1, "Fun", "$1.00"}, {1, "Rent", "$1.00"}});
    const auto press = [&](int key) {
        QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
        QApplication::sendEvent(&ring, &event);
    };
    press(Qt::Key_Right);
    CHECK(ring.selectedSlice() == 0);
    press(Qt::Key_Left);
    CHECK(ring.selectedSlice() == 2);
    press(Qt::Key_Right);
    CHECK(ring.selectedSlice() == 0);
    press(Qt::Key_Escape);
    CHECK(ring.selectedSlice() == -1);
}

TEST_CASE("RingChart: screen readers hear the center, every slice, and the selection") {
    RingChart ring;
    ring.setCenter("Left to spend", "$667.50");
    ring.setSlices({{32.5, "Spent", "$32.50"}}, 700);
    CHECK(ring.accessibleDescription() == "Left to spend $667.50. Spent $32.50");
    ring.setSelectedSlice(0);
    CHECK(ring.accessibleDescription().endsWith("Selected: Spent"));
}

TEST_CASE("RingChart: a slice is painted in its color at 12 o'clock") {
    RingChart ring;
    ring.resize(200, 200);
    ring.setColors({QColor("#257de0")}, QColor("#ededf2"), QColor("#60606b"));
    ring.setSlices({{1, "Food", "$1.00"}, {1, "Fun", "$1.00"}});
    const QImage image = ring.grab().toImage();
    const QPointF point = onRing(ring, 20);
    CHECK(image.pixelColor(point.toPoint()) == QColor("#257de0"));
}

TEST_CASE("Charts: each has a default accessible name a page can replace") {
    BarChart bars;
    RingChart ring;
    CHECK(bars.accessibleName() == "Bar chart");
    CHECK(ring.accessibleName() == "Ring chart");
    ring.setAccessibleName("Spending by category");
    ring.setSlices({{1, "Food", "$1.00"}});
    CHECK(ring.accessibleName() == "Spending by category");
}

TEST_CASE("RingChart: arrow keys skip slices with nothing to show") {
    RingChart ring;
    ring.setSlices({{0, "Empty", "$0.00"}, {1, "Food", "$1.00"}, {0, "None", "$0.00"},
                    {1, "Fun", "$1.00"}});
    const auto press = [&](int key) {
        QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
        QApplication::sendEvent(&ring, &event);
    };
    press(Qt::Key_Right);
    CHECK(ring.selectedSlice() == 1);
    press(Qt::Key_Right);
    CHECK(ring.selectedSlice() == 3);
    press(Qt::Key_Right);
    CHECK(ring.selectedSlice() == 1);
    press(Qt::Key_Left);
    CHECK(ring.selectedSlice() == 3);

    ring.setSlices({{0, "Empty", "$0.00"}});
    ring.setSelectedSlice(-1);
    press(Qt::Key_Right);
    CHECK(ring.selectedSlice() == -1);
}

TEST_CASE("RingChart: neighboring slices have a gap that shows the track") {
    RingChart ring;
    ring.resize(200, 200);
    ring.setColors({QColor("#ff0000"), QColor("#0000ff")}, QColor("#00ff00"), QColor("#60606b"));
    ring.setSlices({{1, "A", "$1.00"}, {1, "B", "$1.00"}});
    const QImage image = ring.grab().toImage();
    // The boundaries at 12 and 6 o'clock show the track; the middles show each slice.
    CHECK(image.pixelColor(onRing(ring, 0).toPoint()) == QColor("#00ff00"));
    CHECK(image.pixelColor(onRing(ring, 180).toPoint()) == QColor("#00ff00"));
    CHECK(image.pixelColor(onRing(ring, 90).toPoint()) == QColor("#ff0000"));
    CHECK(image.pixelColor(onRing(ring, 270).toPoint()) == QColor("#0000ff"));
}

TEST_CASE("RingChart: each colored slice rounds both corners at a category boundary") {
    RingChart ring;
    ring.resize(200, 200);
    const QColor track("#00ff00");
    ring.setColors({Qt::red, Qt::blue}, track, Qt::gray);
    ring.setSlices({{1, "A", "$1.00"}, {1, "B", "$1.00"}});
    const QImage image = ring.grab().toImage();
    auto sample = [&](qreal x, qreal y) {
        return image.pixelColor((QPointF(x, y) * image.devicePixelRatio()).toPoint());
    };
    // Just beside the top separator, the track peeks through at both edges
    // while each slice still fills the middle of its own end.
    for (int x : {97, 102}) {
        CHECK(sample(x, 4).green() > 128);
        CHECK(sample(x, 18).green() > 128);
    }
    CHECK(sample(97, 11) == QColor(Qt::blue));
    CHECK(sample(102, 11) == QColor(Qt::red));
}

TEST_CASE("BarChart: bar tops are rounded and bottoms sit flat on the baseline") {
    BarChart chart;
    chart.resize(390, 180);
    chart.setColors({QColor("#ff0000")}, QColor("#dcdce3"), QColor("#60606b"));
    BarChartData data;
    data.seriesNames = {"Spent"};
    data.topTick = "$10";
    data.middleTick = "$5";
    data.groups = {{"A", {{1, ""}}}};  // one full-height bar, no amount label
    chart.setData(data);
    chart.show();
    process();
    const QImage image = chart.grab().toImage();
    // Find the bar's columns and rows of solid red.
    int left = image.width(), right = -1, top = image.height(), bottom = -1;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.pixelColor(x, y) == QColor("#ff0000")) {
                left = qMin(left, x);
                right = qMax(right, x);
                top = qMin(top, y);
                bottom = qMax(bottom, y);
            }
    REQUIRE(right > left);
    // The top corners are cut by the rounding, the middle of the top edge is not.
    CHECK(image.pixelColor(left, top) != QColor("#ff0000"));
    CHECK(image.pixelColor(right, top) != QColor("#ff0000"));
    CHECK(image.pixelColor((left + right) / 2, top) == QColor("#ff0000"));
    // The bottom corners are square: the bar sits flat on the baseline.
    CHECK(image.pixelColor(left, bottom) == QColor("#ff0000"));
    CHECK(image.pixelColor(right, bottom) == QColor("#ff0000"));
}

namespace {
// How many reference-colored (magenta, also when blended with the background) pixels sit in
// the box x0..x1, y0..y1 of a line chart's grabbed image.
int magentaPixels(const QImage &image, int x0, int x1, int y0, int y1) {
    int count = 0;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const QColor c = image.pixelColor(x, y);
            if (c.red() - c.green() > 40 && c.blue() - c.green() > 40) ++count;
        }
    return count;
}

LineChartData pointsData() {
    LineChartData data;
    data.dayCount = 30;
    data.values = {900, 800, 700};
    data.top = 1000;
    data.topTick = "1,000";
    data.middleTick = "500";
    data.firstLabel = "Jan 4";
    data.lastLabel = "Feb 2";
    return data;
}

// The box the gridlines span: the plot.
struct PlotBox {
    int left, right, top, bottom;
};
PlotBox plotBox(const QImage &image, const QColor &gridColor) {
    PlotBox box{image.width(), -1, image.height(), -1};
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.pixelColor(x, y) == gridColor) {
                box.left = qMin(box.left, x);
                box.right = qMax(box.right, x);
                box.top = qMin(box.top, y);
                box.bottom = qMax(box.bottom, y);
            }
    return box;
}
}  // namespace

TEST_CASE("LineChart: a falling reference starts at the top left and ends at the bottom right") {
    const QColor gridColor("#dcdce3");
    LineChart chart;
    chart.setColors(QColor("#257de0"), QColor("#9a9aa5"), gridColor, QColor("#ff00ff"));
    chart.resize(300, 240);
    chart.show();
    LineChartData data = pointsData();
    data.reference = 0;          // ends at 0 on the last day...
    data.referenceStart = 1000;  // ...from the full 1,000 on the first
    chart.setData(data);
    QApplication::processEvents();

    const QImage image = chart.grab().toImage();
    const PlotBox plot = plotBox(image, gridColor);
    REQUIRE(plot.right > plot.left);
    REQUIRE(plot.bottom > plot.top);
    const int width = plot.right - plot.left;
    const int midY = plot.top + (plot.bottom - plot.top) / 2;
    const int leftEdge = plot.left + width / 5;    // the first fifth of the plot
    const int rightEdge = plot.right - width / 5;  // the last fifth

    // Near the left the dashed line is high; near the right it is low.
    CHECK(magentaPixels(image, plot.left, leftEdge, plot.top, midY) > 0);
    CHECK(magentaPixels(image, plot.left, leftEdge, midY + 1, plot.bottom) == 0);
    CHECK(magentaPixels(image, rightEdge, plot.right, midY + 1, plot.bottom) > 0);
    CHECK(magentaPixels(image, rightEdge, plot.right, plot.top, midY) == 0);
}

TEST_CASE("LineChart: a reference with no start still rises from the bottom left") {
    const QColor gridColor("#dcdce3");
    LineChart chart;
    chart.setColors(QColor("#257de0"), QColor("#9a9aa5"), gridColor, QColor("#ff00ff"));
    chart.resize(300, 240);
    chart.show();
    LineChartData data = pointsData();
    data.reference = 1000;  // referenceStart stays 0: from 0 up to 1,000
    chart.setData(data);
    QApplication::processEvents();

    const QImage image = chart.grab().toImage();
    const PlotBox plot = plotBox(image, gridColor);
    REQUIRE(plot.right > plot.left);
    const int width = plot.right - plot.left;
    const int midY = plot.top + (plot.bottom - plot.top) / 2;
    CHECK(magentaPixels(image, plot.left, plot.left + width / 5, midY + 1, plot.bottom) > 0);
    CHECK(magentaPixels(image, plot.left, plot.left + width / 5, plot.top, midY) == 0);
    CHECK(magentaPixels(image, plot.right - width / 5, plot.right, plot.top, midY) > 0);
}
