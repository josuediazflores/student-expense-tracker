// The budget rules that moved into the Model layer (BudgetModel.h): expensePaymentFor,
// spendingPercent, spentShare, kNearLimitPercent, newestFirst, and BudgetModel::topUpLinks /
// prepaidExpenseIndices. Expected values come from the controller helpers they replace
// (paymentFor, spendingPercent, spentShare, newestFirst, topUpLinks, prepaidExpenses). Includes
// Model headers only.
#include "doctest.h"

#include "BudgetModel.h"
#include "CategoryRules.h"
#include "DecimalCents.h"
#include "DiningPoints.h"

#include <QDate>
#include <QString>
#include <QVector>

#include <optional>

namespace {
QDate d(int year, int month, int day) { return QDate(year, month, day); }

DecimalCents dollars(const char *decimal) {
    const std::optional<DecimalCents> parsed = DecimalCents::fromDecimal(QString::fromLatin1(decimal));
    REQUIRE(parsed.has_value());
    return *parsed;
}

Expense expenseOn(const QDate &date) {
    Expense e;
    e.date = date;
    return e;
}

void spend(BudgetModel &model, const char *amount, const QDate &date, const QString &category,
           ExpensePayment paidWith = ExpensePayment::Card) {
    QString error;
    REQUIRE_MESSAGE(model.addExpense(QString::fromLatin1(amount), date, category, &error), error.toStdString());
    if (paidWith != ExpensePayment::Card)
        REQUIRE_MESSAGE(model.setExpensePayment(model.expenses().size() - 1, paidWith, &error),
                        error.toStdString());
}
}  // namespace

// ---- expensePaymentFor -----------------------------------------------------------------------

TEST_CASE("model rules expensePaymentFor pays Dining points with points") {
    CHECK(expensePaymentFor(kDiningPointsCategory, false) == ExpensePayment::DiningPoints);
}

TEST_CASE("model rules expensePaymentFor pays Dining points with Dining Plus when chosen") {
    CHECK(expensePaymentFor(kDiningPointsCategory, true) == ExpensePayment::DiningPlus);
}

TEST_CASE("model rules expensePaymentFor pays any other category by card, whatever Dining Plus says") {
    CHECK(expensePaymentFor(QStringLiteral("Groceries"), false) == ExpensePayment::Card);
    CHECK(expensePaymentFor(QStringLiteral("Groceries"), true) == ExpensePayment::Card);
    CHECK(expensePaymentFor(QString(), true) == ExpensePayment::Card);
}

TEST_CASE("model rules expensePaymentFor ignores spaces around the category but not its case") {
    CHECK(expensePaymentFor(QStringLiteral("  Dining points "), false) == ExpensePayment::DiningPoints);
    CHECK(expensePaymentFor(QStringLiteral("dining points"), false) == ExpensePayment::Card);
}

// ---- spendingPercent -------------------------------------------------------------------------

TEST_CASE("model rules spendingPercent is 0 when nothing is spent") {
    CHECK(spendingPercent(DecimalCents(), 10000) == 0);
    CHECK(spendingPercent(DecimalCents(), 0) == 0);
}

TEST_CASE("model rules spendingPercent is the whole percent of the limit spent") {
    CHECK(spendingPercent(DecimalCents(2500), 10000) == 25);
    CHECK(spendingPercent(DecimalCents(8000), 10000) == 80);
    CHECK(spendingPercent(DecimalCents(1), 10000) == 0);  // a cent of a hundred dollars rounds down
    CHECK(spendingPercent(dollars("33.33"), 10000) == 33);
}

TEST_CASE("model rules spendingPercent is 100 exactly at the limit") {
    CHECK(spendingPercent(DecimalCents(10000), 10000) == 100);
}

TEST_CASE("model rules spendingPercent stops at 99 while still under the limit") {
    CHECK(spendingPercent(DecimalCents(9999), 10000) == 99);
    CHECK(spendingPercent(dollars("99.999"), 10000) == 99);
}

TEST_CASE("model rules spendingPercent is 100 when over the limit") {
    CHECK(spendingPercent(DecimalCents(10001), 10000) == 100);
    CHECK(spendingPercent(DecimalCents(50000), 10000) == 100);
}

TEST_CASE("model rules spendingPercent is 100 for any spending against a limit of nothing") {
    CHECK(spendingPercent(DecimalCents(1), 0) == 100);
}

TEST_CASE("model rules kNearLimitPercent is 80") {
    CHECK(kNearLimitPercent == 80);
}

// ---- spentShare ------------------------------------------------------------------------------

TEST_CASE("model rules spentShare is the share of the limit spent, 0 to 1") {
    CHECK(spentShare(DecimalCents(2500), 10000) == doctest::Approx(0.25));
    CHECK(spentShare(DecimalCents(10000), 10000) == doctest::Approx(1.0));
    CHECK(spentShare(DecimalCents(), 10000) == doctest::Approx(0.0));
}

TEST_CASE("model rules spentShare stops at 1 when over the limit") {
    CHECK(spentShare(DecimalCents(10001), 10000) == doctest::Approx(1.0));
    CHECK(spentShare(DecimalCents(50000), 10000) == doctest::Approx(1.0));
}

TEST_CASE("model rules spentShare is 0 for a limit of nothing, so a bar never divides by zero") {
    CHECK(spentShare(DecimalCents(5000), 0) == doctest::Approx(0.0));
    CHECK(spentShare(DecimalCents(), 0) == doctest::Approx(0.0));
}

TEST_CASE("model rules spentShare is 0 for a negative limit") {
    CHECK(spentShare(DecimalCents(5000), -100) == doctest::Approx(0.0));
}

TEST_CASE("model rules spentShare keeps a fraction of a cent") {
    CHECK(spentShare(dollars("0.125"), 1000) == doctest::Approx(0.0125));
}

// ---- newestFirst -----------------------------------------------------------------------------

TEST_CASE("model rules newestFirst of nothing is nothing") {
    CHECK(newestFirst(QVector<Expense>()).isEmpty());
    CHECK(newestFirst(QVector<DiningEntry>()).isEmpty());
}

TEST_CASE("model rules newestFirst lists the newest date first") {
    const QVector<Expense> items{expenseOn(d(2026, 10, 1)), expenseOn(d(2026, 12, 1)),
                                 expenseOn(d(2026, 11, 1))};
    CHECK(newestFirst(items) == QVector<qsizetype>{1, 2, 0});
}

TEST_CASE("model rules newestFirst puts the later entry first on the same date") {
    const QVector<Expense> items{expenseOn(d(2026, 10, 1)), expenseOn(d(2026, 10, 3)),
                                 expenseOn(d(2026, 10, 3)), expenseOn(d(2026, 9, 1)),
                                 expenseOn(d(2026, 10, 3))};
    CHECK(newestFirst(items) == QVector<qsizetype>{4, 2, 1, 0, 3});
}

TEST_CASE("model rules newestFirst of one item is that item") {
    CHECK(newestFirst(QVector<Expense>{expenseOn(d(2026, 10, 1))}) == QVector<qsizetype>{0});
}

TEST_CASE("model rules newestFirst reads the date of any item type that has one") {
    DiningEntry older;
    older.date = d(2026, 10, 1);
    DiningEntry newer;
    newer.date = d(2026, 10, 2);
    CHECK(newestFirst(QVector<DiningEntry>{older, newer}) == QVector<qsizetype>{1, 0});
}

// ---- BudgetModel::topUpLinks and prepaidExpenseIndices ---------------------------------------

TEST_CASE("model rules topUpLinks of a new model is empty") {
    BudgetModel model;
    CHECK(model.topUpLinks().isEmpty());
}

TEST_CASE("model rules topUpLinks links a Dining Plus top-up to the card expense it saved") {
    BudgetModel model;
    spend(model, "12.00", d(2026, 10, 2), QStringLiteral("Groceries"));
    QString error;
    REQUIRE_MESSAGE(model.addExpense(QStringLiteral("50.00"), d(2026, 10, 3), kDiningPointsCategory,
                                     {}, kDiningPlusExpenseName, QString(), &error),
                    error.toStdString());
    DiningEntry topUp;
    topUp.wallet = DiningWallet::DiningPlus;
    topUp.kind = DiningEntryKind::DiningPlusTopUp;
    topUp.date = d(2026, 10, 3);
    topUp.cents = 5000;
    REQUIRE_MESSAGE(model.addDiningEntry(topUp, &error), error.toStdString());

    CHECK(model.topUpLinks() == QVector<qsizetype>{1});
    CHECK(model.topUpLinks() ==
          diningTopUpLinks(model.diningEntries(), model.expenses(), kDiningPointsCategory));
}

TEST_CASE("model rules topUpLinks leaves a top-up with no matching expense at minus one") {
    BudgetModel model;
    QString error;
    DiningEntry topUp;
    topUp.wallet = DiningWallet::DiningPlus;
    topUp.kind = DiningEntryKind::DiningPlusTopUp;
    topUp.date = d(2026, 10, 3);
    topUp.cents = 5000;
    REQUIRE_MESSAGE(model.addDiningEntry(topUp, &error), error.toStdString());

    CHECK(model.topUpLinks() == QVector<qsizetype>{-1});
}

TEST_CASE("model rules prepaidExpenseIndices of a new model is empty") {
    BudgetModel model;
    CHECK(model.prepaidExpenseIndices().isEmpty());
}

TEST_CASE("model rules prepaidExpenseIndices is empty when every expense is paid by card") {
    BudgetModel model;
    spend(model, "5.00", d(2026, 10, 1), QStringLiteral("Groceries"));
    spend(model, "6.00", d(2026, 10, 2), QStringLiteral("Transport"));
    CHECK(model.prepaidExpenseIndices().isEmpty());
}

TEST_CASE("model rules prepaidExpenseIndices lists points and Dining Plus expenses in expense order") {
    BudgetModel model;
    spend(model, "5.00", d(2026, 10, 1), QStringLiteral("Groceries"));                          // 0 card
    spend(model, "6.00", d(2026, 10, 2), kDiningPointsCategory, ExpensePayment::DiningPoints);  // 1
    spend(model, "7.00", d(2026, 10, 3), QStringLiteral("Transport"));                          // 2 card
    spend(model, "8.00", d(2026, 10, 4), kDiningPointsCategory, ExpensePayment::DiningPlus);    // 3
    spend(model, "9.00", d(2026, 10, 5), kDiningPointsCategory, ExpensePayment::DiningPoints);  // 4

    CHECK(model.prepaidExpenseIndices() == QVector<qsizetype>{1, 3, 4});
}
