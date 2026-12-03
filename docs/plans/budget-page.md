# Budget page

## Original Request

> Budget page:

Follow-up (2026-12-01):

> budget page from screenshots is fine, go with your calls.
> Also, in the home page, keep the remaining budget and remove the monthly money tab. the monthly money tab should be provided when the user set their budget. some student don't have income so just allowance so they will just have remaining budget as what they set.

This plan follows the two budget screenshots: a "December 2025 Budget" table with Budgeted, Actual, and Remaining columns, and a "Left to Spend" summary ring. They are adapted to a phone screen and to what the app stores. The income and bills setup moves here from Home.

Part of [dashboard-roadmap.md](dashboard-roadmap.md). Starts after [feature-foundation.md](feature-foundation.md) is merged. The same session then builds [budget-decisions.md](budget-decisions.md).

## Goal

Give a student one screen that answers "how much can I still spend this month, and where?", whether they earn an income or live on an allowance.

Done means:

- The Budgets tab shows one month at a time, titled "December 2026 Budget", with arrows (and a swipe) to move between months.
- A **Summary** card at the top shows a ring with **Left to spend** in the center ("$667.50 of $700.00"), and the line "That's $41.53/day for the next 16 days." Below it are three rows: **Monthly budget**, **Spent**, **Remaining**, with a status badge (icon and word) next to Remaining.
- A **Monthly plan** card holds what Home's "Monthly money" card shows today, with an **Edit** link:
  - With an income: **Income**, **Fixed bills**, **Monthly budget**, and **Left for savings** (income − bills − monthly budget).
  - On an allowance (no income): just **Monthly budget**, plus **Fixed bills** if any. No savings line.
- A **Categories** card lists each budget active that month with its icon, name, budgeted, actual, remaining, a bullet bar with a pace tick, and a status badge, then **Not assigned yet: $X**, the part of the monthly budget no category has. Tapping a category opens the budget overview the app already has.
- **Add budget** at the bottom opens the existing budget editor.
- Past months show their final numbers, and future months show budgets with $0 spent.

## Design

### The monthly budget (new)

Today "total budget" is just the category budgets added up. This plan adds a **monthly budget**: the amount the student plans to spend each month, which their categories share. It is what Home's **Remaining budget** card counts down from.

- Stored as `monthly_budget_cents` in the `app_settings` table the foundation creates. No schema bump.
- Optional. Without one, the app works as it does today: the monthly budget is the categories added up, and the plan card says "Set a monthly budget".
- The category budgets must fit inside it, as REQUIREMENTS.md already asks ("Category budget amounts must stay within the overall budget"). When a change doesn't fit, [budget-decisions.md](budget-decisions.md) asks the student what to do instead of refusing.

### Setting up the month (moves here from Home)

The first-run income sheet from #23 is replaced by a **Set up your month** sheet. It opens the first time the student adds a budget, and from **Edit** on the Monthly plan card. It can be skipped.

1. "How do you get money each month?" with two big choices: **Income** (a job or paycheck) or **Allowance** (family, aid, savings).
2. **Income:** monthly income, then fixed bills (the bill list from #23), then the monthly budget, pre-filled with income − bills and editable. A live line under it says "You'd save $200.00 a month."
3. **Allowance:** the monthly budget (their allowance), then fixed bills, optional.

The model and storage for income and bills come from #23 unchanged. Only where the form opens changes.

### Numbers: `src/BudgetSummary.h/.cpp` (Qt6::Core only, in `budget_controller`)

```cpp
BudgetMonthSummary buildBudgetMonth(const BudgetModel &model, int year, int month,
                                    const QDate &today);
```

- **Which budgets count:** a budget counts in a month when its dates overlap that month. A budget longer than a month counts in full in each month it touches; the row says "Covers Nov 15 – Jan 14" so the student knows why.
- **Actual:** the expenses that already count toward that budget today (same category, inside its dates), so the numbers match the budget overview.
- **Spent:** every expense dated in the month, including uncategorized ones. **Remaining** = monthly budget − spent.
- **$/day:** the existing daily-allowance rule (rounded down to the cent, today and the last day both included). It shows only for the current month. Past months say "Final", and future months say "Starts Jan 1".

### Screen: `BudgetMonthScreen` in `src/BudgetDisplay.h`

Text only, built by `BudgetController::budgetMonthScreen(year, month)`.

### View: `src/view/BudgetsPage.*`

- Restyles the current budget cards into the Summary, Monthly plan, and Categories cards. The overview and editor pages stay as they are.
- The summary ring uses `RingChart` with one slice (spent) on a track. The ring turns red when over budget.
- Each category row has a `BulletBar` (see Research update below) and a status badge from `Theme`.
- `src/view/MonthSetupSheet.*`: the Set up your month sheet. It reuses #23's bill rows.

## Research update (2026-12-02)

From [feature-priorities.md](feature-priorities.md), based on the 2026 budgeting-app research:

- **Status badges, not red and green alone.** Every status shows an icon and a word: ✓ On track, ▲ Watch, ! Over. Watch means 85% or more of the budget is used, or spending is ahead of pace. Colors come from the `Theme` status tokens. About 1 in 12 men can't tell red from green, so color alone fails them.
- **Bullet bars for categories.** Each category row shows a horizontal bar of what's spent, on a track as wide as the budget, with a thin tick at today's pace (budget × days passed ÷ days in the month). People read length against a mark more accurately than the angle of a ring. `BulletBar` is a small `QPainter` widget added to `src/view/Charts.*` by this session.
- **The summary ring stays.** It shows one value with the amount written in the center, so the angle isn't the only cue. It turns the Over color and shows the Over badge when spending passes the monthly budget.

## Files

- New: `src/BudgetSummary.h/.cpp`, `src/view/MonthSetupSheet.h/.cpp`, `tests/test_budget_summary.cpp`, `tests/test_monthly_budget.cpp`.
- Owned: `src/view/BudgetsPage.*`.
- Shared: `src/BudgetModel.h/.cpp` (`monthlyBudgetCents`), `src/BudgetStore.cpp` (one `app_settings` key), `src/BudgetDisplay.h`, `src/BudgetController.h/.cpp`, `CMakeLists.txt`.

## Steps

- [ ] 1. The monthly budget in the model and store, with save-and-reload tests, and "no monthly budget" behaving as today.
- [ ] 2. `buildBudgetMonth` tests first: budgets inside, across, and outside the month; uncategorized spend; income and allowance students; over budget; "Not assigned yet".
- [ ] 3. `$/day` for the current month only, reusing the existing allowance function.
- [ ] 4. `BudgetMonthScreen` and the controller call.
- [ ] 5. The Set up your month sheet with both paths, and opening it on the first budget.
- [ ] 6. The page: month switcher, Summary, Monthly plan, Categories, and Add budget.
- [ ] 7. Screenshots in light and dark mode: no budgets, an allowance student, an income student, and over budget.

## Risks

- **Students who already answered #23's first-run sheet.** Mitigation: their saved income and bills show up in the Monthly plan card. The new sheet only opens for students with no plan saved.
- **Budgets with odd date ranges make a month view confusing.** Mitigation: the "Covers …" line on any budget that isn't exactly one month.

## Open Questions

None. The layout follows the screenshots, and a budget longer than a month counts in full each month it touches.

## Approval Checklist

- [ ] The Summary, Monthly plan, and Categories layout is right.
- [ ] The Income / Allowance setup is right.
