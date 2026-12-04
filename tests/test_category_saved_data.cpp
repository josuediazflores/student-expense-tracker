// Saved data and the 12 student categories (feature CATS). The files here are built with raw
// SQL the way the previous build wrote them: the six old category names on expenses and
// budgets, a student rule for each, and the built-in "Walmart" turned off. They must load
// unchanged and save back unchanged, and a file that uses the new categories must reload.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "CategoryRules.h"
#include "persistence_test_support.h"

#include <QJsonArray>
#include <QJsonDocument>

#include <memory>

using namespace persistence_test;

namespace {
const QString kUserVersion = QStringLiteral("PRAGMA user_version");

struct ExpenseSpec {
    QString amount;         // dollars as saved
    QString expectedCents;  // what the model shows back
    QDate date;
    QString category;
    QStringList tags;
    QString name;
    QString note;
};

struct BudgetSpec {
    QString category;
    qint64 cents;
};

const QDate kNov1(2026, 11, 1);
const QDate kNov30(2026, 11, 30);

// One saved expense per old category, plus two whose names the new rules would file
// differently: the saved category must stay as it was.
const QVector<ExpenseSpec> &oldExpenses() {
    static const QVector<ExpenseSpec> list = {
        {"12.345", "1234.5", QDate(2026, 11, 3), "Meal plan", {"campus"}, "SCU Dining plan", "fall"},
        {"45.2", "4520", QDate(2026, 11, 4), "Groceries", {"weekly", "Costco"}, "Walmart #1",
         "with Sam"},
        {"18", "1800", QDate(2026, 11, 5), "Groceries", {}, "Target run", ""},
        {"9.99", "999", QDate(2026, 11, 6), "Dining out", {}, "Boba Guys", ""},
        {"3.5", "350", QDate(2026, 11, 7), "Transport", {}, "Lime scooter", ""},
        {"60", "6000", QDate(2026, 11, 8), "School supplies", {"fall"}, "Amazon order", ""},
        {"7", "700", QDate(2026, 11, 9), "Other", {}, "", "gift card"},
    };
    return list;
}

const QVector<BudgetSpec> &oldBudgets() {
    static const QVector<BudgetSpec> list = {
        {"Meal plan", 25000}, {"Groceries", 40000},       {"Dining out", 15000},
        {"Transport", 8000},  {"School supplies", 12000}, {"Other", 5000},
    };
    return list;
}

// A student rule for each old category; "Walmart" -> Groceries is the one the plan names.
const QVector<CategoryRule> &oldRules() {
    static const QVector<CategoryRule> list = {
        {"SCU cafe", "Meal plan"}, {"Walmart", "Groceries"},       {"boba", "Dining out"},
        {"Lime", "Transport"},     {"Cal Copy", "School supplies"}, {"gift", "Other"},
    };
    return list;
}

// The built-in "Meal plan" is "Dining points" now: loading a file saved before the rename gives
// the new name in expenses, budgets and the student's rules (docs/plans/dining-log.md, rule 12).
QString current(const QString &category) {
    return category == QStringLiteral("Meal plan") ? QStringLiteral("Dining points") : category;
}

// Rows as the file held them, with the category in `column` renamed the way a load renames it.
QVector<QVariantList> renamed(QVector<QVariantList> rows, int column) {
    for (QVariantList &row : rows) row[column] = current(row.at(column).toString());
    return rows;
}

QString tagsJson(const QStringList &tags) {
    return QString::fromUtf8(
        QJsonDocument(QJsonArray::fromStringList(tags)).toJson(QJsonDocument::Compact));
}

// A SQL string literal, with any apostrophe doubled.
QString q(const QString &text) {
    return QStringLiteral("'") + QString(text).replace('\'', QStringLiteral("''")) +
           QStringLiteral("'");
}

// The file the previous build saved (schema version 4, exactly as BudgetStore creates it).
bool writeOldCurrent(const QString &path) {
    QStringList sql = {
        QStringLiteral("CREATE TABLE budgets(position INTEGER PRIMARY KEY,"
                       " category TEXT NOT NULL CHECK(length(category) > 0),"
                       " amount_cents INTEGER NOT NULL CHECK(amount_cents >= 0),"
                       " start_date TEXT NOT NULL, end_date TEXT NOT NULL)"),
        QStringLiteral("CREATE TABLE expenses(position INTEGER PRIMARY KEY,"
                       " amount_dollars TEXT NOT NULL CHECK(typeof(amount_dollars) = 'text'),"
                       " date TEXT NOT NULL, category TEXT NOT NULL DEFAULT '',"
                       " tags TEXT NOT NULL DEFAULT '[]', name TEXT NOT NULL DEFAULT '',"
                       " note TEXT NOT NULL DEFAULT '')"),
        QStringLiteral("CREATE TABLE category_rules(position INTEGER PRIMARY KEY,"
                       " match_text TEXT NOT NULL CHECK(length(match_text) > 0),"
                       " category TEXT NOT NULL CHECK(length(category) > 0))"),
        QStringLiteral("CREATE TABLE app_settings(key TEXT PRIMARY KEY, value TEXT NOT NULL)"),
    };
    int position = 0;
    for (const BudgetSpec &b : oldBudgets())
        sql << QStringLiteral("INSERT INTO budgets VALUES(%1, %2, %3, '2026-11-01', '2026-11-30')")
                   .arg(position++)
                   .arg(q(b.category))
                   .arg(b.cents);
    position = 0;
    for (const ExpenseSpec &e : oldExpenses())
        sql << QStringLiteral("INSERT INTO expenses VALUES(%1, %2, %3, %4, %5, %6, %7)")
                   .arg(position++)
                   .arg(q(e.amount), q(e.date.toString(Qt::ISODate)), q(e.category),
                        q(tagsJson(e.tags)), q(e.name))
                   .arg(q(e.note));
    position = 0;
    for (const CategoryRule &r : oldRules())
        sql << QStringLiteral("INSERT INTO category_rules VALUES(%1, %2, %3)")
                   .arg(position++)
                   .arg(q(r.matchText), q(r.category));
    sql << QStringLiteral("INSERT INTO app_settings VALUES('disabled_builtin_rules', '[\"Walmart\"]')");
    sql << QStringLiteral("PRAGMA user_version = 4");
    return rawExec(path, sql);
}

// A file from an older build: version 2 has expense categories only, version 3 adds tags.
// Neither has names, notes or rules; those tables arrive with the upgrade to version 4.
bool writeOlderSchema(const QString &path, int version) {
    QStringList sql = {
        QStringLiteral("CREATE TABLE budgets(position INTEGER PRIMARY KEY,"
                       " category TEXT NOT NULL CHECK(length(category) > 0),"
                       " amount_cents INTEGER NOT NULL CHECK(amount_cents >= 0),"
                       " start_date TEXT NOT NULL, end_date TEXT NOT NULL)"),
        version == 3
            ? QStringLiteral("CREATE TABLE expenses(position INTEGER PRIMARY KEY,"
                             " amount_dollars TEXT NOT NULL CHECK(typeof(amount_dollars) = 'text'),"
                             " date TEXT NOT NULL, category TEXT NOT NULL DEFAULT '',"
                             " tags TEXT NOT NULL DEFAULT '[]')")
            : QStringLiteral("CREATE TABLE expenses(position INTEGER PRIMARY KEY,"
                             " amount_dollars TEXT NOT NULL CHECK(typeof(amount_dollars) = 'text'),"
                             " date TEXT NOT NULL, category TEXT NOT NULL DEFAULT '')"),
    };
    int position = 0;
    for (const BudgetSpec &b : oldBudgets())
        sql << QStringLiteral("INSERT INTO budgets VALUES(%1, %2, %3, '2026-11-01', '2026-11-30')")
                   .arg(position++)
                   .arg(q(b.category))
                   .arg(b.cents);
    position = 0;
    for (const ExpenseSpec &e : oldExpenses()) {
        if (version == 3)
            sql << QStringLiteral("INSERT INTO expenses VALUES(%1, %2, %3, %4, %5)")
                       .arg(position++)
                       .arg(q(e.amount), q(e.date.toString(Qt::ISODate)), q(e.category),
                            q(tagsJson(e.tags)));
        else
            sql << QStringLiteral("INSERT INTO expenses VALUES(%1, %2, %3, %4)")
                       .arg(position++)
                       .arg(q(e.amount), q(e.date.toString(Qt::ISODate)), q(e.category));
    }
    sql << QStringLiteral("PRAGMA user_version = %1").arg(version);
    return rawExec(path, sql);
}

// The app's wiring order: store, display, then loadSaved().
struct App {
    TempDir tmp;
    std::unique_ptr<BudgetStore> store;
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;

    void open() {
        store = std::make_unique<BudgetStore>(tmp.path());
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved());
    }
    void close() {
        controller.setStore(nullptr);
        store.reset();
    }
};

// Every old expense and budget, as the file held it. `names` is false for files that
// predate names and notes, `tags` false for files that predate tags.
void checkOldExpensesAndBudgets(const BudgetModel &model, bool names = true, bool tags = true) {
    REQUIRE(model.expenses().size() == oldExpenses().size());
    for (int i = 0; i < oldExpenses().size(); ++i) {
        const ExpenseSpec &want = oldExpenses().at(i);
        const Expense &got = model.expenses().at(i);
        INFO("expense " << i);
        CHECK(got.amountCents.toString() == want.expectedCents);
        CHECK(got.date == want.date);
        CHECK(got.category == current(want.category));
        CHECK(got.tags == (tags ? want.tags : QStringList()));
        CHECK(got.name == (names ? want.name : QString()));
        CHECK(got.note == (names ? want.note : QString()));
    }
    REQUIRE(model.budgets().size() == oldBudgets().size());
    for (int i = 0; i < oldBudgets().size(); ++i) {
        INFO("budget " << i);
        CHECK(model.budgets().at(i).category == current(oldBudgets().at(i).category));
        CHECK(model.budgets().at(i).amountCents == oldBudgets().at(i).cents);
        CHECK(model.budgets().at(i).startDate == kNov1);
        CHECK(model.budgets().at(i).endDate == kNov30);
    }
}

void checkOldRules(const BudgetModel &model) {
    REQUIRE(model.rules().size() == oldRules().size());
    for (int i = 0; i < oldRules().size(); ++i) {
        INFO("rule " << i);
        CHECK(model.rules().at(i).matchText == oldRules().at(i).matchText);
        CHECK(model.rules().at(i).category == current(oldRules().at(i).category));
    }
    CHECK(model.disabledBuiltInRules() == QStringList{"Walmart"});
}

const QString kBudgetRows =
    QStringLiteral("SELECT position, category, amount_cents, start_date, end_date FROM budgets"
                   " ORDER BY position");
const QString kExpenseRows =
    QStringLiteral("SELECT position, amount_dollars, date, category, tags, name, note"
                   " FROM expenses ORDER BY position");
const QString kRuleRows =
    QStringLiteral("SELECT position, match_text, category FROM category_rules ORDER BY position");
const QString kSettingRows = QStringLiteral("SELECT key, value FROM app_settings ORDER BY key");

// The twelve names, written out here so this file does not depend on the code's list.
const QStringList kTwelve{"Dining points",   "Groceries",     "Dining out",
                          "Rent & utilities", "Transport",    "Travel",
                          "School supplies", "Shopping",      "Subscriptions",
                          "Entertainment",   "Health & wellness", "Other"};
}  // namespace

TEST_CASE("Saved categories: the previous build's file loads with every expense, budget and rule unchanged") {
    App app;
    REQUIRE(writeOldCurrent(app.tmp.path()));
    const auto budgetsBefore = rawRows(app.tmp.path(), kBudgetRows);
    const auto expensesBefore = rawRows(app.tmp.path(), kExpenseRows);
    const auto rulesBefore = rawRows(app.tmp.path(), kRuleRows);
    const auto settingsBefore = rawRows(app.tmp.path(), kSettingRows);

    app.open();

    checkOldExpensesAndBudgets(app.model);
    checkOldRules(app.model);
    // Loading changes no saved row except the rename of Meal plan to Dining points (category is
    // column 1 of a budget row, 3 of an expense row, 2 of a rule row). The version stays 4.
    CHECK(rawInt(app.tmp.path(), kUserVersion) == 4);
    CHECK(rawRows(app.tmp.path(), kBudgetRows) == renamed(budgetsBefore, 1));
    CHECK(rawRows(app.tmp.path(), kExpenseRows) == renamed(expensesBefore, 3));
    CHECK(rawRows(app.tmp.path(), kRuleRows) == renamed(rulesBefore, 2));
    CHECK(rawRows(app.tmp.path(), kSettingRows) == settingsBefore);
    // The 12.345 expense in Meal plan has a fraction of a cent, so it stays a card expense.
    CHECK(app.model.expenses().at(0).paidWith == ExpensePayment::Card);
}

TEST_CASE("Saved categories: the student's Walmart rule still wins and the turned-off built-in stays off") {
    App app;
    REQUIRE(writeOldCurrent(app.tmp.path()));
    app.open();

    // The student's rule decides, not the built-in that the plan moves to Shopping.
    CHECK(app.controller.suggestCategory("Walmart #5") == QStringLiteral("Groceries"));
    // With no student rules, the loaded turned-off list alone keeps Walmart from suggesting.
    CHECK_FALSE(suggestedCategory("Walmart #5", {}, app.model.disabledBuiltInRules()).has_value());
    // The Rules screen shows the built-in Walmart as off and every other built-in as on.
    const RulesScreen screen = app.controller.rulesScreen();
    int off = 0;
    for (const RuleRow &row : screen.builtInRules) {
        if (!row.enabled) {
            ++off;
            CHECK(row.matchText == QStringLiteral("Walmart"));
        }
    }
    CHECK(off == 1);
    REQUIRE(screen.userRules.size() == oldRules().size());
    CHECK(screen.userRules.at(1).matchText == QStringLiteral("Walmart"));
    CHECK(screen.userRules.at(1).category == QStringLiteral("Groceries"));
}

TEST_CASE("Saved categories: with the student's Walmart rule removed, the built-in Walmart is Shopping once turned on") {
    App app;
    REQUIRE(writeOldCurrent(app.tmp.path()));
    app.open();

    // Still off, and no rule of the student's: nothing is suggested.
    REQUIRE(app.controller.removeRule(1));
    CHECK(app.controller.suggestCategory("Walmart #5").isEmpty());
    // Turned back on, the built-in gives the remapped answer.
    REQUIRE(app.controller.setBuiltInRuleEnabled("Walmart", true));
    CHECK(app.controller.suggestCategory("Walmart #5") == QStringLiteral("Shopping"));
    // The saved Walmart and Target expenses keep the category they were saved with.
    CHECK(app.model.expenses().at(1).category == QStringLiteral("Groceries"));
    CHECK(app.model.expenses().at(2).category == QStringLiteral("Groceries"));
    CHECK(app.model.expenses().at(5).category == QStringLiteral("School supplies"));
}

TEST_CASE("Saved categories: the previous build's file saves back and reloads unchanged") {
    App app;
    REQUIRE(writeOldCurrent(app.tmp.path()));
    app.open();
    REQUIRE(app.store->save(app.model));
    app.close();

    const BudgetModel reloaded = reopen(app.tmp.path());
    checkOldExpensesAndBudgets(reloaded);
    checkOldRules(reloaded);

    // The student's rule still wins and the built-in Walmart is still off after the round trip.
    CHECK(suggestedCategory("Walmart #5", reloaded.rules(), reloaded.disabledBuiltInRules())
          == std::optional<QString>("Groceries"));
    CHECK_FALSE(suggestedCategory("Walmart #5", {}, reloaded.disabledBuiltInRules()).has_value());
    // Saving twice in a row changes nothing more.
    const auto rulesAfterFirst = rawRows(app.tmp.path(), kRuleRows);
    const auto expensesAfterFirst = rawRows(app.tmp.path(), kExpenseRows);
    {
        BudgetStore store(app.tmp.path());
        BudgetModel again;
        REQUIRE(store.load(again));
        REQUIRE(store.save(again));
    }
    CHECK(rawRows(app.tmp.path(), kRuleRows) == rulesAfterFirst);
    CHECK(rawRows(app.tmp.path(), kExpenseRows) == expensesAfterFirst);
}

TEST_CASE("Saved categories: a controller save keeps the old categories, rules and turned-off built-ins") {
    App app;
    REQUIRE(writeOldCurrent(app.tmp.path()));
    app.open();
    // Any controller change saves the whole file.
    REQUIRE(app.controller.setBuiltInRuleEnabled("Safeway", false));
    app.close();

    const BudgetModel reloaded = reopen(app.tmp.path());
    checkOldExpensesAndBudgets(reloaded);
    REQUIRE(reloaded.rules().size() == oldRules().size());
    for (int i = 0; i < oldRules().size(); ++i) {
        CHECK(reloaded.rules().at(i).matchText == oldRules().at(i).matchText);
        CHECK(reloaded.rules().at(i).category == current(oldRules().at(i).category));
    }
    CHECK(reloaded.disabledBuiltInRules().size() == 2);
    CHECK(reloaded.disabledBuiltInRules().contains("Walmart"));
    CHECK(reloaded.disabledBuiltInRules().contains("Safeway"));
}

TEST_CASE("Saved categories: every built-in rule turned off by the previous build stays turned off") {
    // The previous build's built-in match texts. None may be dropped, or a saved list of
    // turned-off rules would quietly lose entries.
    const QStringList previousBuild{
        "Safeway",   "Trader Joe's", "Whole Foods", "Costco",        "Walmart",
        "Target",    "Lucky",        "Starbucks",   "Chipotle",      "McDonald's",
        "Panda Express", "DoorDash", "Uber Eats",   "Uber",          "Lyft",
        "Shell",     "Chevron",      "Caltrain",    "VTA",           "Clipper",
        "Bookstore", "Amazon",       "Staples",     "Benson",        "SCU Dining"};
    QJsonArray array;
    for (const QString &text : previousBuild) array.append(text);

    App app;
    REQUIRE(writeOldCurrent(app.tmp.path()));
    REQUIRE(rawExec(app.tmp.path(),
                    {QStringLiteral("UPDATE app_settings SET value = %1 WHERE key ="
                                    " 'disabled_builtin_rules'")
                         .arg(q(QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact))))}));
    app.open();

    CHECK(app.model.disabledBuiltInRules().size() == previousBuild.size());
    for (const QString &text : previousBuild) {
        INFO(text.toStdString());
        CHECK(app.model.disabledBuiltInRules().contains(text, Qt::CaseInsensitive));
    }
    // With all of them off, the old names get no built-in suggestion.
    for (const char *name : {"Safeway", "Walmart Supercenter", "Uber ride", "SCU Bookstore"})
        CHECK_FALSE(
            suggestedCategory(QString::fromUtf8(name), {}, app.model.disabledBuiltInRules())
                .has_value());
}

TEST_CASE("Saved categories: an older-schema file with the six old categories loads, upgrades and round-trips") {
    for (const int version : {2, 3}) {
        CAPTURE(version);
        App app;
        REQUIRE(writeOlderSchema(app.tmp.path(), version));
        app.open();

        // Names, notes (and for version 2, tags) did not exist yet; categories and budgets did.
        checkOldExpensesAndBudgets(app.model, /*names=*/false, /*tags=*/version == 3);
        CHECK(app.model.rules().isEmpty());
        CHECK(rawInt(app.tmp.path(), kUserVersion) == 4);

        // The student adds the old rules (the Walmart one is the plan's case) and turns the
        // built-in off; the controller saves each change.
        for (const CategoryRule &r : oldRules()) REQUIRE(app.controller.addRule(r.matchText, current(r.category), false));
        REQUIRE(app.controller.setBuiltInRuleEnabled("Walmart", false));
        app.close();

        const BudgetModel reloaded = reopen(app.tmp.path());
        checkOldExpensesAndBudgets(reloaded, false, version == 3);
        checkOldRules(reloaded);
        CHECK(suggestedCategory("Walmart #5", reloaded.rules(), reloaded.disabledBuiltInRules())
              == std::optional<QString>("Groceries"));
    }
}

TEST_CASE("Saved categories: a file saved with every new category on expenses, budgets and rules reloads unchanged") {
    TempDir tmp;
    QVector<CategoryRule> rules;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        for (int i = 0; i < kTwelve.size(); ++i) {
            const QString category = kTwelve.at(i);
            INFO(category.toStdString());
            REQUIRE(model.addBudget({category, 1000 * (i + 1), kNov1, kNov30}));
            REQUIRE(model.addExpense(QString::number(i + 1) + ".25", QDate(2026, 11, 1 + i),
                                     category, {"t" + QString::number(i)},
                                     "Merchant " + QString::number(i), QString()));
            const CategoryRule rule{"merchant" + QString::number(i) + "x", category};
            REQUIRE(model.addRule(rule));
            rules.append(rule);
        }
        // An old free-text category name from a file of the previous build.
        REQUIRE(model.addBudget({"Textbooks", 777, kNov1, kNov30}));
        REQUIRE(model.addExpense("5", QDate(2026, 11, 20), "Textbooks"));
        REQUIRE(model.setBuiltInRuleEnabled("Spotify", false));
        REQUIRE(model.setBuiltInRuleEnabled("Target", false));
        REQUIRE(store.save(model));
        REQUIRE(store.save(model));
    }

    const BudgetModel reloaded = reopen(tmp.path());

    REQUIRE(reloaded.budgets().size() == 13);
    REQUIRE(reloaded.expenses().size() == 13);
    REQUIRE(reloaded.rules().size() == 12);
    for (int i = 0; i < kTwelve.size(); ++i) {
        INFO(kTwelve.at(i).toStdString());
        CHECK(reloaded.budgets().at(i).category == kTwelve.at(i));
        CHECK(reloaded.budgets().at(i).amountCents == 1000 * (i + 1));
        CHECK(reloaded.expenses().at(i).category == kTwelve.at(i));
        CHECK(reloaded.expenses().at(i).amountCents.toString()
              == QString::number((i + 1) * 100 + 25));
        CHECK(reloaded.expenses().at(i).name == "Merchant " + QString::number(i));
        CHECK(reloaded.rules().at(i).matchText == rules.at(i).matchText);
        CHECK(reloaded.rules().at(i).category == kTwelve.at(i));
    }
    CHECK(reloaded.budgets().at(12).category == QStringLiteral("Textbooks"));
    CHECK(reloaded.expenses().at(12).category == QStringLiteral("Textbooks"));
    CHECK(reloaded.disabledBuiltInRules().size() == 2);
    CHECK(reloaded.disabledBuiltInRules().contains("Spotify"));
    CHECK(reloaded.disabledBuiltInRules().contains("Target"));
    // The stored text is the category's own name.
    const QVector<QVariantList> stored =
        rawRows(tmp.path(), "SELECT category FROM category_rules ORDER BY position");
    REQUIRE(stored.size() == 12);
    for (int i = 0; i < kTwelve.size(); ++i) CHECK(stored.at(i).at(0).toString() == kTwelve.at(i));
}

TEST_CASE("Saved categories: a rule that names a new category loads from a file written by hand") {
    App app;
    REQUIRE(writeOldCurrent(app.tmp.path()));
    REQUIRE(rawExec(app.tmp.path(),
                    {QStringLiteral("INSERT INTO category_rules VALUES(6, 'spotify', 'Subscriptions')"),
                     QStringLiteral("INSERT INTO category_rules VALUES(7, 'bus pass', 'Transport')"),
                     QStringLiteral("INSERT INTO category_rules VALUES(8, 'gym', 'Health & wellness')"),
                     QStringLiteral("INSERT INTO expenses VALUES(7, '4', '2026-11-12', 'Travel',"
                                    " '[]', 'Flight home', '')")}));
    app.open();

    REQUIRE(app.model.rules().size() == 9);
    CHECK(app.model.rules().at(6).category == QStringLiteral("Subscriptions"));
    CHECK(app.model.rules().at(8).category == QStringLiteral("Health & wellness"));
    REQUIRE(app.model.expenses().size() == 8);
    CHECK(app.model.expenses().at(7).category == QStringLiteral("Travel"));
    CHECK(app.controller.suggestCategory("Spotify Premium") == QStringLiteral("Subscriptions"));
}

TEST_CASE("Saved categories: an expense with an empty category stays Uncategorized") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.addExpense("3", QDate(2026, 11, 2)));
        REQUIRE(model.addExpense("4", QDate(2026, 11, 3), "Shopping"));
        REQUIRE(store.save(model));
    }

    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.expenses().size() == 2);
    CHECK(reloaded.expenses().at(0).category.isEmpty());
    CHECK(reloaded.expenses().at(1).category == QStringLiteral("Shopping"));
    const QVector<QVariantList> stored =
        rawRows(tmp.path(), "SELECT category FROM expenses ORDER BY position");
    REQUIRE(stored.size() == 2);
    CHECK(stored.at(0).at(0).toString().isEmpty());
    CHECK(stored.at(1).at(0).toString() == QStringLiteral("Shopping"));

    // The Transactions screen still files the empty one under Uncategorized, after the 12.
    BudgetModel model = reloaded;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    const TransactionsScreen screen = controller.transactionsScreen();
    REQUIRE(screen.categories.size() == 13);
    CHECK(screen.categories.mid(0, 12) == kTwelve);
    CHECK(screen.categories.at(12) == QStringLiteral("Uncategorized"));
    bool found = false;
    for (const TransactionMonth &month : screen.months)
        for (const TransactionRow &row : month.rows)
            if (row.category == QStringLiteral("Uncategorized")) found = true;
    CHECK(found);
}
