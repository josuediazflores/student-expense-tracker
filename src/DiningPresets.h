#pragma once

// SCU's 2026-27 meal plans and quarter dates, offered by the Set up quarter sheet.

#include <QDate>
#include <QString>
#include <QVector>

#include <optional>

struct DiningPlanPreset { QString plan; qint64 pointsCents; };
struct DiningQuarterPreset { QString name; QDate start, end; };  // first day of classes to the last day of finals

// Preferred, Basic, Junior/Senior, Apartment, in that order; "Custom" is not in the table.
const QVector<DiningPlanPreset> &diningPlanPresets();
// Fall, Winter, Spring, in date order.
const QVector<DiningQuarterPreset> &diningQuarterPresets();
// The preset quarter that holds day, else the next one when day falls in a break between two
// presets; empty before the first start and after the last end.
std::optional<DiningQuarterPreset> diningQuarterPresetFor(const QDate &day);
