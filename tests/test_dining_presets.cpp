// Author: Huy Tran
// The 2026-27 SCU plans and quarter dates, as listed on SCU's dining plans page and the
// undergraduate calendar (docs/plans/dining-points.md). Outside the table's dates, setup fills
// nothing in.
#include "doctest.h"

#include "DiningPresets.h"

#include <QDate>

TEST_CASE("the plan presets are Preferred, Basic, Junior/Senior and Apartment, in that order") {
    const QVector<DiningPlanPreset> &plans = diningPlanPresets();
    REQUIRE(plans.size() == 4);
    CHECK(plans[0].plan == "Preferred");
    CHECK(plans[1].plan == "Basic");
    CHECK(plans[2].plan == "Junior/Senior");
    CHECK(plans[3].plan == "Apartment");
}

TEST_CASE("the plan presets hold 2,617, 2,237, 1,536 and 336 points, in cents") {
    const QVector<DiningPlanPreset> &plans = diningPlanPresets();
    REQUIRE(plans.size() == 4);
    CHECK(plans[0].pointsCents == 261700);
    CHECK(plans[1].pointsCents == 223700);
    CHECK(plans[2].pointsCents == 153600);
    CHECK(plans[3].pointsCents == 33600);
}

TEST_CASE("Custom is not in the plan table") {
    for (const DiningPlanPreset &plan : diningPlanPresets()) CHECK(plan.plan != "Custom");
}

TEST_CASE("the quarter presets are Fall 2026, Winter 2027 and Spring 2027 with SCU's dates") {
    const QVector<DiningQuarterPreset> &quarters = diningQuarterPresets();
    REQUIRE(quarters.size() == 3);
    CHECK(quarters[0].name == "Fall 2026");
    CHECK(quarters[0].start == QDate(2026, 9, 21));
    CHECK(quarters[0].end == QDate(2026, 12, 11));
    CHECK(quarters[1].name == "Winter 2027");
    CHECK(quarters[1].start == QDate(2027, 1, 4));
    CHECK(quarters[1].end == QDate(2027, 3, 19));
    CHECK(quarters[2].name == "Spring 2027");
    CHECK(quarters[2].start == QDate(2027, 3, 30));
    CHECK(quarters[2].end == QDate(2027, 6, 10));
}

TEST_CASE("a day inside a quarter finds that quarter, first and last day included") {
    const auto inFall = diningQuarterPresetFor(QDate(2026, 11, 5));
    REQUIRE(inFall.has_value());
    CHECK(inFall->name == "Fall 2026");
    CHECK(diningQuarterPresetFor(QDate(2026, 9, 21))->name == "Fall 2026");
    CHECK(diningQuarterPresetFor(QDate(2026, 12, 11))->name == "Fall 2026");
    CHECK(diningQuarterPresetFor(QDate(2027, 1, 4))->name == "Winter 2027");
    CHECK(diningQuarterPresetFor(QDate(2027, 3, 19))->name == "Winter 2027");
    CHECK(diningQuarterPresetFor(QDate(2027, 6, 10))->name == "Spring 2027");
}

TEST_CASE("a day in a break between two quarters finds the quarter that comes next") {
    const auto winterBreak = diningQuarterPresetFor(QDate(2026, 12, 20));  // between Fall and Winter
    REQUIRE(winterBreak.has_value());
    CHECK(winterBreak->name == "Winter 2027");
    CHECK(winterBreak->start == QDate(2027, 1, 4));
    CHECK(diningQuarterPresetFor(QDate(2026, 12, 12))->name == "Winter 2027");  // the day after Fall ends
    CHECK(diningQuarterPresetFor(QDate(2027, 3, 25))->name == "Spring 2027");   // between Winter and Spring
}

TEST_CASE("a day before the first quarter or after the last finds nothing") {
    CHECK_FALSE(diningQuarterPresetFor(QDate(2026, 9, 20)).has_value());
    CHECK_FALSE(diningQuarterPresetFor(QDate(2026, 1, 15)).has_value());
    CHECK_FALSE(diningQuarterPresetFor(QDate(2027, 6, 11)).has_value());
    CHECK_FALSE(diningQuarterPresetFor(QDate(2028, 1, 10)).has_value());
}
