#pragma once

// The Spending tab, and the pieces of it that Home's graph card reuses.

#include "BudgetDisplay.h"
#include "Charts.h"

#include <QColor>
#include <QVector>

// The bars of a spending screen: income and spend side by side, or spend alone without an
// income plan.
BarChartData spendingBarData(const SpendingScreen &screen);

// The ring shows at most five parts: the four largest and everything else together.
struct RingParts {
    QVector<RingSlice> slices;
    QVector<QColor> colors;
};
RingParts spendingRingParts(const QVector<SpendingSlice> &slices, bool dark);

// A category's color, the same everywhere: it follows the category, not its rank.
QColor spendingCategoryColor(const SpendingSlice &slice, bool dark);
