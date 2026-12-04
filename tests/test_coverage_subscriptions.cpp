// Coverage for the rubric's "persist, create, read, update, delete" for subscriptions: an edit
// and a cancel are written to the file, and a fresh app reading the file sees them.
// Each case ends the first session's scope (store, controller, database connection) before the
// same file is opened again, and uses its own temporary file.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "Subscriptions.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QString>
#include <QStringList>

#include <memory>

using namespace persistence_test;

namespace {
const QDate kToday(2026, 12, 3);

struct CoverageSubSession {
    std::unique_ptr<BudgetStore> store;
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    CoverageSubSession(const QString &path, const QDate &today) : store(std::make_unique<BudgetStore>(path)) {
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved(today));
    }
};

SubscriptionEntry coverageSubEntry(const QString &name, const QString &amount, const QString &category,
                                   const QString &day, int editing = -1) {
    SubscriptionEntry e;
    e.editing = editing;
    e.name = name;
    e.amountText = amount;
    e.category = category;
    e.billingDayText = day;
    return e;
}

QStringList coverageExpenseRows(const BudgetModel &model) {
    QStringList rows;
    for (const Expense &e : model.expenses())
        rows << QStringLiteral("%1|%2|%3|%4")
                    .arg(e.name, e.date.toString(Qt::ISODate), e.amountCents.toString(), e.category);
    return rows;
}
}  // namespace

TEST_CASE("Subscriptions: an edited subscription keeps its new values after the app restarts") {
    TempDir tmp;
    QDate originalLastCharged;
    {
        CoverageSubSession first(tmp.path(), kToday);
        REQUIRE(first.controller.saveSubscription(
            coverageSubEntry("Netflix", "15.49", "Subscriptions", "2"), kToday));
        REQUIRE(first.model.subscriptions().size() == 1);
        originalLastCharged = first.model.subscriptions().at(0).lastChargedMonth;
        REQUIRE(originalLastCharged.isValid());

        REQUIRE(first.controller.saveSubscription(
            coverageSubEntry("Netflix Premium", "19.99", "Subscriptions", "10", 0), kToday));
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM subscriptions") == 1);  // edited in place, no duplicate
    {
        CoverageSubSession second(tmp.path(), kToday);
        REQUIRE(second.model.subscriptions().size() == 1);
        const Subscription &s = second.model.subscriptions().at(0);
        CHECK(s.name == QStringLiteral("Netflix Premium"));
        CHECK(s.amountCents == 1999);
        CHECK(s.billingDay == 10);
        CHECK(s.category == QStringLiteral("Subscriptions"));
        CHECK(s.lastChargedMonth == originalLastCharged);
    }
}

TEST_CASE("Subscriptions: a cancelled subscription stays gone after restarts and its past charges stay") {
    TempDir tmp;
    QStringList postedRows;
    {
        CoverageSubSession first(tmp.path(), kToday);
        Subscription s;
        s.name = QStringLiteral("Netflix");
        s.amountCents = 1549;
        s.category = QStringLiteral("Subscriptions");
        s.billingDay = 2;
        s.lastChargedMonth = QDate(2026, 11, 1);
        QString error;
        REQUIRE_MESSAGE(first.model.addSubscription(s, &error), error.toStdString());
        REQUIRE(first.controller.postDueSubscriptions(kToday) == 1);
        postedRows = coverageExpenseRows(first.model);
        REQUIRE(postedRows.size() == 1);

        REQUIRE(first.controller.cancelSubscription(0));
        CHECK(first.model.subscriptions().isEmpty());
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM subscriptions") == 0);
    {
        CoverageSubSession second(tmp.path(), kToday);
        CHECK(second.model.subscriptions().isEmpty());
        CHECK(coverageExpenseRows(second.model) == postedRows);
    }
    {
        CoverageSubSession later(tmp.path(), QDate(2027, 3, 15));  // months later: nothing is charged
        CHECK(later.controller.postDueSubscriptions(QDate(2027, 3, 15)) == 0);
        CHECK(later.model.subscriptions().isEmpty());
        CHECK(coverageExpenseRows(later.model) == postedRows);
    }
}

TEST_CASE("Subscriptions: replacing a subscription in the store updates its row and adds none") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));  // a store saves only after it has loaded the file
        Subscription s;
        s.name = QStringLiteral("Spotify");
        s.amountCents = 1099;
        s.category = QStringLiteral("Subscriptions");
        s.billingDay = 5;
        s.lastChargedMonth = QDate(2026, 11, 1);
        REQUIRE(model.addSubscription(s));
        REQUIRE(store.save(model));
    }
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.subscriptions().size() == 1);
        Subscription changed = model.subscriptions().at(0);
        changed.name = QStringLiteral("Spotify Family");
        changed.amountCents = 1699;
        changed.billingDay = 28;
        REQUIRE(model.replaceSubscription(0, changed));
        REQUIRE(store.save(model));
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM subscriptions") == 1);
    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.subscriptions().size() == 1);
    CHECK(reloaded.subscriptions().at(0).name == QStringLiteral("Spotify Family"));
    CHECK(reloaded.subscriptions().at(0).amountCents == 1699);
    CHECK(reloaded.subscriptions().at(0).billingDay == 28);
    CHECK(reloaded.subscriptions().at(0).lastChargedMonth == QDate(2026, 11, 1));
}
