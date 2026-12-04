// Update both tables every summer from SCU's dining plans page
// (https://www.scu.edu/auxiliary-services/dining-services/dining-plans/) and the undergraduate
// academic calendar (https://www.scu.edu/appdata/pub/bulletin/undergraduate/2026-27/academic-calendar.html).
#include "DiningPresets.h"

const QVector<DiningPlanPreset> &diningPlanPresets() {
    // Points per quarter, in cents (1 point = $1).
    static const QVector<DiningPlanPreset> plans{
        {QStringLiteral("Preferred"), 261700},
        {QStringLiteral("Basic"), 223700},
        {QStringLiteral("Junior/Senior"), 153600},
        {QStringLiteral("Apartment"), 33600},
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

std::optional<DiningQuarterPreset> diningQuarterPresetFor(const QDate &day) {
    const QVector<DiningQuarterPreset> &quarters = diningQuarterPresets();
    for (qsizetype i = 0; i < quarters.size(); ++i) {
        // Before a later quarter's start is the break that leads into it.
        if (day < quarters.at(i).start) {
            if (i == 0) return std::nullopt;
            return quarters.at(i);
        }
        if (day <= quarters.at(i).end) return quarters.at(i);
    }
    return std::nullopt;
}
