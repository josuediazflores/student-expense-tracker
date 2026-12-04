#pragma once

// The AI spending plan without the network: what the app sends to Claude and how it reads the
// reply. Qt Core only, and no Model types, so the Controller header and the View can both use it.

#include "BudgetPeriod.h"

#include <QByteArray>
#include <QString>
#include <QVector>

#include <optional>

struct AdvisorCategory {
    QString name;              // the app's category name, e.g. "Groceries"
    qint64 budgetCents = -1;   // this period's budget; -1 when the category has none
    qint64 spentCents = 0;     // spent so far this period
    qint64 averageCents = 0;   // average monthly spend over the last 3 full calendar months
};

struct AdvisorInput {
    BudgetPeriodKind period = BudgetPeriodKind::Monthly;
    QString periodLabel;            // "December 2026" or "Fall 2026 · Sep 21 to Jan 3"
    qint64 moneyCents = -1;         // monthly money (Monthly) or quarter money (Quarter); -1 when not set
    qint64 billsCents = 0;          // bills for the same period
    qint64 subscriptionsCents = 0;  // active subscriptions, monthly total
    int daysLeft = 0;               // days left in the period, counting today
    QVector<AdvisorCategory> categories;  // every category the app offers, in app order
    bool hasDining = false;         // a dining quarter holds today
    double diningPointsLeft = 0;
    double diningPacePointsLeft = 0;  // points the SCU safe pace expects left today
};

struct PlanRecommendation {
    QString category;
    qint64 amountCents = 0;  // suggested budget for the current period (a month, or the quarter)
    QString reason;          // one line
};

struct SpendingPlan {
    QString summary;  // one sentence
    QVector<PlanRecommendation> recommendations;  // 1 to 5
    qint64 weekLeftCents = 0;  // suggested left to spend this week
};

namespace SpendingAdvisor {
// The model the request names.
QString model();  // "claude-sonnet-5-5"
// The complete Messages API request body (JSON). Holds only AdvisorInput's fields.
QByteArray requestBody(const AdvisorInput &input);
// Reads a Messages API response body. On any problem returns nullopt and sets *error (when not
// null) to one plain sentence for the sheet.
std::optional<SpendingPlan> parseResponse(const QByteArray &responseBody, const AdvisorInput &input,
                                          QString *error);
// Money available to budget this period: moneyCents - billsCents (negative when bills exceed the
// money), or -1 when moneyCents < 0 (not set). Check moneyCents, not the result, for "not set".
qint64 availableCents(const AdvisorInput &input);
}  // namespace SpendingAdvisor
