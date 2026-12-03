# Feature foundation: page files, transaction names, and chart widgets

## Original Request

Part of [dashboard-roadmap.md](dashboard-roadmap.md). This is the groundwork that lets the Spending, Transactions, Budget, and Home sessions work at the same time.

## Goal

Make it possible for four sessions to build four pages without editing the same files.

Done means:

- `src/BudgetView.cpp` no longer holds every screen. Each page lives in its own file under `src/view/`.
- An expense has a name ("Walmart", "Rent"), saved in the data file and shown in the expense sheet.
- Opening an older data file upgrades it to version 4 and keeps a backup, the same way the version 2 and version 3 upgrades do.
- Two reusable chart widgets exist: a bar chart and a ring chart.
- The tab bar reads Home · Spending · + · Budgets · Transactions, with empty placeholder pages for Spending and Transactions.
- The app looks and behaves exactly as before, apart from the name field and the two new tabs. All existing tests pass.

## Design

### Page split (move-only)

`BudgetView` stays the window and the `BudgetDisplay` that the controller talks to. Each page moves into a class of its own, and `BudgetView::showScreen` hands each page the part of the screen it needs.

| New file | Takes from `BudgetView.cpp` |
| --- | --- |
| `src/view/Theme.h/.cpp` | `applyAppearance` stylesheet, shared colors, `makeButton`, `makeLabel`, `makeCard` helpers |
| `src/view/HomePage.h/.cpp` | `makeHomePage`, `showHome`, `WeeklySpendingPlot` |
| `src/view/BudgetsPage.h/.cpp` | `makeBudgetsPage`, budget overview and editor pages |
| `src/view/TransactionsPage.h/.cpp` | `makeExpenseHistoryPage`, expense editor page |
| `src/view/SpendingPage.h/.cpp` | new, a placeholder with a heading |
| `src/view/ExpenseSheet.h/.cpp` | `ExpenseSheet`, `makeExpenseForm` |

This step moves code only. It changes no behavior, so a reviewer can check it by comparing the moved blocks.

### Transaction name

- **Model:** `Expense` gains `QString name` (trimmed, at most 60 characters, may be empty for old expenses). `addExpense` and `replaceExpense` take it.
- **Store:** schema version 4 adds `name TEXT NOT NULL DEFAULT ''` and `note TEXT NOT NULL DEFAULT ''` to `expenses`. It also creates two empty tables, `category_rules(position INTEGER PRIMARY KEY, match_text TEXT NOT NULL, category TEXT NOT NULL)` and `app_settings(key TEXT PRIMARY KEY, value TEXT NOT NULL)`, so the Transactions session can save rules and notes without a second upgrade. The model keeps `note` but nothing shows it yet. The upgrade backs up the file first with `backUpBeforeUpgrade(db, 3, error)` (added in #24).
- **Display:** `ExpenseRow` gains `name`. A row with no name shows its category instead, as it does today.
- **View:** the expense sheet gets a Name field above the amount, and the history row shows the name next to the amount.

### Chart widgets: `src/view/Charts.h/.cpp`

Painted with `QPainter`, in the style of the current `WeeklySpendingPlot` (rounded bar tops, theme colors, no chart library).

- `BarChart`: takes groups of 1 or 2 values with a label each, for example `{"Mar", income, spend}`. Draws paired bars plus a legend, and scrolls sideways when there are more groups than fit. Tapping a group emits `groupSelected(int)`.
- `RingChart`: takes slices (value, color) and a center label and amount. Draws a ring with small gaps between slices and emits `sliceSelected(int)`.

Both widgets set an accessible name and description that list the values, because screen readers can't read a painting.

## Research update (2026-12-02)

From [feature-priorities.md](feature-priorities.md), based on the 2026 budgeting-app research. The page sessions all draw status and category colors, so these belong in `Theme` before they start:

- **Status tokens and a badge helper.** Three states, each with an icon and a word, so status never depends on color alone: ✓ On track (`#047857` light, `#34D399` dark), ▲ Watch (`#B45309` / `#FBBF24`), ! Over (`#BE185D` / `#F472B6`). The Over color is a magenta-crimson rather than pure red, so it stays distinct from green for red–green colorblind users. `Theme::statusBadge(state)` returns the label widget.
- **Category palette.** Okabe-Ito colors, designed for colorblind readers: `#0072B2`, `#E69F00`, `#009E73`, `#CC79A7`, `#56B4E9`, `#D55E00`, with gray `#94A3B8` for Other. Dark mode uses the same hues lightened about 15–20% (`#3B9AD9`, `#F0B84D`, `#33C29A`, `#DDA0C4`, `#8CCDF2`, `#F08A3E`, Other `#64748B`). Each category keeps its color on every page.
- **Contrast.** The hex values above are approximate. Check every pair against the app's real card colors in both themes (4.5:1 for text, 3:1 for bars and lines) and adjust before merging.
- **Chart widgets.** `RingChart` from #29 stays, used for the Budget page summary and the optional Spending ring. The page sessions add `BulletBar` (Budget) and `LineChart` (Home) to `src/view/Charts.*`.

## Files

- New: `src/view/*.h/.cpp` (above), `tests/test_expense_name.cpp`.
- Changed: `src/BudgetView.h/.cpp` (shrinks), `src/BudgetModel.h/.cpp`, `src/BudgetStore.cpp`, `src/BudgetDisplay.h`, `src/BudgetController.cpp`, `CMakeLists.txt`, `tests/test_schema_v2.cpp`, `README.md`.

## Steps

- [x] 1. Move each page into `src/view/`, one commit per page. Build and run all tests after each. — Done in one move-only commit (bfffac8) instead of one per page: every line moved as is, checked by a line-count script and pixel-identical screenshots of Home, Budgets, history and the expense sheet. Pages are `BudgetView` methods in per-page files, not page classes yet; each page session can extract its class when it builds the page.
- [x] 2. Add the Spending and Transactions tabs with placeholder pages. — ce4fc4a. The tab bar was rebuilt to fit five slots at 390px (even widths, icon above label).
- [ ] 3. Add `Expense::name` to the model with tests: trimmed, the 60-character limit, empty allowed.
- [ ] 4. Add the schema version 4 upgrade with tests: a version 3 file upgrades, keeps a `.v3-backup.sqlite`, and keeps every row.
- [ ] 5. Add the Name field to the expense sheet and the history row.
- [x] 6. Add `BarChart` and `RingChart`, then switch Home's weekly chart over to `BarChart` to prove it works. — Widgets in PR #29; Home's weekly graph is a `BarChart` inside the graph card (2648e7d). `WeeklySpendingPlot` is deleted.
- [ ] 7. Take screenshots of every page in light and dark mode, and compare them with the screens before the split.
- [ ] 8. Add the status tokens, the status badge helper, and the category palette to `Theme` (see Research update). Check each color's contrast in light and dark mode.

## Risks

- **A move breaks a signal connection or a tab order.** Mitigation: one page per commit, and the existing UI tests run after each one.
- **The version 4 upgrade lands at the same time as another schema change.** Mitigation: no other open pull request changes the schema once #22, #23, and #24 are merged.

## Open Questions

None.

## Approval Checklist

- [ ] The page split table is right.
- [ ] A 60-character name limit is fine.
- [ ] The tab order Home · Spending · + · Budgets · Transactions is fine.
