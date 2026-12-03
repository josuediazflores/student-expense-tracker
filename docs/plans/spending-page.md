# Spending page

## Original Request

> Spending Page
> Below has different toggle button like week (show each day), month (show each week), quarter(show each month) , year(show each month/quarter, I am not sure which one is better)
> 2 simple bar chart with income and total spend
> And information showing income total spend and net income
> Spending breakdown pie chart 3 main info: category,% of spend, amount
> Add option in top corner of breakdown section for user to also see average, difference between current month/week and average month/week, difference between current month/week and past month/week

Part of [dashboard-roadmap.md](dashboard-roadmap.md). Starts after [feature-foundation.md](feature-foundation.md) is merged.

## Goal

Show a student, for any week, month, quarter, or year, how much came in, how much went out, and where it went.

Done means:

- A **Week · Month · Quarter · Year** toggle at the top picks the period. Month is the default.
- A bar chart shows income and total spend side by side for each step of the period. You can swipe back to earlier periods.
- Three rows under the chart: **Income**, **Total spend**, **Net income** (income minus spend, shown with a minus sign when negative).
- A **Breakdown** card with sorted horizontal bars of spending by category, largest first, each labeled with the category's name, % of spend, and amount. Up to 6 bars show, then **Show all**. A **Ring** toggle in the card shows a ring instead when there are 5 categories or fewer.
- A menu in the breakdown card's top corner switches the list between **This period**, **Average**, **vs. average**, and **vs. last period**.
- Every number matches the expenses exactly, using the same rules as the rest of the app.

## Design

### Periods

| Toggle | One bar per | Bars | Swiping moves by |
| --- | --- | --- | --- |
| Week | day | 7 (Sun–Sat) | 1 week |
| Month | week | 4–6 (weeks that touch the month) | 1 month |
| Quarter | month | 3 | 1 quarter |
| Year | month | 12 | 1 year |

The selected period is highlighted. Tapping a bar selects that step, and the rows and breakdown then show just that day, week, or month.

### Numbers: `src/SpendingReport.h/.cpp` (Qt6::Core only, in `budget_controller`)

A pure function, so it can be tested without the UI:

```cpp
SpendingReport buildSpendingReport(const BudgetModel &model, PeriodKind kind,
                                   const QDate &anchor, bool includeBills);
```

- **Spend:** every expense dated inside the step, kept as exact `DecimalCents`.
- **Income:** the monthly income from the income plan, spread evenly over that month's days and then added up over the step's days. Without an income plan, the income bars and the Income row are hidden, and Net income says "Add your income to see this" with a link to the income setup.
- **Bills:** an **Include bills** switch in the breakdown card adds the fixed bills, spread the same way, as one "Bills" slice. It is on by default, so Net income counts bills too.
- **Average:** the mean of the same kind of period over the last 6 periods that have any expense, the current one excluded. If none of those exist yet, the Average views say "Not enough history yet".
- **vs. average / vs. last period:** this period minus the other one, for each category and in total, shown as "+$42 more" or "$18 less". A category that was $0 before shows "New".

### Screen: `SpendingScreen` in `src/BudgetDisplay.h`

View-ready text only, built by `BudgetController::spendingScreen(kind, anchor, includeBills, compare)`: the period title ("December 2026"), the bar groups, the three rows, and the breakdown slices with colors from the category's existing glyph color.

### View: `src/view/SpendingPage.h/.cpp`

- The toggle is a segmented control styled like the current pills.
- Uses `BarChart` for income and spend, horizontal category bars for the breakdown, and `RingChart` for the optional ring.
- The center of the ring shows "Total spend in December" and the amount.
- Tapping a category row opens the Transactions page filtered to that category and period. That link goes through a signal the Home session also uses, `openTransactions(filter)`.

## Research update (2026-12-02)

From [feature-priorities.md](feature-priorities.md), based on the 2026 budgeting-app research:

- **Bars before the ring.** "Where is my money going" is a comparison of amounts, and people compare bar lengths on a shared baseline far more accurately than ring angles. The breakdown therefore defaults to sorted horizontal bars, labeled directly so no legend is needed. The ring is an optional summary, offered only with 5 categories or fewer, because more slices become hard to tell apart.
- **Status and colors.** The "vs. average" and "vs. last period" views write "more" or "less" next to each amount rather than relying on color. Category colors come from the `Theme` palette, so each category keeps the same color on every page.

## Files

- New: `src/SpendingReport.h/.cpp`, `src/view/SpendingPage.cpp` (replacing the placeholder), `tests/test_spending_report.cpp`.
- Shared, additive: `src/BudgetDisplay.h` (`SpendingScreen`), `src/BudgetController.h/.cpp` (`spendingScreen`), `CMakeLists.txt`.

## Steps

- [x] 1. `SpendingReport` periods: write the tests first for the step boundaries of each kind, including a month that starts mid-week and February in a leap year.
- [x] 2. Spend and income per step, with tests for exact cents, fractional cents, and no income plan.
- [x] 3. Breakdown by category, with the bills slice and the % of spend. Test that the percentages add up to 100 after rounding.
- [ ] 4. Average and both comparisons, with tests for "not enough history" and "New".
- [x] 5. `SpendingScreen` and `BudgetController::spendingScreen`.
- [ ] 6. The page: toggle, swipe, bar chart, three rows, breakdown card, compare menu. — Done in 2648e7d except swiping between periods (‹ › arrows only) and the compare menu, which waits for step 4.
- [ ] 7. Screenshots in light and dark mode for each toggle, with 0, 1, and many categories.

## Risks

- **Percentages that don't add up to 100.** Mitigation: round with the largest-remainder method and test it.
- **Swiping fights with scrolling.** Mitigation: the chart swipes sideways and the page scrolls up and down; only a mostly sideways drag swipes.

## Open Questions

None. The Year view and the income spreading are decided in the roadmap.

## Approval Checklist

- [ ] The period table is right.
- [ ] "Average = the last 6 periods with spending" is a good definition.
- [ ] Including bills by default is right.
