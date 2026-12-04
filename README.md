# SCU Student Budget

A CSCI 187 desktop app built with Qt Widgets, C++, and SQLite using the [course project template](https://github.com/jadekandel/CSCI-187-Template). Students can set category budgets, plan for income and bills, log purchases, and check how much they can spend today.

[Watch the silent demo (4:30)](https://drive.google.com/file/d/1WlGkhS7lxB1RaxJ5rOjelh6bBvnI53vG/view) · [Project documents and saved example](docs/README.md)

## Requirements covered

- Set an initial amount, start date, end date, and category for each budget. To edit one, open its card on **Budgets**, choose **Edit budget**, and select **Save changes** after updating its category, amount, or dates.
- View the combined budget total and each budget's amount per day.
- Each card on **Budgets** shows spending and the remaining balance for that category and date range. Open the card to see the budget period, planned amount per day, and matching purchases.
- Reject negative amounts and end dates before start dates in the model.
- Record expenses with an amount and a date (today by default) in the GUI. From **Home → Recent transactions → View all**, select a transaction and choose **Edit expense** to change its amount, date, or category. Saving updates the affected budgets and spending totals.
- View total spending, remaining budget (negative when overspent), and a newest-first list of expenses.
- To delete a budget, open its card on **Budgets** and choose **Delete budget**. To delete a purchase, select it in expense history and choose **Delete expense**. The app asks you to confirm first. **Deletes can't be undone.**

The planned daily amount includes both the start and end dates.

- **Budget warnings.** A budget with 80% or more spent is near its limit and shows in amber on Home and in the Budgets table; one that is over shows in red. Saving an expense says where its budget now stands, for example "Expense saved. Dining out has used 88% of its budget: $8.85 left." or, in red, "Expense saved. Dining out is $3.15 over budget."
- **Daily spending allowance.** Home's top card shows the amount you can spend today, large, with "Left to spend today · Thu, Dec 3" under it, then the week's amount with "Left to spend this week" and its dates (Sunday to Saturday). Both come from the active category budgets: each budget's left amount is spread over its days left, today and the last day included, and rounded down to the cent, so following them never overspends; a budget that is used up or over allows $0.00. With no active budget the card shows "Remaining budget" and "No active budgets today". The card never shows month figures.
- **SCU dining points.** A card on Home shows the points left today and the safe pace per week, and opens the **Dining** page. Students without a meal plan choose **Not now** to hide it; Settings brings it back. **Set up quarter** fills in the points and dates from SCU's 2026-27 plans (Preferred, Basic, Junior/Senior, Apartment, Grad, Law) or takes a **Custom** amount. Students keep the balance current with **Update balance** (the number in their phone wallet) or **Log purchase** (amount, date and place; points work at Benson and The Cellar Market). SCU has no export for meal-plan balances, so the app has no import. The page shows the safe pace per day and per week, the student's own pace, the projected balance at the end of finals, a status badge, and a chart of points left against SCU's straight-line pace. Near the end of Fall or Winter, and of the Law Fall semester, it warns how many points won't carry over (up to 100 do); in Spring and on Custom plans it warns about every leftover point. **Dining Plus** is its own balance that never expires; **Add money** also saves a "Dining Plus" expense in Meal plan, and deleting either one asks about the other. Points spending never counts in budgets or on the Spending page, because the plan was paid for up front. The data lives in two extra tables in the same file, without changing the schema version.

- **Monthly money and fixed bills.** After a student adds their first budget, the **Set up your month** sheet slides up and asks for one amount (income, an allowance, or the most they want to spend each month) and their fixed monthly bills, with Rent, Utilities, and Phone suggested; both parts are optional, and a bill with no amount is left out. **Skip for now**, Escape, or clicking outside the sheet skips the step and the app does not ask again; **Set up** or **Edit** on the Budgets tab's money card opens the sheet later. The Budgets Summary shows Left to budget, the monthly money minus fixed bills minus the month's category budgets, in red with "$X over your monthly money" when negative. The plan is saved in two extra tables in the same file without changing the schema version, so older builds can still open the file, and **Delete Data** in Settings removes it, so the next first budget asks again.
- **Quarter budget period.** The Budgets tab's money card switches between **Monthly** and **This quarter**; quarter mode takes one lump sum (a financial aid refund or an allowance), takes out the monthly bills prorated to the quarter, and spreads the rest over the quarter's Sunday-to-Saturday weeks, re-spreading leftover money or overspending over the weeks left. Quarter dates come from SCU's 2026-27 calendar, where a break belongs to the quarter before it; past it, the student sets their own start and end dates. In quarter mode Home's top card shows Left to spend today and this week from the quarter. The choice and amount are saved as settings in the same file without a schema version change, and **Delete Data** clears them.
- **Subscriptions.** Turning on **Repeats every month** while logging an expense starts a subscription from it: its name, amount, category (Subscriptions unless another is picked) and the day of the month. The **Subscriptions** card on the Budgets tab lists each one with its amount and next charge, plus the monthly and yearly total; **Add** starts one without an expense, and tapping one edits or cancels it. Each active subscription saves a real expense on its billing day (the last day in shorter months), so it counts in Spending, budgets and Home like any other expense. When the app opens after missed months it adds each missed charge once, and it never adds the same month twice. Charges the app adds by itself never ask about going over a budget. **Cancel subscription**, on the card or on a charge's detail page, stops future charges and keeps every past one. Home's **Upcoming** card shows charges due in the next 14 days, tagged Subscription. The data lives in one extra table in the same file, without changing the schema version; an existing file is backed up once before the table is added.
- **Alerts.** Home shows an alert card at the top when a category budget active today reaches the share of its budget the student chose (80% unless changed), when it reaches or goes past its limit, and when a fixed bill with a due day is due today, tomorrow or the day after. Each alert puts the amount first ("$3.15 over", "$15.00 left", "$650.00") and a pill that says what its colour means: ▲ Watch, ! Used up, ! Over or ● Bill due. The card shows three alerts and a **Show more** link for the rest, and **×** hides an alert until its period ends: the budget's dates, or the bill's due date. While the app is open, each alert also posts one system notification per period; on platforms that can't show one, nothing is posted. Settings has **Budget alerts at**, from 50% to 100% in steps of 5. Saving an expense that goes over still asks first; CSV imports and subscription charges never ask and only update the card. The percent and the list of hidden or announced alerts are kept in the app's settings, not in the data file.
- **Saving.** The app saves budgets and expenses after every successful change and loads them when it starts, so they remain available after the app is closed and reopened. If the saved file can't be loaded, the app says so and doesn't overwrite it.
- **Exporting.** CSV exports include each expense's tags in a separate Tags column, separated by `; `. A `;` or `\` inside a tag is written with a backslash in front (`\;`, `\\`).
- **Entering amounts.** The GUI provides budget entry and update, expense entry, the totals, and the expense list. You type amounts as dollar text, and the model validates them.
- **Duplicate budgets.** Adding a budget for a category that already has one in an overlapping time frame doesn't create a second budget. The app tells you about the existing budget and lets you update it, choose another category, or cancel.
- **Expense categories.** New expenses default to Uncategorized, and you can choose a budget category instead. Saved expenses can be recategorized in Expense history using **Edit expense**. Expenses without a category appear as Uncategorized.
- **Expense history filters.** Search tags as you type, set optional inclusive minimum and maximum amounts, filter by year, month, and day independently, or filter by category using toggles for categories with a budget active today, plus separate **Uncategorized** and **No active budget** toggles. Amount bounds accept non-negative decimal dollars, and blank fields mean no bound. Invalid values and a minimum greater than the maximum show inline feedback. Date filters can be combined in any order, and **Reset dates** clears them; all years, months, or days remain included when left unselected. All categories are selected by default; **Select all** and **Deselect all** switch them together.
- **Expense tags.** Add one or more tags while logging an expense. Home, expense history, and budget details show as many full tag pills as fit, plus a **Show tags** button to view all tags when some do not fit. In the expense editor, hovering a tag highlights the chip; hovering its remove control highlights just the **×**. Click tag text to edit it; tags can also be added alongside the amount, date, and category.
- **Upgrade backup.** The first time the app opens and upgrades an older data file, it first copies the file to a backup named after its old version, such as `budget.sqlite.v3-backup.sqlite` for a version 3 file, in the same folder. If that name already exists, it uses a timestamped name instead. It never replaces an existing backup.
- **Expense names (data only).** Each expense can store a name, such as "Walmart", of up to 60 characters, and a note of up to 500. Version 4 of the data file adds both, plus empty tables for category rules and app settings that later pages will use. Nothing on screen shows them yet.
- **Bank import (Plaid sandbox).** Choose **Import** > **From your bank (Plaid sandbox)** to pull sample transactions from Plaid's sandbox test bank, not a real account, into the same preview as a CSV import. The app reads your sandbox keys from `PLAID_CLIENT_ID` and `PLAID_SECRET`, or asks for them once in a sheet. A second import fetches only transactions that are new since the last one you kept. **Import** > **Disconnect bank** forgets the connection.
- **AI spending plan.** **Get a spending plan** on the Budgets tab sends this period's budget totals to Claude (`claude-sonnet-5-5`) and shows a one-sentence summary, 3 to 5 suggested category budgets with a reason each, and how much is left to spend this week. **Apply as budgets** sets them as this month's (or this quarter's) budgets after one confirmation, through the same checks as Add budget. Data sent: category totals only (budgets, spending, 3-month averages, money, bills and dining points), never expense names, notes or tags. To set the key, export `ANTHROPIC_API_KEY` before opening the app, or paste the key into the sheet, which saves it in the app's settings on this device.

## Design diagrams

- **ER diagram:** [View on GitHub](docs/diagrams/er-diagram.png), [PDF](docs/diagrams/er-diagram.pdf), [editable draw.io file](docs/diagrams/er-diagram.drawio).
- **CRC diagram:** [PDF](docs/diagrams/crc-diagram.pdf), [editable draw.io file](docs/diagrams/crc-diagram.drawio).

The ER diagram shows all ten tables in `budget.sqlite`, with every column, type and key as the app creates them. The database declares no foreign keys, so the diagram's relationships are links the app makes by matching values, such as an expense to a budget by category and date. The CRC diagram has one card for each class or module in `src/`, grouped by layer, including the AI spending plan and the Plaid bank import.

## Build and run

Install CMake 3.16 or later, a C++17 compiler, and Qt 6 with the Widgets and SQL modules. The template's CMake file requires Qt 6. On macOS with Homebrew, `brew install cmake qt` installs the build tools.

```sh
cmake -B build
cmake --build build
```

On macOS, open `build/SCU Student Budget.app` from Finder. You can also run `./build/app` on macOS or Linux. On Windows, run `app.exe` from the generated build configuration directory. GitHub Actions builds the app and runs unit tests on pushes and pull requests.

## Run the unit tests

After building, run:

```sh
cd build
ctest --output-on-failure
```

`tests/test_expense_totals.cpp` contains Xiaochao Zhou's test. It starts with a $100.00 budget, adds expenses of $12.50, $23.75, and $5.99, and checks spending and remaining budget after each addition. The final totals are $42.24 spent and $57.76 remaining. Overspending produces a negative remaining balance.

`tests/test_expense_invalid_inputs.cpp` contains independent cases for missing amounts (`nullptr`), malformed text, negative amounts, unsupported numeric argument types, and amounts that would overflow. Rejected inputs must provide an error and leave total spending, remaining budget, and the allocated budget unchanged.

`tests/test_expense_precision.cpp` contains separate cases for preserving fractional cents, exact decimal accumulation, tiny positive expenses, negative fractional remaining balances, and the supported numeric limit. `tests/test_decimal_cents.cpp` verifies the underlying exact decimal arithmetic.

The user-facing `addExpense()` API takes **decimal text in dollars**, using `QString` or UTF-8 C-string input. Pass `"12.99"` for $12.99; the model converts it exactly to `1299` cents by shifting decimal digits. Pass `"12.345"` for $12.345; it remains `1234.5` cents. Fractional cents are retained without rounding or truncation. Adding `"12.505"` and `"23.755"` produces exactly `3626` cents ($36.26). Small positive amounts are retained, and overspending produces a negative fractional remaining balance.

Spending and remaining balances use `DecimalCents`, an exact decimal value backed by decimal digits. Read its canonical cents representation with `.toString()`; these getters no longer return `qint64`, because that would discard fractional cents. Existing whole-cent comparisons remain valid. Budget allocations stay in integer cents. Spending remains limited to the exact value of `qint64::max()` cents, including its fractional boundary.

Amounts enter the function as text so binary floating-point arithmetic cannot alter a value before validation. The expense path performs only decimal parsing and integer digit operations. `addExpense(12.99)`, integer arguments, and externally constructed `DecimalCents` arguments are rejected; callers must supply the original text rather than first converting it to a number. Numeric-looking text is now valid, while text such as `"abc"` remains invalid. Internal cents insertion is private.

The text format uses ASCII digits with an optional decimal fraction, such as `"12"`, `"12.99"`, or `"0.00001"`. Surrounding whitespace is trimmed; leading zeros and extra fractional digits are retained numerically. Exponents, currency symbols, grouping commas, internal whitespace, a leading plus, and missing integer or fractional digits are rejected. Negative amounts are rejected; textual zero, including `"-0.000"`, is valid. Empty text, `nullptr`, NaN/infinity text, booleans, native numeric values, and totals exceeding exactly `9223372036854775807` cents are rejected without changing balances.

Tests use the vendored doctest header. Each new test file should include `doctest.h`; only `tests/test_main.cpp` defines the test runner.

## Project structure

- `src/BudgetModel.*`: holds budgets and expenses, validates rules, and calculates totals. It has no dependency on the view, the controller, or storage.
- `src/DecimalCents.*`: preserves fractional cents with exact decimal arithmetic.
- `src/BudgetController.*`: receives requests from the view as raw text and dates, calls the model, formats money and dates as strings, and pushes the result to the display.
- `src/BudgetDisplay.h`: the abstract interface the controller uses to show a screen or a message. It holds only view-ready strings.
- `src/BudgetView.*`: Qt Widgets forms and tables. It implements `BudgetDisplay`.
- `src/BudgetStore.*`: saves the model to a SQLite file and loads it back through the model's public, validated functions. Expense amounts are stored as exact dollar text, so fractions of a cent are kept. It refuses to save after a failed load, so a file it could not read is never overwritten. It holds a lock file (`<file>.lock`) while open, so a second window on the same file cannot load or save.
- `src/main.cpp`: creates the store, model, controller, and view and connects them. The data is saved in `budget.sqlite` in the per-user app data folder, which on macOS is `~/Library/Application Support/SCU Student Budget/`.
- `tests/CheckLayering.cmake`: the layering check that `ctest` runs as the `layering` test.
- `src/PlaidClient.*` and `src/PlaidImport.*`: the bank import. `PlaidClient` is the only code that uses the network and fetches new Plaid sandbox transactions; `PlaidImport` turns them into rows for the CSV import preview.

The layers follow strict MVC:

- The model knows nothing about the controller, the view, or storage; the store sits beside the model and the controller calls it.
- The view calls only the controller and cannot include the model's headers, so it never sees model types.
- The controller mediates between them and updates the view through `BudgetDisplay`.
- The model owns the money and points rules: subscription charges, how an expense is paid, dining balances and dates, and how full a budget is. The controller turns what the model works out into screen text.

CMake builds the model and controller as libraries that do not link Qt Widgets, and `CheckLayering.cmake` fails the `layering` test if a source file includes a header it should not, such as a Widgets header in the model or `BudgetModel.h` in the view.

## Run the end-to-end tests

The end-to-end tests open the real window on a temporary database and click through the main flows, offscreen.

```sh
cd build
ctest -R e2e_tests --output-on-failure
```

CI runs them with the other tests.
