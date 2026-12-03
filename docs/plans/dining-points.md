# Dining points tracker

## Original Request

> Yes, plan it

This answers "Do you want me to run `/plan` for the dining points tracker next?". The tracker is rank 1 in [feature-priorities.md](feature-priorities.md). It covers the "SCU dining points" section of REQUIREMENTS.md and the student research in "Building a Budgeting App in 2026" (sections 1.4 and 4.4).

Builds after the pages in [dashboard-roadmap.md](dashboard-roadmap.md) are merged, because it adds a card to Home and reuses the chart widgets.

## Goal

Tell an SCU student on a meal plan, at any point in the quarter, whether their points will last to finals and how many they're about to lose.

Done means:

- A student with a meal plan can set up the current quarter in under a minute: pick their plan, and the points and dates fill in.
- They can keep the balance current in one of two ways: copy the number from their phone wallet (**Update balance**), or log single purchases with an amount and a place.
- The Dining page shows the points left, a safe pace in points per day and per week, their own pace, and the projected balance at the end of finals, with a status badge.
- A line chart shows points left against SCU's straight-line pace for the quarter.
- Near the end of Fall or Winter, the page warns how many points will be lost beyond the 100 that carry over. In Spring, it warns about every leftover point.
- Dining Plus is tracked as its own balance that never expires. Adding money to it records a real expense in the Meal plan category.
- A card on Home shows the points left and the safe pace, and opens the Dining page. Students without a meal plan can hide it for good.
- Spending points doesn't count as spending in budgets or on the Spending page, because the plan was paid for up front.

## How SCU dining points work

From SCU's own pages, saved in `~/.claude/knowledge/scu-dining-points.md` (2026-12-02):

- Plans are points, not swipes. 1 point = $1, with cents. There is no meal count.
- 2026-27 points per quarter: Preferred 2,617, Basic 2,237, Junior/Senior 1,536, Apartment 336.
- At the end of Fall and Winter, up to 100 unused points carry into the next quarter if the student stays in campus housing. At the end of Spring, every unused point is lost. There are no refunds.
- Dining Plus is a separate balance the student buys. It is tax-free and lasts until graduation.
- SCU's pace chart is a straight line: the full balance at the start of week 1, falling by the same amount each week to about 0 after week 12. That's 218 points a week on Preferred and 186 on Basic.
- Students see their balance in the Mobile Credential in their phone wallet. SCU offers no export or API, so the app can't import it.
- SCU's pages don't say which venues take points, so the app doesn't assume one. "Benson" and "The Cellar Market" are suggested place names, and students can type any other.

2026-27 quarters, from the undergraduate calendar (classes start to last day of finals):

| Quarter | Starts | Ends |
| --- | --- | --- |
| Fall 2026 | 2026-09-21 | 2026-12-11 |
| Winter 2027 | 2027-01-04 | 2027-03-19 |
| Spring 2027 | 2027-03-30 | 2027-06-10 |

## Design

### Numbers: `src/DiningPoints.h/.cpp` (Qt6::Core only, in `budget_model`)

```cpp
enum class DiningWallet { Resident, DiningPlus };
enum class DiningEntryKind { Purchase, BalanceUpdate, DiningPlusTopUp };

struct DiningQuarter {
    QString name;               // "Winter 2027"
    QString plan;               // "Preferred", "Basic", "Junior/Senior", "Apartment", "Custom"
    QDate start, end;           // first day of classes, last day of finals
    qint64 startingCents;       // the plan's points, in cents
    qint64 carriedCents;        // 0 to 10000, from the quarter before
    qint64 setAsideCents;       // points kept back, e.g. for The Cellar Market at the end
};

struct DiningEntry {
    DiningWallet wallet;
    DiningEntryKind kind;
    QDate date;
    qint64 cents;               // Purchase and TopUp: the amount. BalanceUpdate: the new balance.
    QString place;              // trimmed, at most 40 characters, may be empty
};

DiningPace diningPace(const DiningQuarter &q, const QVector<DiningEntry> &entries,
                      const QDate &today);
```

Every amount is whole cents, the same as budgets.

- **Balance:** the starting points plus the carried points, minus each purchase. A balance update resets the balance to the number the student typed. Purchases logged before that date are already inside it, so only later purchases subtract.
- **Unlogged spending:** a balance update that's lower than the logged balance counts the difference as "Unlogged purchases" on that date. Pace and the chart then stay right for students who only copy their balance from their wallet.
- **Safe pace:** (balance − points set aside) ÷ days left, today and the last day of finals both counted, rounded down to the cent. The app shows it per day and × 7 per week, like the existing daily allowance.
- **Your pace:** points used so far ÷ days since the quarter started. It is hidden for the first 3 days, when it would swing too much.
- **Projected end balance:** balance − your pace × days left.
- **SCU pace line:** a straight line from the quarter's opening points to 0 on its last day. It matches SCU's chart, which has the same slope.
- **Status**, using the shared badges from [feature-foundation.md](feature-foundation.md):
  - **Over** (!): the projection runs out more than 3 days before the end, or the balance is below 0.
  - **Watch** (▲): the projection runs out before the end, or the balance is more than one week of SCU pace below the line.
  - **On track** (✓): otherwise.
- **Points you'll lose:** for Fall and Winter, the projected end balance minus 100 points, when that's above 0. For Spring, the whole projected end balance. The quarter's name decides which rule applies, and a **Custom** quarter uses the Spring rule.
- **Carry-over:** setting up a quarter right after a Fall or Winter quarter (starting no more than 30 days after it ended) fills in the carried points as the old quarter's final balance, capped at 100. The student can change it.

### Quarter presets: `src/DiningPresets.h/.cpp`

One table of the 2026-27 plans and quarter dates from the sections above, plus a comment saying to update it every summer from SCU's dining plans page and undergraduate calendar. Outside the table's dates, setup fills nothing in and the student types the dates. That keeps the app correct after 2027, just less automatic.

### Model and store

- `BudgetModel` gains `diningQuarters()`, `addDiningQuarter`, `updateDiningQuarter`, `diningEntries()`, `addDiningEntry`, `replaceDiningEntry` and `removeDiningEntry`. It rejects: an end date before the start date, negative amounts, carried points over 100, points set aside above the starting balance, and quarters that overlap.
- `BudgetStore` adds two tables: `dining_quarters(position INTEGER PRIMARY KEY, name, plan, start_date, end_date, starting_cents, carried_cents, set_aside_cents)` and `dining_entries(position INTEGER PRIMARY KEY, wallet, kind, entry_date, cents, place)`. This is the next schema version after whatever is merged (6, if Home's bill due day took 5). As before, the file is backed up before the upgrade.
- Whether the Home card is hidden is stored under the `dining_card_hidden` key in `app_settings`.
- **Dining Plus top-up** writes two things at once: a Dining Plus entry, and an expense named "Dining Plus" in the Meal plan category, because it's real money leaving the student's account. Deleting either one asks whether to delete the other.

### Screen: `DiningScreen` in `src/BudgetDisplay.h`

Text only, built by `BudgetController::diningScreen()`: the quarter title, points left, the safe pace lines, your pace, the projection, the status, the loss warning, the chart points, and recent entries.

### View

- `src/view/DiningPage.*`: pushed from the Home card, with a back arrow, not a sixth tab. Cards from top to bottom:
  1. **Points left**: a large number ("1,204.50"), the status badge, and "That's 31.20 a day, or 218.40 a week, until finals end Mar 19."
  2. **Pace**: a `LineChart` of points left by day against the dashed SCU pace line, plus the lines "You're using 26.10 a day" and "At this pace you'll end with 152 points".
  3. **Heads up** (only when it applies): "About 52 points won't carry over. Up to 100 roll into Spring; the rest are lost." In Spring it reads: "All points left after Jun 10 are lost. At this pace that's 152 points, about $152."
  4. **Dining Plus**: the balance and **Add money**.
  5. **Recent**: the last 10 entries. Tapping one edits it.
  - Two buttons at the bottom: **Update balance** and **Log purchase**.
- `src/view/DiningSheets.*` (all dock to the bottom, with 44px controls):
  - **Set up quarter**: plan buttons (Preferred, Basic, Junior/Senior, Apartment, Custom), then the quarter with its dates filled in, the carried points, and an optional "Keep some points for later" amount.
  - **Update balance**: one number field, "What does your wallet say?", with the logged balance shown underneath for comparison.
  - **Log purchase**: amount, date (today by default), a place picker (Benson, The Cellar Market, or type one), and Resident or Dining Plus.
- **Home card** (added to `src/view/HomePage.*`): "Dining points", the points left, the safe pace per week and the badge. With no quarter set up, it reads "Have an SCU meal plan? Track your points" with **Set up** and **Not now** (Not now hides it for good; Settings can bring it back).

### What stays out

- **Breaks:** Thanksgiving week and similar breaks still count as days. SCU's own chart doesn't skip them either. A later version can let students mark days away.
- **Venue rules:** the app shows spending per place but doesn't enforce any rule about where points work.
- **Import:** SCU has no export, so there is no import. The balance update covers this.

## Files

- New: `src/DiningPoints.h/.cpp`, `src/DiningPresets.h/.cpp`, `src/view/DiningPage.h/.cpp`, `src/view/DiningSheets.h/.cpp`, `tests/test_dining_points.cpp`, `tests/test_dining_store.cpp`.
- Changed: `src/BudgetModel.h/.cpp`, `src/BudgetStore.cpp`, `src/BudgetDisplay.h`, `src/BudgetController.h/.cpp`, `src/view/HomePage.*` (the card), the Settings sheet (the "Show dining card" switch), `CMakeLists.txt`, `README.md`, and REQUIREMENTS.md (status rows).

## Steps

- [ ] 1. Add `DiningPoints` with tests: balance after purchases and updates, unlogged purchases, safe pace rounding, your pace hidden for 3 days, projection, all three statuses, points lost in Fall vs. Spring, carry-over capped at 100, and the 30-day carry-over window.
- [ ] 2. Add `DiningPresets` with tests that the 2026-27 numbers match SCU's pages and that dates outside the table fill nothing in.
- [ ] 3. Add the model calls and their rules, with tests for every rejection.
- [ ] 4. Add the schema upgrade and store round trip, with tests: an older file upgrades, keeps a backup, and keeps every row; quarters and entries load back unchanged.
- [ ] 5. Add `DiningScreen` and `BudgetController::diningScreen()`, including the Dining Plus top-up that writes an expense, with controller tests.
- [ ] 6. Build the Dining page and sheets.
- [ ] 7. Add the Home card and the Settings switch.
- [ ] 8. Screenshot the Dining page in light and dark mode at the start, middle and end of a quarter, plus the Home card in both states.
- [ ] 9. Update README.md and the REQUIREMENTS.md status table.

## Risks

- **SCU changes its plans or rules.** Mitigation: the presets sit in one file with a yearly update note, and every number stays editable.
- **The carry-over rule is unclear.** SCU says "up to 100 points" carry over but doesn't say what happens to the rest. The app assumes the rest is lost and says "about" in the warning.
- **Students stop logging.** Mitigation: Update balance takes about 5 seconds, and the pace stays right without any logged purchases.
- **The schema version collides with another plan.** Mitigation: this plan takes the next free number when it starts, after the roadmap's pages are merged.

## Open Questions

None. Design calls were delegated; they are recorded above.

## Approval Checklist

- [ ] Spending points stays out of budgets and the Spending page, and only Dining Plus top-ups count as expenses.
- [ ] A card on Home and a pushed page, rather than a sixth tab, is the right place.
- [ ] The status thresholds (Over at 3 days short, Watch at one week behind) are right.
- [ ] The file list and steps are right.

## Clean Docs

2026-12-02, file mode (`docs/plans` is not yet committed). Verdict: **CLEAN**. No findings.
