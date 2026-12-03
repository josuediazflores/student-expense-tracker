// The widgets Home's graph card is built from: LineChart (the pace graph) with its key,
// ChartKey (the ring's top slices), and the ChartCarousel's graph picker. Rendering is checked
// by grabbing the widget offscreen.
#include "doctest.h"

#include "ChartCarousel.h"
#include "Charts.h"

#include <QAction>
#include <QApplication>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QMenu>
#include <QPixmap>
#include <QToolButton>

#include <algorithm>

namespace {
void process() { QApplication::processEvents(); }

LineChartData paceData() {
    LineChartData data;
    data.dayCount = 31;
    data.values = {100, 300, 412.30};
    data.comparison = {0, 30, 30, 30, 50, 50, 50};
    data.reference = 500;
    data.top = 500;
    data.topTick = "$500";
    data.middleTick = "$250";
    data.firstLabel = "Dec 1";
    data.lastLabel = "Dec 31";
    data.valuesName = "Spent";
    data.comparisonName = "Last month";
    data.referenceName = "$500.00 budgeted pace";
    return data;
}

// Every descendant of key that carries a lineStyle property, in tree order.
QStringList lineStyles(QWidget *key) {
    QStringList styles;
    for (QWidget *child : key->findChildren<QWidget *>())
        if (child->property("lineStyle").isValid())
            styles.append(child->property("lineStyle").toString());
    return styles;
}

QStringList labelTexts(QWidget *key) {
    QStringList texts;
    for (QLabel *label : key->findChildren<QLabel *>()) texts.append(label->text());
    return texts;
}

// Pixels that differ from the corner's: zero for a blank widget.
int paintedPixels(const QImage &image) {
    const QColor background = image.pixelColor(0, 0);
    int painted = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.pixelColor(x, y) != background) ++painted;
    return painted;
}

QIcon swatchIcon(const QColor &color) {
    QPixmap pixmap(16, 16);
    pixmap.fill(color);
    return QIcon(pixmap);
}

QVector<ChartKeyItem> threeItems() {
    return {{QColor("#257de0"), swatchIcon("#257de0"), "Groceries", "$120.00"},
            {QColor("#f47230"), swatchIcon("#f47230"), "Transport", "$45.50"},
            {QColor("#7c3aed"), swatchIcon("#7c3aed"), "Dining out", "$30.00"}};
}
}  // namespace

// ---- LineChart ------------------------------------------------------------------------

TEST_CASE("LineChart keeps the data it was given") {
    LineChart chart;
    chart.setData(paceData());

    const LineChartData &data = chart.data();
    CHECK(data.dayCount == 31);
    CHECK(data.values == QVector<double>{100, 300, 412.30});
    CHECK(data.comparison.size() == 7);
    CHECK(data.reference == doctest::Approx(500));
    CHECK(data.top == doctest::Approx(500));
    CHECK(data.topTick == "$500");
    CHECK(data.middleTick == "$250");
    CHECK(data.firstLabel == "Dec 1");
    CHECK(data.lastLabel == "Dec 31");
    CHECK(data.valuesName == "Spent");
    CHECK(data.comparisonName == "Last month");
    CHECK(data.referenceName == "$500.00 budgeted pace");
}

TEST_CASE("LineChart key has one entry per named series, told apart by line style") {
    LineChart chart;
    chart.resize(300, 240);
    chart.show();
    chart.setData(paceData());
    process();

    auto *key = chart.findChild<QWidget *>("lineChartKey");
    REQUIRE(key != nullptr);
    QStringList styles = lineStyles(key);
    styles.sort();
    CHECK(styles == QStringList{"dashed", "solid", "thin"});

    const QStringList texts = labelTexts(key);
    CHECK(texts.contains("Spent"));
    CHECK(texts.contains("Last month"));
    CHECK(texts.contains("$500.00 budgeted pace"));
}

TEST_CASE("LineChart key leaves out a series whose name is empty") {
    LineChart chart;
    chart.resize(300, 240);
    chart.show();
    LineChartData data = paceData();
    data.comparisonName.clear();
    data.referenceName.clear();
    chart.setData(data);
    process();

    auto *key = chart.findChild<QWidget *>("lineChartKey");
    REQUIRE(key != nullptr);
    CHECK(lineStyles(key) == QStringList{"solid"});
    const QStringList texts = labelTexts(key);
    CHECK(texts.contains("Spent"));
    CHECK_FALSE(texts.contains("Last month"));

    data.valuesName.clear();
    data.comparisonName = "Last month";
    chart.setData(data);
    process();
    CHECK(lineStyles(key) == QStringList{"thin"});
}

TEST_CASE("LineChart accessibleDescription names every series with its last value") {
    LineChart chart;
    chart.setData(paceData());

    const QString description = chart.accessibleDescription();
    CHECK(description.contains("Spent"));
    CHECK(description.contains("412"));
    CHECK(description.contains("Last month"));
    CHECK(description.contains("50"));
    CHECK(description.contains("$500.00 budgeted pace"));
}

TEST_CASE("LineChart paints something, with or without a comparison and reference") {
    LineChart chart;
    chart.setColors(QColor("#257de0"), QColor("#9a9aa5"), QColor("#dcdce3"), QColor("#60606b"));
    chart.resize(300, 240);
    chart.show();
    chart.setData(paceData());
    process();
    CHECK(paintedPixels(chart.grab().toImage()) > 200);

    LineChartData plain = paceData();
    plain.comparison.clear();
    plain.comparisonName.clear();
    plain.reference = 0;
    plain.referenceName.clear();
    chart.setData(plain);
    process();
    CHECK(paintedPixels(chart.grab().toImage()) > 200);

    chart.setData({});  // nothing yet: still paints without crashing
    process();
    CHECK_FALSE(chart.grab().isNull());
}

TEST_CASE("LineChart spaces a longer comparison across the plot instead of past it") {
    const QColor gridColor("#dcdce3");
    LineChart chart;
    chart.setColors(QColor("#257de0"), QColor("#ff00ff"), gridColor, QColor("#60606b"));
    chart.resize(300, 240);
    chart.show();

    LineChartData data = paceData();
    data.dayCount = 28;  // February, after a 31-day January
    data.values = {100, 200, 300};
    data.comparison.clear();
    for (int i = 0; i < 31; ++i) data.comparison.append(50 + i * 14);  // 50 .. 470, rising
    data.reference = 0;
    data.referenceName.clear();
    chart.setData(data);
    process();

    const QImage image = chart.grab().toImage();
    const auto isComparison = [&](int x, int y) {  // magenta, also when blended with the background
        const QColor c = image.pixelColor(x, y);
        return c.red() - c.green() > 40 && c.blue() - c.green() > 40;
    };

    // The plot's right edge is where its gridlines end.
    int plotRight = -1;
    int plotLeft = image.width();
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.pixelColor(x, y) == gridColor) {
                plotRight = std::max(plotRight, x);
                plotLeft = std::min(plotLeft, x);
            }
    REQUIRE(plotRight > plotLeft);
    const int plotWidth = plotRight - plotLeft;

    int pastEdge = 0;       // comparison pixels right of the gridlines' end
    int nearRightEdge = 0;  // comparison pixels in the last 15% of the plot
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            if (!isComparison(x, y)) continue;
            if (x > plotRight + 1) ++pastEdge;
            if (x >= plotRight - plotWidth * 0.15 && x <= plotRight + 1) ++nearRightEdge;
        }
    CHECK(pastEdge == 0);
    CHECK(nearRightEdge > 0);
}

TEST_CASE("LineChart fits 300 px wide and keeps a plot at least 140 px tall") {
    LineChart chart;
    chart.setData(paceData());
    chart.resize(300, 260);
    chart.show();
    process();

    CHECK(chart.minimumSizeHint().width() <= 300);
    CHECK(chart.minimumSizeHint().height() >= 140);
    auto *key = chart.findChild<QWidget *>("lineChartKey");
    REQUIRE(key != nullptr);
    CHECK(key->width() <= 300);
    CHECK(key->minimumSizeHint().width() <= 300);
}

// ---- ChartKey -------------------------------------------------------------------------

TEST_CASE("ChartKey has one row per item with a readable accessible name") {
    ChartKey key;
    key.setItems(threeItems());
    key.setFixedWidth(300);
    key.show();
    process();

    CHECK(key.count() == 3);
    const QList<QWidget *> rows = key.findChildren<QWidget *>("chartKeyRow");
    REQUIRE(rows.size() == 3);
    QStringList names;
    for (QWidget *row : rows) names.append(row->accessibleName());
    CHECK(names.contains("Groceries, $120.00"));
    CHECK(names.contains("Transport, $45.50"));
    CHECK(names.contains("Dining out, $30.00"));
}

TEST_CASE("ChartKey rows carry the swatch colour, the icon, the name and the amount") {
    ChartKey key;
    key.setItems(threeItems());
    key.setFixedWidth(300);
    key.show();
    process();

    const QList<QWidget *> rows = key.findChildren<QWidget *>("chartKeyRow");
    REQUIRE(rows.size() == 3);
    const QStringList colors{QColor("#257de0").name(), QColor("#f47230").name(),
                             QColor("#7c3aed").name()};
    const QStringList words{"Groceries", "Transport", "Dining out"};
    const QStringList amounts{"$120.00", "$45.50", "$30.00"};
    for (int i = 0; i < 3; ++i) {
        CAPTURE(i);
        QWidget *row = rows.at(i);  // in item order
        auto *swatch = row->findChild<QWidget *>("chartKeySwatch");
        auto *icon = row->findChild<QLabel *>("chartKeyIcon");
        auto *name = row->findChild<QLabel *>("chartKeyName");
        auto *amount = row->findChild<QLabel *>("chartKeyAmount");
        REQUIRE(swatch != nullptr);
        REQUIRE(icon != nullptr);
        REQUIRE(name != nullptr);
        REQUIRE(amount != nullptr);
        CHECK(swatch->property("swatchColor").toString() == colors.at(i));
        CHECK(swatch->width() == 12);
        CHECK(swatch->height() == 12);
        CHECK_FALSE(icon->pixmap().isNull());
        CHECK(icon->width() == 16);
        CHECK(icon->height() == 16);
        CHECK(name->text() == words.at(i));
        CHECK(amount->text() == amounts.at(i));
    }
}

TEST_CASE("ChartKey puts the amount at the right edge of the row") {
    ChartKey key;
    key.setItems(threeItems());
    key.setFixedWidth(300);
    key.show();
    process();

    for (QWidget *row : key.findChildren<QWidget *>("chartKeyRow")) {
        auto *name = row->findChild<QLabel *>("chartKeyName");
        auto *amount = row->findChild<QLabel *>("chartKeyAmount");
        REQUIRE(name != nullptr);
        REQUIRE(amount != nullptr);
        CHECK(amount->geometry().left() >= name->geometry().left());
        CHECK(row->width() - amount->geometry().right() <= 24);
    }
}

TEST_CASE("ChartKey elides a very long name so no row passes 300 px") {
    ChartKey key;
    const QString longName = QString("Extraordinarily long category name ").repeated(6);
    key.setItems({{QColor("#257de0"), swatchIcon("#257de0"), longName, "$1,234,567.89"},
                  {QColor("#f47230"), swatchIcon("#f47230"), "Transport", "$45.50"}});
    key.setFixedWidth(300);
    key.show();
    process();

    CHECK(key.count() == 2);
    CHECK(key.minimumSizeHint().width() <= 300);
    const QList<QWidget *> rows = key.findChildren<QWidget *>("chartKeyRow");
    REQUIRE(rows.size() == 2);
    for (QWidget *row : rows) {
        CHECK(row->width() <= 300);
        CHECK(row->minimumSizeHint().width() <= 300);
        CHECK(row->mapTo(&key, QPoint(row->width(), 0)).x() <= 300);
    }
    // The amount stays whole while the name gives way.
    auto *amount = rows.at(0)->findChild<QLabel *>("chartKeyAmount");
    REQUIRE(amount != nullptr);
    CHECK(amount->geometry().right() <= rows.at(0)->width());
}

TEST_CASE("ChartKey setItems replaces the rows, and an empty list leaves none") {
    ChartKey key;
    key.setItems(threeItems());
    CHECK(key.count() == 3);

    key.setItems({{QColor("#257de0"), swatchIcon("#257de0"), "Groceries", "$120.00"}});
    process();
    CHECK(key.count() == 1);
    CHECK(key.findChildren<QWidget *>("chartKeyRow").size() == 1);

    key.setItems({});
    process();
    CHECK(key.count() == 0);
    CHECK(key.findChildren<QWidget *>("chartKeyRow").isEmpty());
}

// ---- ChartCarousel picker -------------------------------------------------------------

namespace {
struct PickerCard {
    ChartCarousel carousel;

    PickerCard() {
        carousel.setAnimated(false);
        carousel.resize(390, 300);
        for (const char *name : {"pace", "weekly", "ring"}) {
            auto *chart = new QWidget;
            chart->setMinimumHeight(160);
            carousel.addChart(name, QString("Graph ") + name, chart);
        }
        carousel.show();
        process();
    }

    QToolButton *picker() { return carousel.findChild<QToolButton *>("graphPicker"); }
    QStringList actionTitles() {
        QStringList titles;
        if (picker() && picker()->menu())
            for (QAction *action : picker()->menu()->actions()) titles.append(action->text());
        return titles;
    }
};
}  // namespace

TEST_CASE("ChartCarousel picker lists every graph's title in order") {
    PickerCard card;
    QToolButton *picker = card.picker();
    REQUIRE(picker != nullptr);
    CHECK(picker->accessibleName() == "Choose a graph");
    REQUIRE(picker->menu() != nullptr);
    CHECK(card.actionTitles() == QStringList{"Graph pace", "Graph weekly", "Graph ring"});
}

TEST_CASE("ChartCarousel picker: choosing a graph shows it and says the graph changed") {
    PickerCard card;
    REQUIRE(card.picker() != nullptr);
    REQUIRE(card.picker()->menu() != nullptr);
    CHECK(card.carousel.currentIndex() == 0);

    int changes = 0;
    int lastIndex = -1;
    QObject::connect(&card.carousel, &ChartCarousel::currentChanged, [&](int index) {
        ++changes;
        lastIndex = index;
    });
    const QList<QAction *> actions = card.picker()->menu()->actions();
    REQUIRE(actions.size() == 3);
    actions.at(2)->trigger();
    process();

    CHECK(card.carousel.currentIndex() == 2);
    CHECK(card.carousel.currentId() == "ring");
    CHECK(changes == 1);
    CHECK(lastIndex == 2);

    actions.at(1)->trigger();
    process();
    CHECK(card.carousel.currentIndex() == 1);
    CHECK(card.carousel.currentId() == "weekly");
}

TEST_CASE("ChartCarousel picker follows addChart and removeChart") {
    PickerCard card;
    REQUIRE(card.picker() != nullptr);

    card.carousel.addChart("money", "Graph money", new QWidget);
    CHECK(card.actionTitles() ==
          QStringList{"Graph pace", "Graph weekly", "Graph ring", "Graph money"});

    card.carousel.removeChart("weekly");
    process();
    CHECK(card.actionTitles() == QStringList{"Graph pace", "Graph ring", "Graph money"});

    // The remaining actions still pick the right graph.
    const QList<QAction *> actions = card.picker()->menu()->actions();
    REQUIRE(actions.size() == 3);
    actions.at(1)->trigger();
    process();
    CHECK(card.carousel.currentId() == "ring");
}
