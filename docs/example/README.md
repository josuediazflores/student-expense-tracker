# Saved budget example

[Download the SQLite database](budget.sqlite). This fictional student budget captures Thursday, December 3, 2026, near the end of Fall quarter at Santa Clara University. It holds one month of spending (November 4 to December 3) and everything the app can save:

- 16 category budgets, eight categories for November and the same eight for December
- 50 expenses: 33 card purchases with names, categories and tags, two subscription charges, one Dining Plus top-up and 14 dining purchases at Benson, The Cellar Market and Mission Bakery
- $1,400.00 of monthly money and three fixed bills
- two monthly subscriptions
- five category rules
- Fall 2026 dining points with one balance update and one Dining Plus top-up

## What to show in the demo

Open **Budgets**, switch to **November 2026**, and open **Groceries**. The student set aside **$210.00** for November. The five grocery purchases are:

| Date | Purchase | Amount |
| --- | --- | ---: |
| Nov 4 | Safeway Santa Clara | $38.42 |
| Nov 10 | Trader Joe's | $42.17 |
| Nov 17 | Safeway Santa Clara | $24.18 |
| Nov 22 | Trader Joe's | $36.84 |
| Nov 25 | Safeway Santa Clara | $51.06 |

Together, the purchases cost **$192.67**, leaving **$17.33** for groceries. In the same month, Transport has **$6.40** left of **$90.00** and Shopping has **$0.46** left of **$80.00**, so the month shows budgets that are close to their limit.

For a second walkthrough, look at the **Monthly plan** card on **Budgets**. The student has **$1,400.00** in monthly money and **$704.60** in fixed bills: rent share ($620.00), PG&E utilities ($54.60) and a T-Mobile phone plan ($30.00). That leaves **$695.40**. The category budgets add up to **$680.00** each month, so **$15.40** is still left to budget.

For a third walkthrough, open **Dining**. The student is on the Preferred plan with **2,617.00** points for Fall 2026 and keeps **150.00** points for The Cellar Market. The student set the balance to 540.00 on November 1, and 13 purchases paid with points since then cost **182.60**, so **357.40** points are left on December 3. The page shows **On track** and a safe pace of **23.04 points a day** for the nine days until finals end on December 11. The Dining Plus wallet holds **41.60**: a 50.00 top-up on November 9 less an 8.40 purchase at The Cellar Market.

The **Subscriptions** card lists Spotify Premium Student ($5.99, billed on the 12th) and iCloud+ 200 GB ($2.99, billed on the 3rd), **$8.98 a month** in total. Their charges appear in **Transactions** under Subscriptions. The Rules page shows five of the student's own rules, such as Safeway to Groceries and Caltrain to Transport. Two purchases, an ATM withdrawal and a Venmo payment, have no category, which shows how the app lists those.

The app uses the computer's current date for Home and for the current month. To see the numbers above on the screens that depend on today's date, set the computer's date to December 3, 2026. The November figures do not depend on the date.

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
  'SELECT date, name, category, amount_dollars, tags FROM expenses ORDER BY date;'
```

Dining purchases are expenses in the Dining points category, so this lists them with how each was paid:

```sh
sqlite3 -readonly -header -column docs/example/budget.sqlite \
  "SELECT date, name, amount_dollars, paid_with FROM expenses WHERE category = 'Dining points' ORDER BY date;"
```

This lists the Dining Plus top-up and the November 1 balance update:

```sh
sqlite3 -readonly -header -column docs/example/budget.sqlite \
  'SELECT entry_date, wallet, kind, cents FROM dining_entries;
   SELECT adjust_date, wallet, cents FROM dining_adjustments;'
```
