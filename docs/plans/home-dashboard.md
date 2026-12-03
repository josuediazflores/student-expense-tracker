# Home dashboard

## Original Request

> Home/dashboard page:
> Top of home/dashboard has today date in the center
> in home page include:
> graph section user can slide to toggle different graph(or a dropdown that allow user to select what graph they want to view)
> upcoming (upcoming payments, bills, etc)
> recent transactions
> budget
>
> user then has option to view in further details which jumps to the page

Follow-up (2026-12-01):

> in the home page, keep the remaining budget and remove the monthly money tab. the monthly money tab should be provided when the user set their budget. some student don't have income so just allowance so they will just have remaining budget as what they set.

Part of [dashboard-roadmap.md](dashboard-roadmap.md). Builds last, after the Spending, Transactions, and Budget pages are merged, because it shows small versions of them.

## Goal

Let a student open the app and see today's picture at a glance, with one tap to any detail.

Done means:

- Today's date is centered at the top ("Tuesday, December 1").
- The **Remaining budget** card stays as it is today: the amount left, "You can spend $X/day across active budgets", and the spent vs. budgeted bar. It counts down from the monthly budget when the student set one ([budget-page.md](budget-page.md)), otherwise from the category budgets added up, as today.
- The **Monthly money** card is removed from Home. Income, bills, and savings now live in the Budget page's Monthly plan card.
- A **graph card** that you swipe left and right between graphs, with dots showing which one you're on. A small dropdown in the card's corner jumps straight to a graph.
- An **Upcoming** card lists the next fixed bills due in the next 14 days, soonest first, with a "Nothing due" state.
- A **Recent transactions** card shows the last 5 expenses, using the same rows as the Transactions page.
- A **Budget** card shows the 3 categories closest to their limit, each with a bullet bar and a status badge, as on the Budget page. (The Remaining budget card already covers the total.)
- Each card has a **View all** link that opens its page: Spending, Transactions, or Budgets.
- The + button keeps working. The first-run income sheet no longer opens from Home; the Budget page's Set up your month sheet replaces it.

## Design

### Graphs in the graph card

1. **Pace this month:** a burn-up line of spending so far, against a straight line from $0 to the monthly budget (the ideal pace), with last month's line in gray. It is the first graph because it answers "am I okay this month?" at a glance.
2. **This month's spending:** the existing weekly bar chart, now built with `BarChart`.
3. **Income vs. spend:** the Spending page's Month view, made smaller. Allowance students (no income) don't get this graph.
4. **Spending by category:** the Spending page's top 5 category bars, without the list.

Each graph reuses the screen struct its own page already builds, so Home adds no new number logic. Tapping a graph opens the Spending page in the same view.

### Due dates for bills

The income setup (#23) stores bill names and amounts but no due dates. Upcoming needs one, so this plan adds a **due day of the month** (1–31, optional) to `FixedBill`:

- **Store:** an `ALTER TABLE` adding `due_day` to the bills table. This is one more schema bump (version 5), owned by this plan, with a backup like the others.
- **Income setup:** each bill row gets an optional "Due on the [ ] of each month" field.
- **A bill without a due day** shows under Upcoming as "Monthly, no due date set", after the dated ones.
- **Day 31 in a 30-day month** counts as the month's last day.

### View: `src/view/HomePage.*`

- Cards follow the current Home card style.
- The swipe uses a `QScrollArea` with snapping, plus the dots. Only a mostly sideways drag swipes, so the page still scrolls up and down.
- "View all" links switch tabs, and for Transactions pass a filter through `openTransactions(filter)`.

## Research update (2026-12-02)

From [feature-priorities.md](feature-priorities.md), based on the 2026 budgeting-app research:

- **Burn-up line first.** Research on budgeting dashboards puts "am I on pace?" right after the amount left to spend. The burn-up line answers it with one glance at whether the line is above or below the pace line. It needs a `LineChart` widget in `src/view/Charts.*` (cumulative values per day, a dashed reference line, and an accessible description), which this session adds. Its numbers come from the Budget page's `BudgetMonthSummary`, so Home still adds no new number logic of its own.
- **Bullet bars and status badges** replace the small progress rings in the Budget card, matching [budget-page.md](budget-page.md).
- **Category bars, not the ring,** in the graph card, matching [spending-page.md](spending-page.md).

## Files

- New: `tests/test_home_dashboard.cpp`, `tests/test_bill_due_days.cpp`.
- Owned: `src/view/HomePage.*`.
- Shared: `src/BudgetModel.h/.cpp` (`FixedBill::dueDay`), `src/BudgetStore.cpp` (version 5), the income setup form, `src/BudgetDisplay.h`, `src/BudgetController.h/.cpp`, `CMakeLists.txt`.

## Steps

- [ ] 1. `FixedBill::dueDay` in the model and the version 5 upgrade, with tests for days 1–31 and short months.
- [ ] 2. The due-day field on the bill rows of the Set up your month sheet.
- [ ] 3. `homeScreen` in the controller: upcoming bills, the last 5 transactions, the 3 closest budgets.
- [ ] 4. Date header, the Remaining budget card, and removing the Monthly money card. Update the Home tests that look for it.
- [ ] 5. The graph card with swipe, dots, and dropdown. — Swipe, arrows, dots, and the saved star are in (2648e7d) with all three graphs; the dropdown isn't.
- [ ] 6. The Upcoming, Recent transactions, and Budget cards with View all links.
- [ ] 7. Screenshots in light and dark mode: a new user, an allowance student, an income student, and a busy month.

## Risks

- **Home gets slow from building three screens.** Mitigation: build the graph data only for the graph that's showing.

## Open Questions

None. Upcoming covers fixed bills only.

## Approval Checklist

- [ ] The three graphs are the right ones.
- [ ] Adding a due day to bills is fine.
