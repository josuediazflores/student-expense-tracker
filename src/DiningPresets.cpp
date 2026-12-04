// Update all three tables every summer from SCU's dining plans page
// (https://www.scu.edu/auxiliary-services/dining-services/dining-plans/), the undergraduate
// academic calendar (https://www.scu.edu/appdata/pub/bulletin/undergraduate/2026-27/academic-calendar.html)
// and the law school calendar (Law semesters).
#include "DiningPresets.h"

const QVector<DiningPlanPreset> &diningPlanPresets() {
    // Points per term, in cents (1 point = $1). Grad is per quarter, Law per semester.
    static const QVector<DiningPlanPreset> plans{
        {QStringLiteral("Preferred"), 261700},
        {QStringLiteral("Basic"), 223700},
        {QStringLiteral("Junior/Senior"), 153600},
        {QStringLiteral("Apartment"), 33600},
        {QStringLiteral("Grad"), 33600},
        {QStringLiteral("Law"), 50400},
    };
    return plans;
}

const QVector<DiningQuarterPreset> &diningQuarterPresets() {
    static const QVector<DiningQuarterPreset> quarters{
        {QStringLiteral("Fall 2026"), QDate(2026, 9, 21), QDate(2026, 12, 11)},
        {QStringLiteral("Winter 2027"), QDate(2027, 1, 4), QDate(2027, 3, 19)},
        {QStringLiteral("Spring 2027"), QDate(2027, 3, 30), QDate(2027, 6, 10)},
    };
    return quarters;
}

const QVector<DiningQuarterPreset> &diningLawSemesterPresets() {
    static const QVector<DiningQuarterPreset> semesters{
        {QStringLiteral("Fall 2026 semester"), QDate(2026, 8, 17), QDate(2026, 12, 18)},
        {QStringLiteral("Spring 2027 semester"), QDate(2027, 1, 11), QDate(2027, 5, 19)},
    };
    return semesters;
}

namespace {
std::optional<DiningQuarterPreset> presetFor(const QVector<DiningQuarterPreset> &terms,
                                             const QDate &day) {
    for (qsizetype i = 0; i < terms.size(); ++i) {
        // Before a later term's start is the break that leads into it.
        if (day < terms.at(i).start) {
            if (i == 0) return std::nullopt;
            return terms.at(i);
        }
        if (day <= terms.at(i).end) return terms.at(i);
    }
    return std::nullopt;
}
}  // namespace

std::optional<DiningQuarterPreset> diningQuarterPresetFor(const QDate &day) {
    return presetFor(diningQuarterPresets(), day);
}

std::optional<DiningQuarterPreset> diningLawSemesterPresetFor(const QDate &day) {
    return presetFor(diningLawSemesterPresets(), day);
}
