// The bullet bar: a spent bar on a budget-wide track with a thin tick at today's pace.
// Drawing is checked by grabbing the widget offscreen. The three colors are chosen so that
// each has a channel the others lack, which survives antialiasing at the edges.
#include "doctest.h"

#include "Charts.h"

#include <QApplication>
#include <QImage>

#include <memory>

namespace {
const QColor kFill(255, 0, 0);
const QColor kTrack(0, 0, 255);
const QColor kTick(0, 255, 0);

BulletBar *makeBar(double fraction, double pace) {
    auto *bar = new BulletBar;
    bar->setColors(kFill, kTrack, kTick);
    bar->resize(200, 12);
    bar->setValues(fraction, pace);
    return bar;
}

QImage render(BulletBar &bar) { return bar.grab().toImage(); }

// The widget is 200 pixels wide whatever the screen's pixel ratio, so scale positions.
QColor at(const QImage &image, double xFraction) {
    const int x = qBound(0, int(xFraction * image.width()), image.width() - 1);
    return image.pixelColor(x, image.height() / 2);
}

bool looksLike(const QColor &color, const QColor &target) {
    return qAbs(color.red() - target.red()) < 40 && qAbs(color.green() - target.green()) < 40 &&
           qAbs(color.blue() - target.blue()) < 40;
}

// Any green in the middle row within `slack` of the given position.
bool hasTickNear(const QImage &image, double xFraction, int slack) {
    const int center = int(xFraction * image.width());
    const int y = image.height() / 2;
    for (int x = qMax(0, center - slack); x <= qMin(image.width() - 1, center + slack); ++x)
        if (image.pixelColor(x, y).green() > 100) return true;
    return false;
}

bool hasTickAnywhere(const QImage &image) {
    const int y = image.height() / 2;
    for (int x = 0; x < image.width(); ++x)
        if (image.pixelColor(x, y).green() > 100) return true;
    return false;
}
}  // namespace

TEST_SUITE("bullet bar") {

TEST_CASE("the bar keeps a fraction and a pace between 0 and 1") {
    BulletBar bar;
    bar.setValues(0.4, 0.75);
    CHECK(bar.fraction() == doctest::Approx(0.4));
    CHECK(bar.pace() == doctest::Approx(0.75));
    CHECK(bar.hasTick());

    bar.setValues(1.7, 3.0);
    CHECK(bar.fraction() == doctest::Approx(1.0));
    CHECK(bar.pace() == doctest::Approx(1.0));
    CHECK(bar.hasTick());

    bar.setValues(-0.3, 0.0);
    CHECK(bar.fraction() == doctest::Approx(0.0));
    CHECK(bar.pace() == doctest::Approx(0.0));
    CHECK(bar.hasTick());  // a pace of 0 is a tick at the start, not "no tick"
}

TEST_CASE("a negative pace means no tick") {
    BulletBar bar;
    bar.setValues(0.5, -1.0);
    CHECK_FALSE(bar.hasTick());
    CHECK(bar.pace() < 0);
    bar.setValues(0.5, -0.01);
    CHECK_FALSE(bar.hasTick());
    CHECK(bar.pace() < 0);
    // Setting a pace again brings the tick back.
    bar.setValues(0.5, 0.5);
    CHECK(bar.hasTick());
}

TEST_CASE("half spent fills the left half and leaves the track on the right") {
    std::unique_ptr<BulletBar> bar(makeBar(0.5, -1));
    const QImage image = render(*bar);
    REQUIRE_FALSE(image.isNull());
    CHECK(looksLike(at(image, 0.1), kFill));
    CHECK(looksLike(at(image, 0.3), kFill));
    CHECK(looksLike(at(image, 0.7), kTrack));
    CHECK(looksLike(at(image, 0.9), kTrack));
}

TEST_CASE("nothing spent is all track, and a fraction above one is all fill") {
    std::unique_ptr<BulletBar> bar(makeBar(0.0, -1));
    QImage image = render(*bar);
    CHECK(looksLike(at(image, 0.1), kTrack));
    CHECK(looksLike(at(image, 0.9), kTrack));

    bar->setValues(2.5, -1);
    image = render(*bar);
    CHECK(looksLike(at(image, 0.1), kFill));
    CHECK(looksLike(at(image, 0.9), kFill));
}

TEST_CASE("the tick is drawn at the pace position when there is one") {
    for (double pace : {0.25, 0.5, 0.75}) {
        CAPTURE(pace);
        std::unique_ptr<BulletBar> bar(makeBar(0.1, pace));
        const QImage image = render(*bar);
        CHECK(hasTickNear(image, pace, 3));
        // And only there: away from the tick the bar is plain fill and track.
        CHECK_FALSE(hasTickNear(image, pace < 0.5 ? 0.9 : 0.1, 10));
    }
}

TEST_CASE("no tick is drawn without a pace") {
    std::unique_ptr<BulletBar> bar(makeBar(0.5, -1));
    CHECK_FALSE(hasTickAnywhere(render(*bar)));
    bar->setValues(0.5, 0.5);
    CHECK(hasTickAnywhere(render(*bar)));
    bar->setValues(0.5, -0.2);
    CHECK_FALSE(hasTickAnywhere(render(*bar)));
}

TEST_CASE("the tick follows a pace set later") {
    std::unique_ptr<BulletBar> bar(makeBar(0.1, 0.25));
    CHECK(hasTickNear(render(*bar), 0.25, 3));
    bar->setValues(0.1, 0.75);
    const QImage image = render(*bar);
    CHECK(hasTickNear(image, 0.75, 3));
    CHECK_FALSE(hasTickNear(image, 0.25, 3));
}

}  // TEST_SUITE
