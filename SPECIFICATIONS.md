# Specifications

SCU Student Budget tracks purchases against category budgets. Students can also plan around monthly income and fixed bills. The [user requirements](REQUIREMENTS.md) describe the budgeting needs behind these features and proposals for later releases.

## Platform

- Language: C++17
- User interface: Qt 6 Widgets
- Storage: Qt SQL with SQLite
- Build: CMake 3.16 or later
- Tests: doctest, run with CTest
- Continuous integration: GitHub Actions builds the app and runs every test on each push and pull request

## Architecture

The app follows the model-view-controller pattern.

| Component | File | Responsibility |
| --- | --- | --- |
| Model | `src/BudgetModel.*` | Holds budgets, expenses, and the optional income plan, validates entries, and calculates totals. It does not depend on Qt Widgets, the view, or the controller, so it can be unit tested on its own. |
| Exact money | `src/DecimalCents.*` | An exact decimal number of cents used for spending and remaining balances. It adds, subtracts, and compares decimal digits directly, so fractional cents are never rounded or lost to floating-point error. |
| Controller | `src/BudgetController.*` | Receives raw input from the view, coordinates model actions and persistence, and pushes view-ready screens and messages through `BudgetDisplay`. |
| Display interface | `src/BudgetDisplay.h` | Holds view-ready screen data and the interface used by the controller to update the view. |
| View | `src/BudgetView.*` | Qt Widgets forms and tables. It shows data and passes user input to the controller. It holds no business rules or Model types. |
| Store | `src/BudgetStore.*` | Loads and saves validated model data in SQLite. It is separate from the Model, which has no storage dependency. |
| Entry point | `src/main.cpp` | Creates and connects the store, model, controller, and view, then starts the Qt event loop. |

The test executable links the Model, Controller, Store, Qt Core, and Qt SQL, but not Qt Widgets. Model and Controller behavior can be tested without creating the GUI.

## Data model

### Money

Budget amounts are stored as whole cents in a signed 64-bit integer (`qint64`). For example, $12.50 is stored as `1250`.

The model represents total spending and remaining budget as `DecimalCents`, which keeps fractional cents exactly. For example, $12.345 is stored as `1234.5` cents. `DecimalCents::toString()` returns the value in cents as text, and a `DecimalCents` can be compared directly with a whole number of cents.

The model uses integer and decimal arithmetic to calculate these totals.

### Budget

| Field | Type | Rule |
| --- | --- | --- |
| `category` | `QString` | Required. Surrounding spaces are removed before saving. |
| `amountCents` | `qint64` | Zero or greater. |
| `startDate` | `QDate` | Required and valid. |
| `endDate` | `QDate` | Required, valid, and on or after `startDate`. |

### Expense

Each expense is stored as a record with an exact amount, date, optional category, and a list of tags. Tags are trimmed, non-empty, no longer than 16 Qt text units, and unique without regard to case for each expense. The entry field prevents typing or pasting beyond the limit; the model also rejects overlong tags. Tags are separate from the category, do not affect budget calculations, and are saved with the expense. Expenses without a category are shown as Uncategorized.

### Monthly income and fixed bills

The monthly plan can hold an income amount, any number of fixed bills, or both. Income and bill amounts must be nonnegative amounts in whole cents. Each bill with an amount needs a name. The app trims each name and omits form rows whose amount is blank. It rejects a list whose total exceeds the 64-bit integer limit.

The app prompts for the plan after the first budget is created. Skipping saves an empty plan so the prompt stays dismissed after a restart. The student can enter or revise the plan from **Budgets** at any time.

## Business rules

### Adding a budget

`BudgetModel::addBudget(budget, error)` returns `true` and saves the budget when every rule passes. Otherwise it returns `false`, sets `error` to a message for the user, and leaves all saved data unchanged. Rules are checked in this order:

1. Amount is negative: "Budget amount cannot be negative."
2. Start or end date is missing or invalid: "Choose valid start and end dates."
3. End date is before start date: "End date cannot be before start date."
4. Category is empty or only spaces: "Choose a category."
5. Adding the amount would overflow the combined total: "Total budget is too large."
6. Another budget with the same category covers at least one of the same days. The comparison ignores case and surrounding spaces. The app can still load overlapping budgets saved by earlier versions.

On success, `error` is cleared.

### Daily amount

`Budget::amountPerDay()` returns the budget amount in dollars divided by the number of days in its period. The count includes both the start and end dates, so a budget from October 1 to October 31 covers 31 days and a single-day budget keeps its full amount.

Home also calculates a spending allowance for each active budget. It subtracts matching expenses from the budget and divides what is left by the number of days from today through the end date, rounding down to the cent. A fully spent or overspent budget contributes $0.00. Home adds these allowances to show how much the student can spend today.

### Totals

- Total budget is the sum of every saved budget's amount.
- Total spending is the sum of every accepted expense.
- Remaining budget is total budget minus total spending. It can be negative, including by a fraction of a cent, when the user overspends.
- A purchase counts toward a particular budget when its category matches, ignoring case, and its date falls between that budget’s start and end dates, inclusive. Deleting a budget preserves its purchases in expense history and in total spending.
- When income is entered, **Monthly plan** shows income minus fixed bills, then subtracts all expenses dated in the current calendar month to show what is left this month. For example, $1,200 of income, $850 in bills, and $60 in purchases leaves $290. This calculation is separate from category budget balances.

### Adding an expense

`BudgetModel::addExpense(amountDollars, error)` takes the amount as decimal text in dollars, either a `QString` or a C string. For example, pass `"12.99"` for $12.99.

- The model converts the text to cents by shifting decimal digits, so `"12.99"` becomes exactly `1299` cents and `"12.345"` becomes exactly `1234.5` cents. Nothing is rounded.
- Accepted text is ASCII digits with an optional decimal fraction, such as `"12"`, `"12.99"`, or `"0.00001"`. Surrounding spaces are removed first.
- Zero is a valid amount, including `"0"` and `"-0.000"`.
- The model rejects empty text, missing values (`nullptr`), negative amounts, text that is not a plain decimal (such as `"abc"`, `"$5"`, `"1,000"`, `"1e3"`, or `"+5"`), and any total spending above 9,223,372,036,854,775,807 cents.
- Numbers passed directly, such as `addExpense(12.99)` or `addExpense(1299)`, are rejected. The input layer must pass the user's original text so a floating-point conversion cannot change the value first.
- A rejected expense sets `error` and leaves every total unchanged. A successful expense clears `error`.

## User interface

- A budget form with a category drop-down (Meal plan, Groceries, Dining out, Transport, School supplies, Other), a dollar amount field, and start and end date pickers. The start date defaults to today and the end date to one month later. Students can add and edit budgets. Deleting a budget requires confirmation.
- An expense form with a category drop-down that defaults to Uncategorized, a dollar amount field, a date picker defaulting to today, and an Add tag button. Added tags appear as bubbles in their own area and are cleared after a successful expense save. Saving records the purchase. Deleting an expense from history requires confirmation.
- Recent activity, expense history, and budget transactions show as many full tag pills as fit, followed by a **Show tags** button when additional tags are hidden. The button opens the full tag list. Selecting an expense in history enables editing its amount, date, category, and tags. Clicking a tag in the editor opens a prefilled text dialog to change it; hovering the chip highlights it, while hovering its remove control highlights only the **×**. Tags can also be added or removed, and saving replaces the full tag list.
- Expense history has a live, case-insensitive partial-text search across tags and category toggles for budgets active today. **Uncategorized** and **No active budget** have separate toggles. All toggles are selected by default; **Select all** and **Deselect all** switch them together. Search and category filters apply together.
- Expense history has optional inclusive minimum and maximum amount fields. Blank means unbounded. Values use non-negative plain decimal dollars and compare exactly without floating-point rounding; malformed input and a minimum greater than the maximum display inline validation feedback.
- Expense history date filters provide **Any year**, **Any month**, and **Any day** defaults. Year options come from dates in the history; every month and day is always available, and each component filters independently. **Reset dates** clears only the date filters. Date, amount, tag search, and category filters apply together.
- Home shows the remaining budget, daily allowance, recent purchases, and a weekly spending chart covering the last 28 days. Selecting a week shows spending for each of its seven days.
- Budgets shows a monthly plan card for income and fixed bills and cards for category budgets. Opening a budget shows its period, planned spending per day, amount spent, balance, and matching purchases. Each budget shows a warning at 80% spent and an overspending warning when spending exceeds its amount.
- A newest-first expense history. Selecting an entry enables editing its amount, date, category, and tags. Clicking a tag opens a prefilled editor; a separate control removes it. Saving replaces the selected record, preserves fractional cents, and recalculates the affected budgets. Cancel discards the draft.
- Settings can export budgets and expenses to CSV, including tags, or clear the saved budgets, expenses, income, and fixed bills.
- Feedback messages for rejected actions, successful changes, and persistence failures. Duplicate overlapping budgets for the same category prompt the user to update the existing budget, choose another category, or cancel.

## Persistence

The app reads `budget.sqlite` from the per-user application data folder on startup and saves changes in a single SQLite transaction. It holds a lock on the file while open. A failed load prevents subsequent saves from overwriting unreadable data. If a save fails, the app reports the error and the last committed data stays on disk.

The [ER diagram](docs/diagrams/er-diagram.pdf) shows all nine tables defined in [BudgetStore.cpp](src/BudgetStore.cpp), with every column's type, `NOT NULL`, default and `CHECK` as SQLite stores them. The schema declares no foreign keys. The diagram's dashed lines R1 to R6 are the links the app makes by matching values, such as purchases to budgets by category and date, and its legend explains each one.

| Table | SQLite columns | How the app uses the records |
| --- | --- | --- |
| `budgets` | `position INTEGER PRIMARY KEY`, `category TEXT`, `amount_cents INTEGER`, `start_date TEXT`, `end_date TEXT` | Each budget has a nonempty category, a whole-cent amount, and an inclusive date range. |
| `expenses` | `position INTEGER PRIMARY KEY`, `amount_dollars TEXT`, `date TEXT`, `category TEXT`, `tags TEXT`, `name TEXT`, `note TEXT` | Dollar text preserves fractional cents. An empty category means Uncategorized. Tags are a JSON array of strings with a default of `[]`. |
| `category_rules` | `position INTEGER PRIMARY KEY`, `match_text TEXT`, `category TEXT` | The student's own rules, in the order they set. A rule suggests its category when an expense name contains its text. |
| `app_settings` | `key TEXT PRIMARY KEY`, `value TEXT` | Saved settings as text, such as the budget period, the monthly budget, the quarter money and switched-off built-in rules. |
| `income_plan` | `id INTEGER PRIMARY KEY`, `monthly_income_cents INTEGER` | The only permitted ID is `1`. An absent row means setup is unanswered. A saved row with `NULL` income means the student entered no regular income. |
| `fixed_bills` | `position INTEGER PRIMARY KEY`, `name TEXT`, `amount_cents INTEGER`, `due_day INTEGER` | Each row records one recurring monthly bill in whole cents. Its position preserves entry order. `due_day` is `NULL` for a bill saved before due days existed. |
| `dining_quarters` | `position INTEGER PRIMARY KEY`, `name TEXT`, `plan TEXT`, `start_date TEXT`, `end_date TEXT`, `starting_cents INTEGER`, `carried_cents INTEGER`, `set_aside_cents INTEGER` | One row per dining quarter, with its meal plan, starting and carried points, and the points set aside for the Cellar Market. |
| `dining_entries` | `position INTEGER PRIMARY KEY`, `wallet TEXT`, `kind TEXT`, `entry_date TEXT`, `cents INTEGER`, `place TEXT` | Dining purchases, Dining Plus top-ups and balance updates. `wallet` is `resident` or `dining_plus`; `kind` is `purchase`, `balance_update` or `dining_plus_top_up`. |
| `subscriptions` | `position INTEGER PRIMARY KEY`, `name TEXT`, `amount_cents INTEGER`, `category TEXT`, `billing_day INTEGER`, `last_charged_month TEXT` | Monthly subscriptions. The app logs each month's charge as an expense and records the month in `last_charged_month`. |

All non-key columns are required except `monthly_income_cents` and `due_day`. Dates are stored as `yyyy-MM-dd`. On save, the store numbers the rows of each list from zero, so a record's position can change when an earlier item is deleted. When the student skips setup, it saves the plan row with `NULL` income and an empty bill list.

The current `PRAGMA user_version` is **4**. Before upgrading a version 1, 2 or 3 file, the app makes a backup named like `budget.sqlite.v3-backup.sqlite`. If the name already exists, it chooses a timestamped name. The upgrades add expense category, then tags, then name, note, `category_rules` and `app_settings`. Each upgrade commits only after all saved records load successfully. The store creates the income, bill, dining and subscription tables if needed when opening the database, without changing the version.

## Testing

Every `.cpp` file in `tests/` is compiled into one test executable. Only `tests/test_main.cpp` defines `main()`. Run the tests with:

```sh
cmake -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Persistence and monthly-plan behavior are covered by [store tests](tests/test_budget_store.cpp), [migration tests](tests/test_schema_v2.cpp), and [income setup tests](tests/test_income_setup.cpp). The suite also checks [deletion across restarts](tests/test_delete_persistence.cpp), [daily allowances](tests/test_daily_allowance.cpp), and [weekly spending totals](tests/test_budget_controller.cpp).

The table lists selected unit tests from the original implementation.

| Test file | Author | Covers |
| --- | --- | --- |
| `test_budget_totals.cpp` | Troy Capela | Several budgets add up to the total budget |
| `test_expense_totals.cpp` | Xiaochao Zhou | Multiple expenses update spending and remaining budget |
| `test_expense_invalid_inputs.cpp` | Xiaochao Zhou | Invalid expense inputs are rejected without changing totals |
| `test_expense_precision.cpp` | Xiaochao Zhou | Exact fractional cents, tiny expenses, negative fractional balances, and numeric limits |
| `test_decimal_cents.cpp` | Xiaochao Zhou | Exact decimal arithmetic: addition, subtraction, comparison, signs, zero, and invalid text |
| `test_budget_per_day.cpp` | Huy Tran | Daily amount calculation across single days, month boundaries, leap years, and a quarter |
| `test_budget_rules.cpp` | Huy Tran | Budget validation rules, same-day budgets, category trimming, overflow limits, and error reporting |
