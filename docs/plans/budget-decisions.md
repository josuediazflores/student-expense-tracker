# Budget decisions: explain the trade-off before it happens

## Original Request

> When there is a conflict in budget for example changing a budget category goes over the remaining budget, have a pop up that alarm the user about the change and provide them two option to increase total budget, explain what this would mean or affect, make it simple not too crowded. for example, this means that your monthly savings will go from X to Y, then present them with options instead of yes or no, something like, Yes I am fine with saving less or No I want to sustain my current monthly saving or something shorter that fills in the button box, or maybe just yes or no, because I know explaining this out help user to think about their decision and choice they make.
> This above is just an example. find other scenario similar to this and make implementation as well.

Part of [dashboard-roadmap.md](dashboard-roadmap.md). Built by the Budget session, right after [budget-page.md](budget-page.md), because it needs that plan's monthly budget.

## Goal

When a change would quietly cost the student something (savings, a budget that no longer fits, a category already over), stop once, say what changes in one line, and let them pick between two clear choices.

Done means:

- Each scenario below shows a **decision sheet** before the change is saved.
- The sheet says what changes as a **before → after** line, with real amounts.
- The two buttons say what they do ("Save less", "Keep my savings"), never just "Yes" and "No".
- Closing the sheet (✕, Escape, or tapping outside) changes nothing.
- One action never shows more than one sheet.

## The decision sheet

Docks to the bottom like the expense sheet, in the app's style, with 44px buttons.

```
┌───────────────────────────────────────┐
│ This goes over your monthly budget  ✕ │  ← title, one line
│                                       │
│ Monthly savings   $300.00 → $250.00   │  ← the one number that changes
│                                       │
│ Groceries would be $50 more than your │  ← one or two short lines, why
│ $700 monthly budget has room for.     │
│                                       │
│ [ Keep my savings ]  [  Save less  ]  │  ← two choices, the change on the right
└───────────────────────────────────────┘
```

- The before → after line turns red when the after amount is below zero.
- The right button applies the change. The left button takes a safe path that keeps the plan as it was, and its result is spelled out in the table below.
- Screen readers hear the title, the before → after line, and the reason, in that order.

## Scenarios

"Savings" means income − fixed bills − monthly budget, and only shows when the student entered an income. A student on an allowance (no income) sees their **monthly budget** change instead.

| # | When | Title | Before → after | Left button | Right button |
| --- | --- | --- | --- | --- | --- |
| 1 | A new or changed category budget makes the categories add up to more than the monthly budget. | This goes over your monthly budget | Savings (or Monthly budget) | **Keep my savings** (allowance: **Keep $700**): fills in the largest amount that still fits and stays in the editor | **Save less** (allowance: **Raise budget**): raises the monthly budget to fit, then saves |
| 2 | The student raises the monthly budget itself. | Raising your budget lowers savings | Savings | **Keep my savings**: puts back the old amount | **Save less**: saves |
| 3 | Any change (1, 2, 4, or 5) would make income − bills − monthly budget go below $0. Replaces that scenario's sheet. | You'd spend more than you earn | Each month: $X short (red) | **Go back** | **I'll cover it**: saves |
| 4 | A new fixed bill, or a higher one. | This bill lowers your savings | Savings | **Lower my budget**: lowers the monthly budget by the same amount, so savings stay | **Save less**: saves the bill only |
| 5 | The student lowers their income below bills + monthly budget. | Your budget no longer fits | Savings, ending below $0 (red) | **Fix my budget**: saves the income and opens the Budget page | **Keep for now**: saves the income only |
| 6 | An expense (new or edited) takes a category over its budget for the first time this period. | Groceries is $12.40 over | Groceries left: $8.00 → −$12.40 | **Leave it over**: saves as is | **Cover from savings**: saves, raises Groceries by $12.40 and the monthly budget with it (allowance: **Raise Groceries**) |
| 7 | The student lowers a category budget below what has already been spent in it. | Groceries has already spent $80.00 | Groceries left: $40.00 → −$20.00 | **Go back** | **Set $60 anyway**: saves |

Scenario 6 shows only the first time a category goes over in a period. Later expenses in that category keep the existing over-budget message, so logging coffee doesn't turn into a chore.

The existing duplicate-budget question (update, choose another category, or cancel) stays as it is.

## Design

### Controller: one pending decision at a time

The same pattern the app already uses for delete confirmations:

```cpp
struct DecisionPrompt {
    QString title, beforeLabel, before, after, reason, leftLabel, rightLabel;
    bool afterIsNegative = false;
};
enum class DecisionChoice { Left, Right, Dismiss };

// BudgetDisplay
virtual void askDecision(const DecisionPrompt &prompt) = 0;
// BudgetController
bool resolveDecision(DecisionChoice choice);
```

- `addBudget`, `updateBudget`, `setMonthlyBudget`, `saveIncomePlan`, `addExpense`, and `updateExpense` check their scenario first. If it applies, they keep the change as a pending decision and call `askDecision` instead of saving.
- `resolveDecision` re-checks that the data hasn't changed since the question was asked, the same way `resolveDelete` does. If it has, it says "Nothing was changed" and does nothing.
- Every amount is exact `DecimalCents` text, so "$12.40 over" matches the budget page to the cent.

### Checks: `src/BudgetDecisions.h/.cpp` (Qt6::Core only)

Pure functions, one per scenario, that take the model and the proposed change and return the prompt, or nothing. This is where the rules and the button text live, so they can be tested without the UI.

### View: `src/view/DecisionSheet.h/.cpp`

The bottom sheet shown above. `BudgetView::askDecision` opens it, and its buttons call `resolveDecision`.

## Files

- New: `src/BudgetDecisions.h/.cpp`, `src/view/DecisionSheet.h/.cpp`, `tests/test_budget_decisions.cpp`.
- Shared: `src/BudgetDisplay.h`, `src/BudgetController.h/.cpp`, `CMakeLists.txt`, and every test's fake display (it needs the new `askDecision`).

## Steps

- [ ] 1. `DecisionPrompt`, `askDecision`, and `resolveDecision`, with the "data changed meanwhile" check. Add `askDecision` to the test fake display.
- [ ] 2. Scenarios 1 and 2, with tests for an income student and an allowance student, and for the "largest amount that still fits" value.
- [ ] 3. Scenario 3, and a test that it replaces the other sheet instead of stacking.
- [ ] 4. Scenarios 4 and 5, from the monthly plan editor.
- [ ] 5. Scenario 6, including "first time this period only", and scenario 7.
- [ ] 6. `DecisionSheet` in light and dark mode. Check that both buttons fit their labels at the 375-pt width.
- [ ] 7. A screenshot of each scenario.

## Risks

- **Too many sheets feel like nagging.** Mitigation: one sheet per action, and scenario 6 only the first time.
- **Two pending questions at once** (a delete question and a decision). Mitigation: any new action ends the pending question, as `commitAndShow` already does.

## Open Questions

None.

## Approval Checklist

- [ ] The seven scenarios are the right ones.
- [ ] The button wording reads well.
