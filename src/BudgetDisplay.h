#pragma once

#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

#include <array>
#include <optional>

// View-ready values, so a display never needs a Model type to draw the screen.
struct BudgetRow {
    QString category;
    QString total;
    QString period;
    QString perDay;
    QString spent;    // matching expenses: this category, inside the period
    QString balance;  // "$8.85 left" or "$4.00 over"
    bool overBudget = false;
    bool nearLimit = false;  // at least 80% spent but not over
    int spendingPercent = 0;
};

// A budget's current values, ready to fill the editing form.
struct BudgetForm {
    QString category;
    QString amount;  // plain dollars such as "80.00", so it can be typed back unchanged
    QDate startDate;
    QDate endDate;
};

// One line of the income-and-bills form, exactly as typed.
struct BillEntry {
    QString name;
    QString amount;
    QString dueDay;  // "5"; empty means no due day
};

// The saved monthly money and bills, ready to fill the form again.
struct IncomeForm {
    QString monthlyMoney;  // plain dollars such as "1200.00"; empty when none was given
    QVector<BillEntry> bills;
};

// A fixed monthly bill, formatted for the Recurring page.
struct BillRow {
    QString name;
    QString amount;  // "$650.00"
};

// The longest expense name a form accepts. The controller checks it matches the Model's limit.
constexpr int kExpenseNameMaxLength = 60;

// How an expense was paid; mirrors the Model's ExpensePayment, which this header may not
// include. An expense in Dining points is paid with points or Dining Plus; any other is Card.
enum class PaidWith { Card, DiningPoints, DiningPlus };

struct ExpenseForm {
    QString amount;  // plain dollar text, including any fractional cents
    QDate date;
    QString category;  // empty for an uncategorized expense
    QStringList tags;
    QString name;  // empty when the expense has no name
    QString note;
    QString subscriptionName;  // the active subscription this expense is a charge of; empty when none
    PaidWith paidWith = PaidWith::Card;
};

struct ExpenseRow {
    QString date;
    QString amount;
    QString category;  // "Uncategorized" when none was recorded
    QStringList tags;
    QDate dateValue;
    QString amountValue;  // exact plain dollar text for filtering
    QString name;  // empty when the expense has no name; pages show the category instead
};

struct BudgetDetails {
    QString category;
    QString period;
    QString totalBudget;
    QString totalSpent;
    QString plannedPerDay;  // the amount spread over every day of the period
    QString spending;  // "$71.15 of $80.00 spent"
    QString balance;   // "$8.85 left" or "$4.00 over"
    bool overBudget = false;
    QVector<ExpenseRow> expenses;  // newest first
};

struct ActiveBudgetRow {
    int shownRow;
    QString category;
    QString endDate;
    QString spending;
    QString balance;
    int spendingPercent;
    bool overBudget;
    QString dailyAllowance;  // "$0.80/day": what is left spread over the days left
    bool nearLimit = false;  // at least 80% spent but not over
};

struct WeeklySpendingBar {
    QString startLabel;
    QString period;
    QString amount;
    double fraction = 0;
    QDate start;    // the Sunday the week begins
    QString title;  // the Spending page's Week title, "Nov 29–Dec 5"
};

struct WeeklySpending {
    static constexpr int weekCount = 4;

    QString period;
    QString total;
    QString middleTick;
    QString topTick;
    std::array<WeeklySpendingBar, weekCount> weeks;
    bool hasSpending = false;
};

// The Spending page, or a Home graph built from it: one period split into steps.
enum class SpendingPeriod { Week, Month, Quarter, Year };

struct SpendingBar {
    QString label;   // under the bar: "Sun", "Dec 6", "Oct"
    QString period;  // the step in full, for screen readers: "Dec 6 to Dec 12, 2026"
    QString income;  // empty without an income plan
    QString spend;
    double incomeFraction = 0;  // bar heights as a share of the top tick, 0 to 1
    double spendFraction = 0;
};

struct SpendingSlice {
    QString category;
    QString amount;
    QString percent;  // "42%"; all of them add up to 100%
    double value = 0;  // approximate dollars, for the ring's proportions only
    bool isBills = false;
    QString change;  // "+$42.00 more", "$18.00 less", "Same", "New"; empty unless comparing
    // Share of the total for a plain split. Comparisons use the largest amount on either side.
    double fraction = 0;
    QString otherAmount;       // the other side's amount when comparing, "$0.00" if it had none
    double otherFraction = 0;  // the other side's bar length, on the same scale as fraction
};

// What the breakdown shows: this period's split, the average split, or either one compared.
enum class SpendingCompare { ThisPeriod, Average, VsAverage, VsLastPeriod };

struct SpendingScreen {
    SpendingPeriod period = SpendingPeriod::Month;
    QDate anchor;           // any day inside the period
    QString title;          // "December 2026", "Nov 29–Dec 5", "Q4 2026", "2026"
    QString selectionTitle;  // the selected bar's step, or the whole period: "Dec 6–12"
    bool hasIncome = false;
    QVector<SpendingBar> bars;
    QString topTick;
    QString middleTick;
    int selected = -1;  // the selected bar, or -1 for the whole period

    // For the selected bar, or the whole period.
    QString income;     // empty without an income plan
    QString spend;
    QString bills;       // the bills share, only while bills are included
    QString totalSpent;  // spend plus bills
    QString totalsNote;  // how the totals rows relate, one sentence per fact that applies
    QString net;         // income minus total spent; empty without income
    bool netNegative = false;
    bool hasBills = false;  // an income plan with bills, so the Include bills switch applies
    bool includeBills = true;
    QVector<SpendingSlice> slices;  // largest first
    QString breakdownLabel;  // the ring's center: "Total in December"
    QString breakdownTotal;  // the slices added up
    bool hasSpending = false;
    SpendingCompare compare = SpendingCompare::ThisPeriod;  // what the breakdown shows
    bool compareAvailable = true;  // false while a bar is selected: only This period applies
    QString compareNote;   // "Average of the last 4 months with spending", "Not enough history yet"
    QString compareTotal;  // "+$42.00 more than average", or the average total
    bool notEnoughHistory = false;  // an average was asked for but no earlier period has spending
    // The two sides of a vs. view, named and totaled; empty in any other view.
    QString compareCurrentName;  // this period's title
    QString compareOtherName;    // "November 2026" or "Average month"
    QString compareCurrentTotal;
    QString compareOtherTotal;
};

struct BudgetScreen {
    QString totalBudget;
    QString totalSpending;
    QString remaining;
    QVector<BudgetRow> budgets;
    QStringList activeBudgetCategories;  // unique categories with a budget active today
    QVector<ExpenseRow> expenses;  // newest first
    int spendingPercent = 0;
    QVector<ActiveBudgetRow> activeBudgets;  // soonest end date first
    QString dailyAllowance;  // the active budgets' allowances added up; empty when none
    QDate asOf;

    // From the monthly plan. Each is empty when the student left it out.
    QString monthlyMoney;
    QString monthlyBills;     // fixed bills added up
    QVector<BillRow> bills;   // in the order they were entered
    QString leftAfterBills;   // monthly money minus fixed bills; needs monthly money
    bool billsExceedMoney = false;
    // This calendar month, measured against monthly money minus bills. Empty without money.
    QString monthSpending;      // every expense dated this month
    QString leftThisMonth;      // money minus bills minus monthSpending; may be negative
    int monthSpendingPercent = 0;
    // Monthly money minus bills minus this calendar month's category budgets. Empty without
    // monthly money.
    QString leftToBudget;      // "$50.00" or "-$40.00"
    QString leftToBudgetLine;  // "$50.00 left to budget this month" or "$40.00 over your monthly money"
    bool leftToBudgetNegative = false;
};

// The user's answer to a duplicate-budget question.
enum class ConflictChoice { UpdateExisting, ChooseAnotherCategory, Cancel };

// The user's answer to a delete confirmation. DeleteBoth also deletes the linked item a
// linked question named; Delete removes only the item asked about.
enum class DeleteChoice { Delete, Cancel, DeleteBoth };

// A delete question about an item linked to another: a Dining Plus top-up and its expense.
struct LinkedDeletePrompt {
    QString message;
    QString bothLabel;  // "Delete both"
    QString oneLabel;   // "Delete top-up only", "Delete expense only"
};

// A change that would quietly cost the student something, explained before it is saved.
struct DecisionPrompt {
    QString title;
    QString beforeLabel;  // "Left to budget", "Groceries left"
    QString before;       // "$300.00"
    QString after;        // "$250.00", "-$12.40", "$50.00 short"
    QString reason;       // one or two short lines
    QString leftLabel;
    QString rightLabel;   // applies the change
    bool afterIsNegative = false;
    QString fitAmount;            // plain dollars Left puts back in the editor; empty otherwise
    bool leftOpensBudget = false; // Left also opens the Budgets tab
};

// The answer to a decision. Dismiss is closing the sheet: nothing changes.
enum class DecisionChoice { Left, Right, Dismiss };

// The controller pushes updates through this interface; the Model never sees it.
class BudgetDisplay {
public:
    virtual ~BudgetDisplay() = default;
    virtual void showScreen(const BudgetScreen &screen) = 0;
    virtual void showMessage(const QString &text, bool isError) = 0;
    // Asks how to handle a budget that clashes with an existing one. The answer comes back
    // later through BudgetController::resolveBudgetConflict.
    virtual void askBudgetConflict(const QString &message) = 0;
    // Asks the user to confirm deleting the item the message names. The answer comes back
    // later through BudgetController::resolveDelete.
    virtual void askDeleteConfirmation(const QString &message) = 0;
    // Asks for monthly money and fixed bills, right after the student's first budget is
    // added, unless they already answered. The answer comes back
    // later through BudgetController::saveIncomePlan or skipIncomeSetup.
    virtual void askIncomeSetup() = 0;
    // Explains a change before it is saved. Nothing is saved until the answer comes back
    // through BudgetController::resolveDecision.
    virtual void askDecision(const DecisionPrompt &prompt) = 0;
    // Asks whether to delete the linked item too. The answer comes back through
    // BudgetController::resolveDelete. A display without a three-choice question asks the
    // plain one instead.
    virtual void askLinkedDelete(const LinkedDeletePrompt &p) { askDeleteConfirmation(p.message); }
};

// What the Transactions page shows. Every part is optional; an empty filter shows everything.
struct TransactionFilter {
    QString query;           // the name contains this, ignoring case
    QStringList categories;  // any of these; "Uncategorized" matches an expense without one
    QStringList tags;        // any of these, ignoring case
    QDate from;              // inclusive; invalid means no start
    QDate to;                // inclusive; invalid means no end
    QString minAmount;       // dollar text such as "5" or "12.50"; empty means no minimum
    QString maxAmount;
};

// One expense on the Transactions page.
struct TransactionRow {
    int shownRow = -1;  // the row expenseForm, updateExpense and requestDeleteExpense take
    QString title;      // the name, or the category when there is no name
    QString name;       // empty when the expense has no name
    QString category;   // "Uncategorized" when none was recorded
    QString date;       // "Dec 2, 2026"
    QString amount;     // "$12.50"
    QStringList tags;
    QString note;
    QDate dateValue;
};

// One month of matching expenses, newest first.
struct TransactionMonth {
    QString title;  // "December 2026"
    QString total;  // the matching expenses in this month added up
    QVector<TransactionRow> rows;
};

struct TransactionsScreen {
    QVector<TransactionMonth> months;  // newest month first
    int matchCount = 0;                // expenses the filter kept
    int totalCount = 0;                // every expense
    int activeFilters = 0;             // filter parts in use, not counting the search text
    QString error;                     // a bad amount range; nothing matches while it is set
    QStringList categories;  // to choose from: rule categories, then any others in use, then
                             // "Uncategorized" when an expense has no category
    QStringList tags;        // every tag in use, sorted ignoring case
};

// One rule on the Rules page.
struct RuleRow {
    QString matchText;
    QString category;
    bool builtIn = false;
    bool enabled = true;  // always true for the student's own rules
    int row = -1;         // the student's rule's place in check order; -1 for a built-in rule
};

enum class RulesSection { Yours, BuiltIn };

struct RulesScreen {
    QVector<RuleRow> userRules;     // matching the search, in the order they are checked
    QVector<RuleRow> builtInRules;  // matching the search; checked after the student's own
    QStringList categories;         // what a rule may name
    QString search;                 // the search as used: trimmed, inner spaces collapsed
    int userTotal = 0;              // every rule of the student's, search or not
    int builtInTotal = 0;
    bool userCollapsed = false;     // the saved fold
    bool builtInCollapsed = false;
};

// "104", or "3 of 104" while searching; a section with no rules says "0".
inline QString rulesCountText(int shown, int total, bool searching) {
    return searching && total > 0 ? QStringLiteral("%1 of %2").arg(shown).arg(total)
                                  : QString::number(total);
}

// Whether a section shows its rows: never once closed during this search; otherwise when it is
// not folded, or when a search finds rows in it.
inline bool rulesSectionOpen(bool savedCollapsed, bool searching, int matches,
                             bool closedThisSearch) {
    if (closedThisSearch) return false;
    return !savedCollapsed || (searching && matches > 0);
}

// What saving a rule would do to the expenses already saved.
struct RulePreview {
    QString error;                    // why the rule cannot be saved; empty when it can
    int matchCount = 0;               // saved expenses whose name matches
    int changeCount = 0;              // of those, the ones in another category
    QVector<TransactionRow> matches;  // newest first
};

// How a budget is doing. Watch means at least 85% used, or spent ahead of today's pace.
enum class BudgetStatus { OnTrack, Watch, Over };

// One budget counted in a month on the Budgets tab.
struct BudgetMonthRow {
    int shownRow = -1;  // what budgetDetails and budgetForm take
    QString category;
    QString budgeted;   // "$300.00"
    QString actual;     // "$120.00": what counts toward this budget today
    QString remaining;  // "$180.00 left" or "$20.00 over"
    QString covers;     // "Covers Nov 15 – Jan 14"; empty for a budget of exactly this month
    double spentFraction = 0;  // actual / budgeted, 0 to 1: the bullet bar's length
    double paceFraction = -1;  // today's pace mark, 0 to 1; -1 when the budget is not running today
    BudgetStatus status = BudgetStatus::OnTrack;
};

// The Budgets tab for one calendar month.
struct BudgetMonthScreen {
    int year = 0;
    int month = 0;
    QString title;  // "December 2026 Budget"
    bool isCurrent = false;
    bool isPast = false;
    bool isFuture = false;

    // Summary card: spending against the month's category budgets added up.
    QString budgeted;          // "$500.00": the month's category budgets added up
    QString spent;             // every expense dated in the month, categorized or not
    QString leftToSpend;       // the ring's center: "$467.50", or "$20.00" when over
    QString leftToSpendLabel;  // "Left to spend", or "Over budget"
    QString leftOf;            // "of $500.00 budgeted"
    QString paceLine;  // "That's $29.21/day for the next 16 days.", "Final", "Starts Jan 1"
    double spentFraction = 0;  // spent / budgeted, 0 to 1: the ring's slice
    bool overBudget = false;   // spent is more than budgeted
    BudgetStatus status = BudgetStatus::OnTrack;
    // Monthly money minus bills minus budgeted. Each is empty without monthly money, and in
    // quarter mode.
    QString leftToBudget;      // "$50.00" or "-$40.00"
    QString leftToBudgetLine;  // "$50.00 left to budget" or "$40.00 over your monthly money"
    bool leftToBudgetNegative = false;

    // Monthly plan card. Empty texts are left out.
    bool hasPlan = false;  // monthly money or bills saved
    QString monthlyMoney;  // "$1,200.00"
    QString fixedBills;    // "$650.00"; empty without bills

    // The money card in quarter mode, as of today for every month shown. Empty in Monthly mode.
    bool quarterMode = false;   // the student budgets by quarter
    QString quarterTitle;       // "Fall 2026 · Sep 21 to Jan 3"; "Your dates · Jun 11 to Sep 20"; empty when no quarter holds today
    QString quarterMoney;       // "$3,000.00"; empty without an amount
    QString quarterBills;       // "$3,190.00"; empty without bills or without a quarter
    QString quarterLeft;        // left for the quarter, "$1,250.00" or "-$40.00"; empty without the week figures
    bool quarterLeftNegative = false;
    QString weekLeft;           // "$171.42" or "-$12.00"; empty without quarter money or a quarter
    QString weekLeftLabel;      // "Left to spend this week · Week 1 of 16"
    bool weekLeftNegative = false;
    QString quarterPrompt;      // "Add your quarter money" | "Set your quarter dates"; empty when neither is needed
    QString quarterPromptHint;  // the hint under the prompt

    // Categories card.
    QVector<BudgetMonthRow> categories;  // in the order the budgets were added
};

// The Set up your month sheet's values, ready to fill it again.
struct MonthPlanForm {
    QString monthlyMoney;  // plain dollars such as "1200.00"; empty when none was given
    QVector<BillEntry> bills;
    // The quarter fields, as of the day the sheet opens.
    bool quarter = false;          // the sheet opens in quarter mode
    QString quarterMoney;          // plain dollars "3000.00"; empty when none
    QString quarterHelp;           // the helper under the quarter money
    QString quarterTitle;          // as on the card; empty when dates are needed
    bool needsDates = false;       // no calendar quarter holds today: show Starts and Ends
    QDate customStart, customEnd;  // the saved custom dates, or null
};

// The quarter part of the sheet, exactly as typed. Dates are null unless the form needed them.
struct QuarterPlanEntry {
    QString moneyText;  // empty saves no quarter money
    QDate customStart, customEnd;
};

// What the Set up your month sheet sends, exactly as typed.
struct MonthPlanEntry {
    QString moneyText;  // empty saves no monthly money
    QVector<BillEntry> bills;
    // Set in quarter mode: saves the quarter money (and dates) with the bills; moneyText is
    // ignored and the saved monthly money kept.
    std::optional<QuarterPlanEntry> quarter;
};

// The quarter sheet's live line, as of the day it was opened.
struct QuarterPreview {
    QString line;    // "$2,810.00 to spread over 16 weeks" | "$190.00 more in bills than your quarter money"; empty when the amount is empty or does not parse, or dates are needed and missing or invalid
    QString detail;  // "$3,000.00 − $190.00 in bills for Fall 2026"; bills part left out without bills
    bool negative = false;
};

// The month sheet's live line, for the month it was opened for.
struct LeftToBudgetPreview {
    QString line;    // "$50.00 left to budget" or "$40.00 over your monthly money"; empty when the amount is empty or does not parse
    QString detail;  // "$1,200.00 − $650.00 in bills − $500.00 in December budgets"; bills part left out without bills
    bool negative = false;
};

// A fixed bill on Home's Upcoming card.
struct UpcomingBillRow {
    QString name;
    QString amount;  // "$650.00"
    QString due;     // "Due today", "Due tomorrow", "Due Fri, Dec 5", or "Monthly, no due date set"
    QDate dueDate;   // invalid without a due day
    bool subscription = false;  // a subscription's next charge rather than a bill
};

// Home's burn-up graph for the calendar month that holds today.
struct PaceGraph {
    QString title;              // "December 2026"
    int dayCount = 0;           // days in the month
    QVector<double> spent;      // running total in dollars, one per day from day 1 to today
    QVector<double> lastMonth;  // running total for every day of last month; empty if it had no spending
    double target = 0;          // the month's plan in dollars; 0 when there is none
    QString targetName;         // "$500.00 budgeted" or "$550.00 monthly money after bills"; empty without a target
    QString spentSoFar;         // "$412.30"
    QString paceLine;           // "$87.50 under pace", "$12.00 over pace", "On pace"; empty without a target
    bool overPace = false;
    double top = 0;             // the chart's top gridline in dollars
    QString topTick, middleTick;
    QString firstDay, lastDay;  // "Dec 1", "Dec 31"
};

// Joins a Home heading to its date or month; the view splits a heading at the last one.
inline const QString kHeadingSeparator = QStringLiteral(" · ");

// One row of the Dining page's Recent card. Points read like money without the $.
struct DiningEntryRow {
    int row = -1;   // what diningEntryForm, updateDiningEntry and requestDeleteDiningEntry take
    QString title;  // the place, "Purchase", "Balance update" or "Dining Plus added"
    QString detail; // "Thu, Dec 3", plus " · Dining Plus" and " · 12.30 unlogged" when they apply
    QString amount; // "-12.50", "+25.00" or "= 1,204.50"
    int expenseRow = -1;  // a purchase row: the expense's shown row (what expenseForm takes); -1 otherwise
};

// The Dining page's pace chart; maps onto LineChartData.
struct DiningChart {
    int dayCount = 0;          // days in the quarter
    QVector<double> values;    // points left at the end of each day from the start to today
    double referenceStart = 0; // the opening points: SCU's pace line falls from here to 0
    double top = 0;
    QString topTick, middleTick, firstLabel, lastLabel;  // "2,617", "1,309", "Jan 4", "Mar 19"
};

// Everything the Dining page shows for one day, for the current quarter.
struct DiningScreen {
    bool hasQuarter = false;
    QDate start, end;       // the shown quarter's dates; invalid without a quarter
    QString title;          // "Winter 2027 · Preferred"
    QString pointsHeading;  // "Points left · Thu, Dec 3"
    QString pointsLeft;     // "1,204.50"
    bool negative = false;
    BudgetStatus status = BudgetStatus::OnTrack;
    QString statusText;     // "On track", "Watch", "Over"
    QString safePace;       // "That's 31.20 a day, or 218.40 a week, until finals end Mar 19."
                            // before the start: "Winter 2027 starts Mon, Jan 4."; after the end: "Fall 2026 ended Dec 11."
    QString setAside;       // "150.00 kept for later"; empty when none
    QString yourPace;       // "You're using 26.10 a day"; "Your pace shows after 3 days." while hidden; empty before the start
    QString projection;     // "At this pace you'll end with 152 points" or "At this pace you'll run out around Mon, Mar 8"; empty without a projection
    QString headsUp;        // empty unless points lost round to at least 1 point in the last 21 days or after the end
    DiningChart chart;
    QString diningPlus;     // "45.00"
    bool diningPlusNegative = false;
    QVector<DiningEntryRow> recent;  // at most 10, newest date first (same date: later entry first)
    QString nextQuarter;    // after the end: "Set up Winter 2027" (a Law plan: its next semester) when a preset follows, else "Set up next quarter"; empty otherwise
};

// Home's dining points card.
struct DiningCard {
    enum class State { Hidden, Prompt, Quarter } state = State::Prompt;
    QString heading;  // "Dining points · Thu, Dec 3"
    QString amount;   // "1,204.50"
    QString line;     // "218.40 a week until Mar 19"; before the start "Starts Mon, Jan 4"; after the end "Fall 2026 ended Dec 11"
    BudgetStatus status = BudgetStatus::OnTrack;
    QString statusText;
    bool negative = false;
};

struct DiningPlanOption {
    QString plan;    // "Preferred"
    QString points;  // plain points such as "2617.00"; empty for Custom
    QString name;    // the term this plan fills in for today ("Fall 2026"); empty for Custom or outside the table
    QDate start, end;
};

// The Set up quarter sheet's starting values.
struct DiningSetupForm {
    int editing = -1;                // the quarter's index when editing, else -1
    QVector<DiningPlanOption> plans; // the six presets then Custom
    QString plan, name, points, carried, setAside;  // plain points; carried from the quarter that just ended
    QDate start, end;                // invalid when no preset quarter fits
};

// What the Set up quarter sheet sends, exactly as typed. Empty carried or set-aside text is 0.
struct DiningQuarterEntry {
    int editing = -1;
    QString plan, name, pointsText, carriedText, setAsideText;
    QDate start, end;
};

// Mirrors the Model's entry kinds, which this header may not include. An adjustment row's form
// is a BalanceUpdate: the sheet asks for the balance, and the controller saves the change.
enum class DiningEntryType { Purchase, BalanceUpdate, DiningPlusTopUp };

// A dining entry's values for the edit sheet.
struct DiningEntryForm {
    int row = -1;
    DiningEntryType type = DiningEntryType::Purchase;
    bool diningPlus = false;
    QString amount;  // plain points such as "12.50"
    QDate date;
    QString place;
};

// Everything Home shows, worked out for one day, so the view does no number logic of its own.
struct HomeScreen {
    QDate today;
    // From the quarter when it has a week for today, else from the active budgets.
    QString heroHeading, heroAmount;  // "Left to spend today · <date>", or "Remaining budget · <date>"
    QString heroDetail;               // "No active budgets today"; empty when a budget is active
    bool heroNegative = false;        // the quarter's today or the remaining amount is negative
    QString weekHeading, weekAmount;  // "Left to spend this week · <dates>"; empty without active budgets
    WeeklySpending weeks;             // four Sunday–Saturday weeks, this one last
    PaceGraph pace;
    QVector<UpcomingBillRow> upcoming;
    int upcomingDays = 14;  // the window's length, today included
    bool hasBills = false;
    QVector<TransactionRow> recent;          // at most 5, newest first, none dated after today
    QVector<BudgetMonthRow> closestBudgets;  // at most 3 of this month's, closest to limit first
    DiningCard dining;
    bool hasSubscriptions = false;
};

// One active subscription on the Budgets tab's Subscriptions card.
struct SubscriptionRow {
    QString name;
    QString amount;      // "$15.49"
    QString category;    // "Subscriptions"; "Uncategorized" when empty
    QString nextCharge;  // "Next charge today" | "Next charge tomorrow" | "Next charge Fri, Dec 5"
};

struct SubscriptionsScreen {
    QVector<SubscriptionRow> rows;  // soonest next charge first, then name A–Z
    QString monthlyTotal;           // "$27.48 a month"; empty without subscriptions
    QString yearlyTotal;            // "$329.76 a year"; empty without subscriptions
};

// A subscription's values for the edit sheet.
struct SubscriptionForm {
    QString name;
    QString amount;      // plain dollars such as "15.49"
    QString category;
    QString billingDay;  // "5"
};

// What the subscription sheet sends, exactly as typed. editing is the card's row, else -1.
struct SubscriptionEntry {
    int editing = -1;
    QString name;
    QString amountText;
    QString category;
    QString billingDayText;
};

// What the Match the columns step asks: which column is which. -1 means no such column.
struct CsvColumns {
    bool hasHeader = true;
    int date = -1, name = -1, amount = -1, debit = -1, credit = -1;
    bool spendingNegative = true;
};

// One new expense a CSV import would add.
struct ImportPreviewRow {
    int line = 0;
    QDate date;
    QString dateText;
    QString name;
    QString amount;      // "$12.50"
    QString amountText;  // "12.50"
    QString category;  // what the pill shows, always one the menu lists
    // The category the file itself gave (empty for Uncategorized), for a row from the app's own
    // export. Saved and compared instead of category until the student picks one in the sheet.
    std::optional<QString> fileCategory;
};

// What the import sheet shows before anything is saved.
struct ImportPreview {
    QString path, fileName, formatName;
    QString error;                   // whole-file problem; nothing else is set
    bool needsColumns = false;       // show Match the columns first
    QStringList columnTitles;        // header names, or "Column 1".."Column N"
    QVector<QStringList> samples;    // up to 2 sample values per column
    CsvColumns columns;              // the guess
    int rowsFound = 0, duplicates = 0, notSpending = 0, badRows = 0;
    QStringList badNotes;            // up to 5 "Line 7: no date"
    QVector<ImportPreviewRow> rows;  // new rows, file order
    QStringList categories;          // ruleCategories(), for the pill menu
    QString tagPrefix = QStringLiteral("Import ");  // the imported rows' tag, before the date
};

// What an import did, ready for the summary.
struct ImportResult {
    int added = 0, duplicates = 0, notSpending = 0, badRows = 0;
    QString total;
    QString tag;
    QString message;
    bool canUndo = false;
};
