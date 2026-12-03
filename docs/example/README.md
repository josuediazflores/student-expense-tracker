# Saved budget example

[Download the SQLite database](budget.sqlite). This fictional student budget captures December 2, 2026. It includes four category budgets, 14 tagged purchases, monthly income, and three fixed bills.

## What to show in the demo

Open **Budgets → Groceries**. The student set aside **$100** for November 25 through December 8. The three grocery purchases are:

| Date | Purchase | Amount |
| --- | --- | ---: |
| Nov 27 | Pantry staples at Safeway | $12.50 |
| Dec 1 | Meal prep at Trader Joe’s | $23.75 |
| Dec 2 | Fruit at a produce stand | $5.99 |

Together, the purchases cost **$42.24**, leaving **$57.76** for groceries. On December 2, that covers **$8.25 per day** for the seven remaining days, including December 2. Home uses the computer’s current date for the daily allowance. The saved purchases and budget balance are available in **Budgets → Groceries** when you open the example later.

For a second walkthrough, look at the **Monthly plan** card on **Budgets**. The student has **$1,250** in monthly income and **$765** in fixed bills for shared rent, utilities, and a phone plan. That leaves **$485** before purchases. The November dining, transport, and school supply budgets show earlier spending in expense history.

## Open a demo copy on macOS

After [building the app](../../README.md#build-and-run), run this from the repository root. It launches the app with a fresh temporary profile and a writable copy of the sample. Run it again to reset the demo.

```sh
demo_profile="$(mktemp -d)" &&
  demo_data="$demo_profile/Library/Application Support/SCU Student Budget" &&
  mkdir -p "$demo_data" &&
  cp docs/example/budget.sqlite "$demo_data/budget.sqlite" &&
  env CFFIXED_USER_HOME="$demo_profile" ./build/app
```

To inspect the same file on any platform, open `budget.sqlite` in a SQLite browser. If you have the SQLite command-line tool, this lists the saved purchases:

```sh
sqlite3 -readonly -header -column docs/example/budget.sqlite \
  'SELECT date, category, amount_dollars, tags FROM expenses ORDER BY date;'
```
