# Transactions: names, search, and category rules

## Original Request

> Transactions:
> Beside amount, add name of transaction
> Create rule ( to match transactions and category) like if it contains Walmart/target get add to category shopping ( allow the user to add but also have some common ones that add category automatically when user give the name but user can also swap category)

Part of [dashboard-roadmap.md](dashboard-roadmap.md). Starts after [feature-foundation.md](feature-foundation.md) is merged; the foundation already adds the expense name and an empty rules table.

## Goal

Let a student find any transaction by name, and stop picking the same category by hand for the same store every time.

Done means:

- The Transactions tab lists every expense, newest first, grouped by month with the month's total spend. Each row shows the category icon, the name (or the category when there's no name), the date, and the amount.
- A search box at the top filters by name as you type.
- A filter sheet narrows the list by category, tag, date range, and amount range, with **Apply** and **Clear filters**.
- Tapping a transaction opens a detail page: name and amount at the top, a category picker, and **Rename**, **Tags**, **Note**, and **Create rule**. Edit and Delete keep working as they do today.
- Typing a name in the expense sheet fills in the category from the first rule that matches. The user can still change it before saving.
- The app comes with built-in rules for common stores. The user can add, edit, reorder, and delete rules on a **Rules** page.
- Creating a rule shows how many existing transactions it matches and offers to recategorize them.
- Changing the category of a named transaction asks once: "Use Shopping for all Walmart?" with **Always** (creates the rule) and **Just this one**.

## Design

### Rules: `src/CategoryRules.h/.cpp` (Qt6::Core only, in `budget_model`)

```cpp
struct CategoryRule { QString matchText; QString category; };
std::optional<QString> categoryFor(const QString &name, const QVector<CategoryRule> &rules);
```

- A rule matches when the name contains `matchText`, ignoring case and extra spaces. "wal" matches "Walmart Purchase".
- The user's rules are checked first, in the order they set. Built-in rules are checked after them, so a user rule always wins.
- Built-in rules use the app's categories:

  | Category | Names that match |
  | --- | --- |
  | Groceries | Safeway, Trader Joe's, Whole Foods, Costco, Walmart, Target, Lucky |
  | Dining out | Starbucks, Chipotle, McDonald's, Panda Express, DoorDash, Uber Eats |
  | Transport | Uber, Lyft, Shell, Chevron, Caltrain, VTA, Clipper |
  | School supplies | Bookstore, Amazon, Staples |
  | Meal plan | Benson, SCU Dining |

  Built-in rules can be turned off one at a time but not deleted.
- Rules suggest a category only when the expense is created or renamed. They never change saved expenses on their own; that only happens when the user says yes in **Create rule**.

### Model and store

- `BudgetModel` gains `rules()`, `addRule`, `updateRule`, `moveRule`, `removeRule`, and a `disabledBuiltInRules` list. An empty match text or an unknown category is rejected.
- `BudgetStore` reads and writes the `category_rules` table the foundation created, and keeps the turned-off built-in rules under the `disabled_builtin_rules` key in `app_settings`. No schema version bump.
- `Expense::note` already exists from the foundation. This plan adds the 500-character limit and the UI for it.

### Search and filter

`BudgetController::transactionsScreen(TransactionFilter)` returns month groups of rows. Filtering happens in the controller, so it can be tested:

- `query`: name contains, ignoring case.
- `categories`, `tags`: any of the chosen ones; empty means all.
- `from` / `to` dates, and `min` / `max` amounts, each optional.

The Spending page and Home open this page with a filter already set, through `openTransactions(filter)`.

### View

- `src/view/TransactionsPage.*`: the list, search box, and filter sheet. The filter sheet docks to the bottom like the expense sheet.
- `src/view/TransactionDetailPage.*`: the detail page. It replaces the expense editor that #22 added.
- **Create rule** sheet: "Name contains [ ]" (prefilled with the transaction's name), a category picker, and a live "12 transactions match" list. **Save** asks "Also change these 12 to Shopping?" with **Change them** and **Only new ones**.
- **Rules** page, reached from the Transactions page header: user rules (reorderable), then built-in rules with an on/off switch each.

## Research update (2026-12-02)

From [feature-priorities.md](feature-priorities.md), based on the 2026 budgeting-app research:

- **Learn rules from corrections.** Budgeting apps that categorize well turn each correction into a rule, so the user rarely opens a rules page. When the user changes a named transaction's category on the detail page, a small sheet asks "Use Shopping for all Walmart?". **Always** creates a user rule with the transaction's name as the match text, then shows the existing **Create rule** recategorize question. **Just this one** changes only that transaction.
- The sheet doesn't appear when a user rule for that name already exists, or when the transaction has no name.

## Files

- New: `src/CategoryRules.h/.cpp`, `src/view/TransactionDetailPage.h/.cpp`, `tests/test_category_rules.cpp`, `tests/test_transaction_search.cpp`.
- Owned: `src/view/TransactionsPage.*`.
- Shared, additive: `src/BudgetModel.h/.cpp`, `src/BudgetStore.cpp`, `src/BudgetDisplay.h`, `src/BudgetController.h/.cpp`, `CMakeLists.txt`.

## Steps

- [ ] 1. `categoryFor` with tests: contains, case, spaces, user rule beats built-in, disabled built-in.
- [ ] 2. Rules in the model and store, with save-and-reload tests.
- [ ] 3. The category suggestion in the expense sheet. Test that a choice the user made by hand isn't overwritten.
- [ ] 4. `transactionsScreen` with filters, with tests for each filter and for combinations.
- [ ] 5. The Transactions page: month groups, search, filter sheet.
- [ ] 6. The detail page with rename, tags, and note.
- [ ] 7. Create rule with the match count and the "change existing" choice, plus the Rules page.
- [ ] 8. Screenshots in light and dark mode: empty list, long names, many tags, a filter with no results.

## Risks

- **A broad rule ("a") recategorizes everything.** Mitigation: match text must be at least 2 characters, and the match count shows before anything changes.
- **The detail page replaces #22's editor.** Mitigation: keep its tests and point them at the new page.

## Open Questions

None. The built-in store list above is the starting set.

## Approval Checklist

- [ ] Rules only suggest, and only change saved expenses when the user says yes.
- [ ] The filter list (category, tag, date, amount) is enough.
- [ ] A note field on transactions is wanted.
