// The Transactions page: months, rows, search, each filter, and combinations.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetModel.h"
#include "persistence_test_support.h"

using namespace persistence_test;

namespace {
struct Fixture {
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    Fixture() { controller.setDisplay(&display); }

    void add(const QString &amount, const QDate &date, const QString &category,
             const QStringList &tags, const QString &name, const QString &note = QString()) {
        REQUIRE(model.addExpense(amount, date, category, tags, name, note));
    }
    TransactionsScreen screen(const TransactionFilter &filter = {}) const {
        return controller.transactionsScreen(filter);
    }
};

QStringList titles(const TransactionsScreen &screen) {
    QStringList found;
    for (const TransactionMonth &month : screen.months)
        for (const TransactionRow &row : month.rows) found.append(row.title);
    return found;
}

// Three expenses used by the filter cases below.
void addMixed(Fixture &f) {
    f.add("12.50", QDate(2026, 12, 2), "Groceries", {"weekly", "Costco"}, "Walmart #1");
    f.add("30", QDate(2026, 11, 20), "Transport", {"school"}, "Lyft to campus");
    f.add("4", QDate(2026, 11, 5), QString(), {}, QString());
    f.add("8", QDate(2026, 10, 15), "Food", {"lunch"}, "Chipotle");
}
}  // namespace

TEST_CASE("Transactions screen: an empty model has no months and zero counts") {
    Fixture f;
    const auto screen = f.screen();
    CHECK(screen.months.isEmpty());
    CHECK(screen.matchCount == 0);
    CHECK(screen.totalCount == 0);
    CHECK(screen.activeFilters == 0);
    CHECK(screen.error.isEmpty());
}

TEST_CASE("Transactions screen: months run newest first, and so do rows within a month") {
    Fixture f;
    f.add("1", QDate(2026, 11, 30), "Food", {}, "November last");
    f.add("2", QDate(2026, 12, 1), "Food", {}, "December first");
    f.add("3", QDate(2026, 12, 20), "Food", {}, "December later");
    f.add("4", QDate(2026, 10, 5), "Food", {}, "October");

    const auto screen = f.screen();
    REQUIRE(screen.months.size() == 3);
    CHECK(screen.months.at(0).title == QStringLiteral("December 2026"));
    CHECK(screen.months.at(1).title == QStringLiteral("November 2026"));
    CHECK(screen.months.at(2).title == QStringLiteral("October 2026"));
    REQUIRE(screen.months.at(0).rows.size() == 2);
    CHECK(screen.months.at(0).rows.at(0).title == QStringLiteral("December later"));
    CHECK(screen.months.at(0).rows.at(1).title == QStringLiteral("December first"));
    CHECK(screen.matchCount == 4);
    CHECK(screen.totalCount == 4);
}

TEST_CASE("Transactions screen: on the same date the later entry comes first") {
    Fixture f;
    f.add("1", QDate(2026, 12, 2), "Food", {}, "Entered first");
    f.add("2", QDate(2026, 12, 2), "Food", {}, "Entered second");
    f.add("3", QDate(2026, 12, 2), "Food", {}, "Entered third");

    CHECK(titles(f.screen()) ==
          QStringList{"Entered third", "Entered second", "Entered first"});
}

TEST_CASE("Transactions screen: a month's total adds up only its matching rows") {
    Fixture f;
    f.add("10", QDate(2026, 12, 2), "Food", {}, "Lunch");
    f.add("2.50", QDate(2026, 12, 9), "Food", {}, "Snack");
    f.add("100", QDate(2026, 12, 9), "Transport", {}, "Train");
    f.add("7", QDate(2026, 11, 9), "Food", {}, "Old lunch");

    const auto all = f.screen();
    REQUIRE(all.months.size() == 2);
    CHECK(all.months.at(0).total == QStringLiteral("$112.50"));
    CHECK(all.months.at(1).total == QStringLiteral("$7.00"));

    TransactionFilter filter;
    filter.categories = {"Food"};
    const auto food = f.screen(filter);
    REQUIRE(food.months.size() == 2);
    CHECK(food.months.at(0).total == QStringLiteral("$12.50"));
    CHECK(food.months.at(1).total == QStringLiteral("$7.00"));
}

TEST_CASE("Transactions screen: a row shows the name, category, date, amount, tags, and note") {
    Fixture f;
    f.add("12.50", QDate(2026, 12, 2), "Groceries", {"weekly"}, "Safeway", "with Sam");

    const auto screen = f.screen();
    REQUIRE(screen.months.size() == 1);
    REQUIRE(screen.months.at(0).rows.size() == 1);
    const TransactionRow &row = screen.months.at(0).rows.at(0);
    CHECK(row.title == QStringLiteral("Safeway"));
    CHECK(row.name == QStringLiteral("Safeway"));
    CHECK(row.category == QStringLiteral("Groceries"));
    CHECK(row.date == QStringLiteral("Dec 2, 2026"));
    CHECK(row.amount == QStringLiteral("$12.50"));
    CHECK(row.tags == QStringList{"weekly"});
    CHECK(row.note == QStringLiteral("with Sam"));
    CHECK(row.dateValue == QDate(2026, 12, 2));
}

TEST_CASE("Transactions screen: an unnamed row is titled by its category") {
    Fixture f;
    f.add("5", QDate(2026, 12, 2), "Food", {}, QString());

    const TransactionRow row = f.screen().months.at(0).rows.at(0);
    CHECK(row.name.isEmpty());
    CHECK(row.title == QStringLiteral("Food"));
    CHECK(row.category == QStringLiteral("Food"));
}

TEST_CASE("Transactions screen: an expense with no category shows Uncategorized") {
    Fixture f;
    f.add("5", QDate(2026, 12, 2), QString(), {}, "Mystery");

    const TransactionRow row = f.screen().months.at(0).rows.at(0);
    CHECK(row.category == QStringLiteral("Uncategorized"));
    CHECK(row.title == QStringLiteral("Mystery"));
}

TEST_CASE("Transactions screen: shownRow is the row expenseForm and the editors take") {
    Fixture f;
    addMixed(f);

    const auto screen = f.screen();
    int seen = 0;
    for (const TransactionMonth &month : screen.months) {
        for (const TransactionRow &row : month.rows) {
            const auto form = f.controller.expenseForm(row.shownRow);
            REQUIRE(form.has_value());
            CHECK(form->name == row.name);
            CHECK(form->date == row.dateValue);
            ++seen;
        }
    }
    CHECK(seen == 4);
}

TEST_CASE("Transactions screen: shownRow stays right when a filter hides other rows") {
    Fixture f;
    addMixed(f);

    TransactionFilter filter;
    filter.query = "chipotle";
    const auto screen = f.screen(filter);
    REQUIRE(screen.matchCount == 1);
    const TransactionRow &row = screen.months.at(0).rows.at(0);
    const auto form = f.controller.expenseForm(row.shownRow);
    REQUIRE(form.has_value());
    CHECK(form->name == QStringLiteral("Chipotle"));
}

TEST_CASE("Transactions screen: the search text matches names ignoring case") {
    Fixture f;
    addMixed(f);

    TransactionFilter filter;
    filter.query = "WALMART";
    CHECK(titles(f.screen(filter)) == QStringList{"Walmart #1"});
    filter.query = "t";
    // Walmart, Lyft to campus, and Chipotle contain a "t".
    CHECK(f.screen(filter).matchCount == 3);
    filter.query = "no such name";
    CHECK(f.screen(filter).matchCount == 0);
    CHECK(f.screen(filter).months.isEmpty());
}

TEST_CASE("Transactions screen: the search text never matches an unnamed expense") {
    Fixture f;
    f.add("4", QDate(2026, 12, 2), "Food", {}, QString());
    f.add("5", QDate(2026, 12, 2), "Other", {}, "Pizza");

    TransactionFilter filter;
    filter.query = "food";
    CHECK(f.screen(filter).matchCount == 0);
}

TEST_CASE("Transactions screen: the category filter keeps any of the chosen categories") {
    Fixture f;
    addMixed(f);

    TransactionFilter filter;
    filter.categories = {"Groceries"};
    CHECK(titles(f.screen(filter)) == QStringList{"Walmart #1"});

    filter.categories = {"Groceries", "Transport"};
    CHECK(titles(f.screen(filter)) == QStringList{"Walmart #1", "Lyft to campus"});
    CHECK(f.screen(filter).matchCount == 2);
}

TEST_CASE("Transactions screen: Uncategorized matches an expense with no category") {
    Fixture f;
    addMixed(f);

    TransactionFilter filter;
    filter.categories = {"Uncategorized"};
    const auto screen = f.screen(filter);
    REQUIRE(screen.matchCount == 1);
    CHECK(screen.months.at(0).rows.at(0).category == QStringLiteral("Uncategorized"));

    filter.categories = {"Uncategorized", "Food"};
    CHECK(f.screen(filter).matchCount == 2);
}

TEST_CASE("Transactions screen: the tag filter keeps any of the chosen tags, ignoring case") {
    Fixture f;
    addMixed(f);

    TransactionFilter filter;
    filter.tags = {"COSTCO"};
    CHECK(titles(f.screen(filter)) == QStringList{"Walmart #1"});

    filter.tags = {"school", "Lunch"};
    CHECK(titles(f.screen(filter)) == QStringList{"Lyft to campus", "Chipotle"});

    filter.tags = {"missing"};
    CHECK(f.screen(filter).matchCount == 0);
}

TEST_CASE("Transactions screen: the date range includes both ends") {
    Fixture f;
    addMixed(f);

    TransactionFilter filter;
    filter.from = QDate(2026, 11, 5);
    filter.to = QDate(2026, 11, 20);
    const auto screen = f.screen(filter);
    CHECK(screen.matchCount == 2);
    CHECK(screen.months.size() == 1);
    CHECK(screen.months.at(0).title == QStringLiteral("November 2026"));

    filter.to = QDate(2026, 11, 19);
    CHECK(f.screen(filter).matchCount == 1);
    filter.from = QDate(2026, 11, 6);
    CHECK(f.screen(filter).matchCount == 0);
}

TEST_CASE("Transactions screen: a start date alone and an end date alone each cut one side") {
    Fixture f;
    addMixed(f);

    TransactionFilter from;
    from.from = QDate(2026, 11, 20);
    CHECK(f.screen(from).matchCount == 2);

    TransactionFilter to;
    to.to = QDate(2026, 11, 5);
    CHECK(f.screen(to).matchCount == 2);
}

TEST_CASE("Transactions screen: a start date after the end date matches nothing") {
    Fixture f;
    addMixed(f);

    TransactionFilter filter;
    filter.from = QDate(2026, 12, 31);
    filter.to = QDate(2026, 1, 1);
    const auto screen = f.screen(filter);
    CHECK(screen.matchCount == 0);
    CHECK(screen.months.isEmpty());
    CHECK(screen.totalCount == 4);
}

TEST_CASE("Transactions screen: the amount range includes both ends, with exact decimals") {
    Fixture f;
    f.add("12.34", QDate(2026, 12, 1), "Food", {}, "Low");
    f.add("12.345", QDate(2026, 12, 2), "Food", {}, "Exact");
    f.add("12.35", QDate(2026, 12, 3), "Food", {}, "High");

    TransactionFilter filter;
    filter.minAmount = "12.345";
    filter.maxAmount = "12.345";
    CHECK(titles(f.screen(filter)) == QStringList{"Exact"});

    TransactionFilter min;
    min.minAmount = "12.345";
    CHECK(titles(f.screen(min)) == QStringList{"High", "Exact"});

    TransactionFilter max;
    max.maxAmount = "12.345";
    CHECK(titles(f.screen(max)) == QStringList{"Exact", "Low"});
}

TEST_CASE("Transactions screen: amount text that is not a number is an error with no matches") {
    Fixture f;
    addMixed(f);

    TransactionFilter filter;
    filter.minAmount = "abc";
    auto screen = f.screen(filter);
    CHECK_FALSE(screen.error.isEmpty());
    CHECK(screen.matchCount == 0);
    CHECK(screen.months.isEmpty());
    CHECK(screen.totalCount == 4);

    filter = {};
    filter.maxAmount = "12.5.1";
    screen = f.screen(filter);
    CHECK_FALSE(screen.error.isEmpty());
    CHECK(screen.matchCount == 0);
}

TEST_CASE("Transactions screen: a minimum above the maximum is an error with no matches") {
    Fixture f;
    addMixed(f);

    TransactionFilter filter;
    filter.minAmount = "10";
    filter.maxAmount = "5";
    const auto screen = f.screen(filter);
    CHECK_FALSE(screen.error.isEmpty());
    CHECK(screen.matchCount == 0);
    CHECK(screen.months.isEmpty());
}

TEST_CASE("Transactions screen: a good filter has no error") {
    Fixture f;
    addMixed(f);

    TransactionFilter filter;
    filter.minAmount = "5";
    filter.maxAmount = "30";
    const auto screen = f.screen(filter);
    CHECK(screen.error.isEmpty());
    CHECK(screen.matchCount == 3);
}

TEST_CASE("Transactions screen: filters combine, and an expense must pass every one") {
    Fixture f;
    f.add("10", QDate(2026, 12, 2), "Groceries", {}, "Walmart #1");
    f.add("10", QDate(2026, 11, 2), "Groceries", {}, "Walmart #2");
    f.add("10", QDate(2026, 12, 3), "Other", {}, "Walmart #3");
    f.add("10", QDate(2026, 12, 4), "Groceries", {}, "Target");

    TransactionFilter filter;
    filter.query = "walmart";
    filter.categories = {"Groceries"};
    filter.from = QDate(2026, 12, 1);
    const auto screen = f.screen(filter);
    CHECK(titles(screen) == QStringList{"Walmart #1"});
    CHECK(screen.matchCount == 1);
    CHECK(screen.totalCount == 4);
}

TEST_CASE("Transactions screen: active filters count the parts in use, not the search text") {
    Fixture f;
    addMixed(f);

    CHECK(f.screen().activeFilters == 0);

    TransactionFilter filter;
    filter.query = "walmart";
    CHECK(f.screen(filter).activeFilters == 0);

    filter.categories = {"Groceries", "Transport"};
    CHECK(f.screen(filter).activeFilters == 1);

    filter.tags = {"weekly"};
    CHECK(f.screen(filter).activeFilters == 2);

    filter.from = QDate(2026, 1, 1);
    CHECK(f.screen(filter).activeFilters == 3);

    filter.minAmount = "1";
    CHECK(f.screen(filter).activeFilters == 4);
}

TEST_CASE("Transactions screen: the category choices are the rule categories, then others in use") {
    Fixture f;
    f.add("5", QDate(2026, 12, 2), "Groceries", {}, "Safeway");
    f.add("5", QDate(2026, 12, 2), "Food", {}, "Pizza");

    const QStringList expected{"Dining points",     "Groceries",     "Dining out",
                               "Rent & utilities",  "Transport",     "Travel",
                               "School supplies",   "Shopping",      "Subscriptions",
                               "Entertainment",     "Health & wellness", "Other",
                               "Food"};
    CHECK(f.screen().categories == expected);
}

TEST_CASE("Transactions screen: Uncategorized is offered only when an expense has no category") {
    Fixture f;
    f.add("5", QDate(2026, 12, 2), "Food", {}, "Pizza");
    CHECK_FALSE(f.screen().categories.contains("Uncategorized"));

    f.add("5", QDate(2026, 12, 2), QString(), {}, "Mystery");
    const auto categories = f.screen().categories;
    CHECK(categories.last() == QStringLiteral("Uncategorized"));
    CHECK(categories.indexOf("Food") < categories.indexOf("Uncategorized"));
    CHECK(categories.indexOf("Other") < categories.indexOf("Food"));
}

TEST_CASE("Transactions screen: an empty model still offers the rule categories") {
    Fixture f;
    const QStringList expected{"Dining points",    "Groceries",       "Dining out",
                               "Rent & utilities", "Transport",       "Travel",
                               "School supplies",  "Shopping",        "Subscriptions",
                               "Entertainment",    "Health & wellness", "Other"};
    CHECK(f.screen().categories == expected);
    CHECK(f.screen().tags.isEmpty());
}

TEST_CASE("Transactions screen: the tag choices are unique and sorted ignoring case") {
    Fixture f;
    f.add("5", QDate(2026, 12, 2), "Food", {"lunch", "Dinner"}, "A");
    f.add("5", QDate(2026, 12, 2), "Food", {"lunch", "apple"}, "B");
    f.add("5", QDate(2026, 12, 2), "Food", {"Zebra"}, "C");

    CHECK(f.screen().tags == QStringList{"apple", "Dinner", "lunch", "Zebra"});
}

TEST_CASE("Transactions screen: the total count is every expense whatever the filter") {
    Fixture f;
    addMixed(f);

    TransactionFilter filter;
    filter.query = "walmart";
    auto screen = f.screen(filter);
    CHECK(screen.matchCount == 1);
    CHECK(screen.totalCount == 4);

    filter.query = "zzz";
    screen = f.screen(filter);
    CHECK(screen.matchCount == 0);
    CHECK(screen.totalCount == 4);
}

TEST_CASE("Transactions screen: updating an expense with a note sets the note and keeps the rest") {
    Fixture f;
    f.add("12.50", QDate(2026, 12, 2), "Groceries", {"weekly"}, "Safeway", "old note");

    REQUIRE(f.controller.updateExpense(0, "13", QDate(2026, 12, 3), "Other", {"monthly"},
                                       "Costco", "  new note  "));

    const auto screen = f.screen();
    REQUIRE(screen.matchCount == 1);
    const TransactionRow &row = screen.months.at(0).rows.at(0);
    CHECK(row.note == QStringLiteral("new note"));
    CHECK(row.name == QStringLiteral("Costco"));
    CHECK(row.category == QStringLiteral("Other"));
    CHECK(row.tags == QStringList{"monthly"});
    CHECK(row.amount == QStringLiteral("$13.00"));
    CHECK(row.dateValue == QDate(2026, 12, 3));
}

TEST_CASE("Transactions screen: updating with an empty note clears it") {
    Fixture f;
    f.add("5", QDate(2026, 12, 2), "Food", {}, "Safeway", "old note");

    REQUIRE(f.controller.updateExpense(0, "5", QDate(2026, 12, 2), "Food", {}, "Safeway", QString()));
    CHECK(f.screen().months.at(0).rows.at(0).note.isEmpty());
}

TEST_CASE("Transactions screen: a note over 500 characters is rejected and nothing changes") {
    Fixture f;
    f.add("5", QDate(2026, 12, 2), "Food", {}, "Safeway", "keep me");

    CHECK_FALSE(f.controller.updateExpense(0, "6", QDate(2026, 12, 2), "Food", {}, "Safeway",
                                           QString(501, 'n')));
    const TransactionRow row = f.screen().months.at(0).rows.at(0);
    CHECK(row.note == QStringLiteral("keep me"));
    CHECK(row.amount == QStringLiteral("$5.00"));
}
