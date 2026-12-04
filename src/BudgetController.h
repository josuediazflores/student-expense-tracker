#pragma once

#include "BudgetAlerts.h"
#include "BudgetDisplay.h"
#include "BudgetPeriod.h"
#include "SpendingAdvisor.h"

#include <QDate>
#include <QJsonArray>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>
#include <optional>

// Forward-declared so the View, which includes this header, cannot reach Model types.
class BudgetModel;
class BudgetStore;
struct BudgetDecision;

class BudgetController {
public:
    explicit BudgetController(BudgetModel &model);
    ~BudgetController();
    // Non-owning. A non-null display is shown the current screen at once.
    void setDisplay(BudgetDisplay *display);
    // Non-owning and nullable. With a store set, every successful action is saved.
    void setStore(BudgetStore *store);
    // Replaces the model with the saved data and shows it, or shows why it could not.
    // Calls loadSaved(QDate::currentDate()).
    bool loadSaved();
    // Then posts the subscription charges due on or before today.
    bool loadSaved(const QDate &today);
    bool exportCsv(const QString &path, QString *error = nullptr) const;
    // Also removes the income plan, so the next launch asks the setup question again.
    // Saves the empty budget before clearing the screen or discarding pending actions.
    bool deleteAllData(QString *error = nullptr);
    BudgetScreen screen() const;
    // Everything Home shows for the given day: hero, weeks, pace, Upcoming, Recent, Budgets.
    HomeScreen homeScreen(const QDate &today) const;
    // The first day of the same kind of period, moves steps earlier (moves < 0) or later.
    QDate shiftSpendingPeriod(SpendingPeriod period, const QDate &anchor, int moves) const;
    // The Spending page for the period of this kind that holds anchor. selected picks one
    // bar for the totals and the breakdown, or -1 for the whole period. compare picks what
    // the breakdown shows; a selected bar always shows This period.
    SpendingScreen spendingScreen(SpendingPeriod period, const QDate &anchor, int selected = -1,
                                  bool includeBills = true,
                                  SpendingCompare compare = SpendingCompare::ThisPeriod) const;
    // Expenses matching the displayed budget's category and inclusive dates.
    std::optional<BudgetDetails> budgetDetails(int shownRow) const;
    // The displayed budget's values for the editing form, or nothing for a bad row.
    std::optional<BudgetForm> budgetForm(int shownRow) const;

    // A budget that clashes with an existing one is not added: the display is asked what
    // to do, the request is kept, and this returns false.
    bool createBudget(const QString &category, const QString &amountText,
                      const QDate &startDate, const QDate &endDate);
    // Carries out the answer to the last question. True when the choice was carried out;
    // false when nothing was pending, the update was rejected, or it asks a decision first.
    bool resolveBudgetConflict(ConflictChoice choice);
    bool updateBudgetAmount(int row, const QString &amountText);
    // Replaces every field of the displayed budget. It follows the add rules, except that an
    // overlap the budget already had is allowed.
    bool updateBudget(int shownRow, const QString &category, const QString &amountText,
                      const QDate &startDate, const QDate &endDate);
    // An expense in Dining points is paid with points, or Dining Plus when diningPlus is true;
    // any other is paid by card.
    bool addExpense(const QString &amountText, const QDate &date,
                    const QString &category = QString(), const QStringList &tags = {},
                    const QString &name = QString(), bool diningPlus = false);
    // True once a Dining Plus top-up or adjustment is saved: the + sheet offers the wallet switch.
    bool hasDiningPlus() const;

    // True until the student saves or skips the income setup.
    bool needsIncomeSetup() const;
    // The saved income and bills for editing; empty fields when there are none.
    IncomeForm incomeForm() const;
    // Empty income text means no monthly money. A bill line with no amount is left out, so
    // a suggested name the student did not use costs nothing; an amount needs a name.
    bool saveIncomePlan(const QString &incomeText, const QVector<BillEntry> &bills);
    // Records that the setup was answered without income or bills, so it is not asked again.
    bool skipIncomeSetup();
    std::optional<ExpenseForm> expenseForm(int shownRow) const;
    bool updateExpense(int shownRow, const QString &amountText, const QDate &date,
                       const QString &category);
    // Keeps the expense's current name and note.
    bool updateExpense(int shownRow, const QString &amountText, const QDate &date,
                       const QString &category, const QStringList &tags);
    // Sets the name too; the note is kept.
    bool updateExpense(int shownRow, const QString &amountText, const QDate &date,
                       const QString &category, const QStringList &tags, const QString &name);
    // shownRow counts rows as the screen shows them. A valid row asks the display to confirm
    // and returns true; a bad row is an error. While a delete is waiting for its answer,
    // another request is refused: it shows nothing and returns false.
    bool requestDeleteBudget(int shownRow);
    bool requestDeleteExpense(int shownRow);
    // Carries out the answer to the pending delete question. True when the choice was carried
    // out; false when nothing was pending or the named item is no longer where it was.
    bool resolveDelete(DeleteChoice choice);
    // Carries out the answer to the pending decision question. True when the change was saved;
    // false when it was dismissed, nothing was saved, nothing was pending, or the data changed
    // after the question was asked.
    bool resolveDecision(DecisionChoice choice);

    // Sets every field of the expense, including its note. The overloads without diningPlus
    // keep the expense's current wallet.
    bool updateExpense(int shownRow, const QString &amountText, const QDate &date,
                       const QString &category, const QStringList &tags, const QString &name,
                       const QString &note);
    bool updateExpense(int shownRow, const QString &amountText, const QDate &date,
                       const QString &category, const QStringList &tags, const QString &name,
                       const QString &note, bool diningPlus);

    // The Transactions page: matching expenses grouped by month, newest first.
    TransactionsScreen transactionsScreen(const TransactionFilter &filter = {}) const;
    // The category the rules suggest for a typed name, or empty when none matches.
    QString suggestCategory(const QString &name) const;
    // The rules matching the search (blank shows all), with the totals before it.
    RulesScreen rulesScreen(const QString &search = QString()) const;
    // Saves the fold with no message; true when it changed the model.
    bool setRulesSectionCollapsed(RulesSection section, bool collapsed);
    // How many saved expenses a rule would match, before it is saved.
    RulePreview previewRule(const QString &matchText, const QString &category) const;
    // Adds a rule at the end of the student's rules. With changeExisting, every saved
    // expense the rule matches moves to its category in the same save.
    bool addRule(const QString &matchText, const QString &category, bool changeExisting);
    bool updateRule(int row, const QString &matchText, const QString &category);
    bool moveRule(int from, int to);
    bool removeRule(int row);
    bool setBuiltInRuleEnabled(const QString &matchText, bool enabled);
    // True when changing this expense's category should offer "Use X for all Y?": it has a
    // name and none of the student's own rules matches that name.
    bool offersRuleFor(int shownRow) const;

    // The Dining page for the quarter holding today, else the latest that ended, else the
    // next to start.
    DiningScreen diningScreen(const QDate &today) const;
    // The Set up quarter sheet: today's preset quarter, or the current quarter when editing.
    DiningSetupForm diningSetupForm(const QDate &today, bool editCurrent = false) const;
    // Adds a quarter, or updates entry.editing.
    bool saveDiningQuarter(const DiningQuarterEntry &entry);
    // Saves the adjustment that makes the balance at the end of date read the typed number. A
    // Resident update must fall inside a quarter; Dining Plus never expires.
    bool updateDiningBalance(const QString &pointsText, const QDate &date, bool diningPlus);
    // Adds the top-up and a "Dining Plus" card expense in Dining points in one save, through the same
    // path as addExpense, so a budget it takes over asks first.
    bool addDiningPlus(const QString &amountText, const QDate &date);
    // row counts as DiningScreen::recent does. Editing a top-up moves its linked expense too.
    // A purchase row is an expense: no form, and editing or deleting it here is refused.
    std::optional<DiningEntryForm> diningEntryForm(int row) const;
    bool updateDiningEntry(int row, const QString &amountText, const QDate &date,
                           const QString &place, bool diningPlus);
    // A top-up with a linked expense asks the linked question; any other entry the plain one.
    bool requestDeleteDiningEntry(int row);
    // Saves the Home card's setting and shows the screen.
    bool setDiningCardHidden(bool hidden);
    bool diningCardHidden() const;

    // Adds every charge due on or before today, once per subscription and month, in one save,
    // with no budget question. Does nothing while a decision is waiting. Returns how many it
    // added; a failed save adds none.
    int postDueSubscriptions(const QDate &today);
    // The expense sheet with Repeats every month on: saves the expense and a subscription from
    // it (plus any catch-up charges up to today) in one save, through the same decision path
    // as addExpense.
    bool addRepeatingExpense(const QString &amountText, const QDate &date, const QString &category,
                             const QStringList &tags, const QString &name, const QDate &today);
    SubscriptionsScreen subscriptionsScreen(const QDate &today) const;
    // row counts as subscriptionsScreen orders them.
    std::optional<SubscriptionForm> subscriptionForm(int row) const;
    // A new one charges first on the billing day's next date counting today, and posts at once
    // when that is today. An edit keeps the last charged month.
    bool saveSubscription(const SubscriptionEntry &entry, const QDate &today);
    // Removes the subscription; its past charges stay in Expenses.
    bool cancelSubscription(int row);
    // Cancels the active subscription the shown expense is a charge of.
    bool cancelSubscriptionForExpense(int shownExpenseRow);

private:
    // Subscription indices in the order subscriptionsScreen shows them.
    QVector<qsizetype> shownSubscriptionOrder() const;
    bool removeSubscriptionAndShow(qsizetype index);
    void endPendingQuestions();
    // A successful action shows successMessage, in error style when it carries a warning.
    bool commitAndShow(bool succeeded, const QString &error, const QString &successMessage,
                       bool successIsWarning = false);
    bool showSavedExpense(qsizetype index, QString message);
    // Model indices in the order the screen shows them, so a shown row maps to its item.
    QVector<qsizetype> shownBudgetOrder() const;
    QVector<qsizetype> shownExpenseOrder() const;

    // The budget createBudget was asked for, and the index of the budget it clashes with.
    // Plain fields because this header may not include the Model's Budget type.
    struct PendingBudget {
        qsizetype conflictIndex;
        QString category;
        qint64 amountCents;
        QDate startDate;
        QDate endDate;
    };

    // A copy of the item a delete question named, so resolveDelete removes it only if it is
    // still at index. Plain fields for the same reason as PendingBudget.
    struct PendingDelete {
        enum class Kind { Budget, Expense, DiningEntry } kind;
        qsizetype index;
        QString category;     // a dining entry's place
        QString amountCents;  // exact DecimalCents text
        QStringList tags;
        QDate startDate;      // an expense's or dining entry's date
        QDate endDate;        // budgets only
        QString diningType;   // a dining entry's wallet and kind
    };
    // The item at a Model index, or nothing when the index is out of range.
    std::optional<PendingDelete> deleteCandidate(PendingDelete::Kind kind, qsizetype index) const;
    // A prompt without bothLabel asks the plain delete question with its message.
    bool askDelete(const PendingDelete &candidate, const LinkedDeletePrompt &prompt);
    // Indices into the Model's diningLedger() in the order DiningScreen::recent shows them.
    QVector<qsizetype> shownDiningOrder() const;
    // Keeps the change and asks the display about it. Always false: nothing was saved yet.
    bool askDecision(BudgetDecision decision);
    // Saves the change made on `next`, or asks the decision instead when there is one.
    bool saveOrAsk(BudgetModel next, std::optional<BudgetDecision> decision,
                   const QString &message);
    // Saves an expense change made on `next`, unless it takes a category over and asks first.
    bool saveExpenseChange(BudgetModel next, qsizetype index, const QString &message);
    // Ends any pending question, then saves `next` before keeping it, so a failed save changes
    // nothing: it shows failure followed by the save error and returns false. On success it
    // shows the new screen; the caller shows its own message.
    bool keepIfSaved(BudgetModel next, const QString &failure);

    // A copy of an expense the last import added, so undo removes it only while it is
    // unchanged. Plain fields for the same reason as PendingBudget.
    struct ImportedExpense {
        QDate date;
        QString amountCents;  // exact DecimalCents text
        QString name;
        QString category;
        QStringList tags;
    };

    BudgetModel &model_;
    BudgetDisplay *display_ = nullptr;
    BudgetStore *store_ = nullptr;
    std::optional<PendingBudget> pending_;
    std::optional<PendingDelete> pendingDelete_;
    std::unique_ptr<BudgetDecision> pendingDecision_;
    // Budgets already asked about an expense taking them over, by budgetKey. In memory only, so a
    // new session asks once more.
    QSet<QString> askedOverBudgets_;
    // What undoLastImport removes, until the next import. In memory only: after a restart the
    // tag is the way back.
    QVector<ImportedExpense> lastImport_;
    QString lastImportTag_;

public:
    // The Budgets tab for one calendar month, as of today (or the given day, for tests).
    BudgetMonthScreen budgetMonthScreen(int year, int month) const;
    BudgetMonthScreen budgetMonthScreen(int year, int month, const QDate &today) const;
    // Saves the period choice at once; the quarter money and dates stay as saved.
    bool setBudgetPeriod(BudgetPeriodKind kind);
    BudgetPeriodKind budgetPeriod() const;
    // The saved monthly plan and quarter fields, for the Set up your month sheet, as of today.
    // The first calls the second with QDate::currentDate().
    MonthPlanForm monthPlanForm() const;
    MonthPlanForm monthPlanForm(const QDate &today) const;
    // Saves the monthly money and bills together, or neither. Empty money text saves none;
    // bill lines follow saveIncomePlan's rules. With entry.quarter it saves the quarter money
    // (and the dates, when sent) instead of the monthly money, all or nothing.
    bool saveMonthPlan(const MonthPlanEntry &entry);
    // The quarter sheet's live line for the typed amounts: the money less the bills prorated
    // to today's calendar quarter, or to the typed dates when no calendar quarter holds today.
    QuarterPreview previewQuarter(const QString &moneyText, const QVector<BillEntry> &bills,
                                  const QDate &customStart, const QDate &customEnd,
                                  const QDate &today) const;
    // The sheet's live left-to-budget line for the typed amounts, against the category budgets
    // counted in year/month. Bill lines follow the save rules. Empty when the money is empty
    // or any typed amount does not parse.
    LeftToBudgetPreview previewLeftToBudget(const QString &moneyText,
                                            const QVector<BillEntry> &bills, int year,
                                            int month) const;

    // Reads a CSV file and says what an import would add, without saving anything.
    ImportPreview previewCsvImport(const QString &path) const;
    // The same, with the columns the student matched by hand.
    ImportPreview previewCsvImport(const QString &path, const CsvColumns &columns) const;
    // Adds the preview's rows, with the categories the student chose; today names the tag and
    // note.
    ImportResult importCsvRows(const ImportPreview &preview, const QDate &today);
    // Removes what the last import added. False when there is nothing to undo.
    bool undoLastImport();

    // Category budgets near or past their limit and bills due in the next 3 days, as of today.
    // thresholdPercent goes through validAlertPercent. Order: Passed (most over first), then
    // BillDue (soonest first), then Nearing (highest share first); ties by name A–Z.
    QVector<BudgetAlert> alerts(const QDate &today, int thresholdPercent) const;

    // Says what importing these Plaid /transactions/sync "added" transactions would add, like a
    // CSV preview: same rules, duplicate checks and Undo, tagged "Bank <Mon d>".
    ImportPreview previewBankImport(const QJsonArray &transactions) const;

public:
    // The aggregates the spending plan sends, as of today: no names, notes or tags.
    AdvisorInput spendingPlanInput(const QDate &today) const;
    // Sets this period's budget for each recommendation: updates the category's budget whose dates
    // are exactly this period, else creates one through createBudget (same validation and
    // over-allocation questions). Stops at the first change that is refused or asks a question.
    // Returns how many budgets it set.
    int applySpendingPlan(const SpendingPlan &plan, const QDate &today);
};
