#include "doctest.h"

#include "ExpenseAmountFilter.h"

TEST_CASE("amount filter normalizes plain decimal dollars exactly") {
    CHECK(ExpenseAmountFilter::normalize(QStringLiteral(" 00012.3400 ")) ==
          std::optional<QString>{QStringLiteral("12.34")});
    CHECK(ExpenseAmountFilter::normalize(QStringLiteral("000")) ==
          std::optional<QString>{QStringLiteral("0")});
    CHECK(ExpenseAmountFilter::normalize(QStringLiteral("12.000")) ==
          std::optional<QString>{QStringLiteral("12")});
}

TEST_CASE("amount filter rejects malformed or negative bounds") {
    for (const QString &input : {QStringLiteral("12."), QStringLiteral(".5"),
                                 QStringLiteral("-1"), QStringLiteral("1e2"),
                                 QStringLiteral("1,000"), QStringLiteral("$5")})
        CHECK_FALSE(ExpenseAmountFilter::normalize(input));
}

TEST_CASE("amount filter compares arbitrary precision decimals without floating point") {
    CHECK(ExpenseAmountFilter::compare(QStringLiteral("12.345"), QStringLiteral("12.3450")) == 0);
    CHECK(ExpenseAmountFilter::compare(QStringLiteral("12.345"), QStringLiteral("12.3449")) > 0);
    CHECK(ExpenseAmountFilter::compare(QStringLiteral("12.34"), QStringLiteral("12.341")) < 0);
    CHECK(ExpenseAmountFilter::compare(QStringLiteral("999999999999999999999"),
                                       QStringLiteral("1000000000000000000000")) < 0);
}
