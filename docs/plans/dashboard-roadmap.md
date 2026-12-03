# Dashboard, Spending, Budget, and Transactions roadmap

## Original Request

> Here are some features I want to implement. But I don't want the situation to be messier. Can we implement these features now or should we wait for all PR to be merged? For implementation of these, have this session as the main tech lead then assign each implementation of a section to another agent or session.
> I have some photo here as inspiration of the tools to add, don't fully copy it, follow the design style of the project

The request covered four areas, and a follow-up added budget decisions. Each has its own plan:

| Area | Plan |
| --- | --- |
| Shared groundwork | [feature-foundation.md](feature-foundation.md) |
| Spending page | [spending-page.md](spending-page.md) |
| Transactions: names and rules | [transaction-names-and-rules.md](transaction-names-and-rules.md) |
| Budget page | [budget-page.md](budget-page.md) |
| Budget decisions (trade-off prompts) | [budget-decisions.md](budget-decisions.md) |
| Home dashboard | [home-dashboard.md](home-dashboard.md) |
| What to build after these, ranked from the 2026 research | [feature-priorities.md](feature-priorities.md) |

Follow-ups (2026-12-01): "Yes, write plans"; then "budget page from screenshots is fine, go with your calls", move the Monthly money card off Home, and add trade-off prompts for budget changes.

## Goal

Ship the four areas without merge conflicts between the people and sessions building them.

Done means:

- Each area merges to `main` as its own pull request, with CI green.
- No two of those pull requests edit the same source file, except for the merge points listed under "Shared files".
- The app stays mobile-only (the portrait window with the bottom tab bar), in light and dark mode.

## When to start

Building waits until these pull requests are merged, because every area changes the same files they do:

1. #22 Edit saved expenses and tag pills, then #24, its follow-up fixes.
2. #23 Income setup: monthly income and fixed bills. The Spending page needs the income; the Home "Upcoming" list needs the bills.
3. #20 Uncategorized expenses, after it is cut down to "new expenses start as Uncategorized".

Planning can happen now. Plan docs don't touch code.

## Order of work

```
          ┌── Spending page ──────────┐
Foundation┼── Transactions + rules ───┼── Home dashboard
          └── Budget page → decisions ┘
```

1. **Foundation** (the tech-lead session, alone). Splits `BudgetView.cpp` into one file per page, adds the transaction name and the save-file upgrade, and adds the shared chart widgets. Everything after it depends on it.
2. **Spending, Transactions, and Budget** (three sessions in parallel, each in its own worktree). Each one owns its page files and its own logic files, and nothing else. The Budget session builds the Budget page first, then the budget decisions, because the decisions need the page's monthly budget.
3. **Home dashboard** (one session, last). It shows small versions of the other three pages and links to them.

## Who owns which files

| Work | Owns (may edit) |
| --- | --- |
| Foundation | everything it creates; it is the only one that runs while the others wait |
| Spending | `src/view/SpendingPage.*`, `src/SpendingReport.*`, `tests/test_spending_report.cpp` |
| Transactions | `src/view/TransactionsPage.*`, `src/view/TransactionDetailPage.*`, `src/CategoryRules.*`, `tests/test_category_rules.cpp`, `tests/test_transaction_search.cpp` |
| Budget | `src/view/BudgetsPage.*`, `src/view/MonthSetupSheet.*`, `src/view/DecisionSheet.*`, `src/BudgetSummary.*`, `src/BudgetDecisions.*`, `tests/test_budget_summary.cpp`, `tests/test_monthly_budget.cpp`, `tests/test_budget_decisions.cpp` |
| Home | `src/view/HomePage.*`, `tests/test_home_dashboard.cpp` |

### Shared files

These get small, additive edits from more than one session. Each session adds its own lines at the end of a block and never edits another session's lines, so Git can merge them on its own:

- `CMakeLists.txt`: new sources and tests.
- `src/BudgetDisplay.h`: one new screen struct per page.
- `src/BudgetController.h/.cpp`: one new public call per page, which builds that page's screen. Budget decisions also add a check at the top of the existing budget, income, and expense calls; no other session edits those calls.
- `tests/` fake displays: Budget adds the `askDecision` stub to each one.
- `src/BudgetModel.h/.cpp` and `src/BudgetStore.cpp`: during the parallel step, Transactions adds rules and Budget adds the monthly budget, each in new functions of its own. The Foundation PR makes every schema change they need ahead of time: the name and note columns and the rules and settings tables. Home changes them afterward (a bill due day, schema version 5), when nothing else is running.

If a session needs to change a file outside its row, it stops and asks the tech lead.

## Design decisions (delegated, taken)

- **Navigation.** The tab bar becomes Home · Spending · + · Budgets · Transactions. The + stays in the middle.
- **Style.** Every page follows the app's current look (rounded cards, the stylesheet colors in `applyAppearance`, 44px touch targets). The screenshots are for features and layout ideas only.
- **Year view.** It shows 12 monthly bars. Quarters would give only 4 bars, and the Quarter view already shows 3 months.
- **Income per period.** The app only knows a planned monthly income (from #23), not paychecks. A period's income is that monthly amount spread evenly over the month's days, so a week gets 7 days' worth and a quarter gets 3 months.
- **Allowance students.** Income is optional everywhere. Without one, the app shows the monthly budget the student set and hides savings and income charts.
- **Monthly money moves.** Home keeps the Remaining budget card; income, bills, and savings move to the Budget page's Monthly plan card.
- **Left out.** Linked bank accounts, pending charges, split, ignore, and tax-deductible flags. They need bank data the app doesn't have; see [plaid-transaction-sync.md](plaid-transaction-sync.md).

## Review process

Each session opens its own pull request to `main` and reports back here. The tech-lead session reviews it with `/code-review high` and posts the comments. The repo needs an approval from someone other than the last pusher, so a teammate approves before it merges.

## Open Questions

None. The Budget page follows the screenshots, and the other open calls were delegated.

## Approval Checklist

- [ ] The order of work and the start condition are right.
- [ ] The file ownership table is right.
- [ ] The design decisions above are acceptable.
