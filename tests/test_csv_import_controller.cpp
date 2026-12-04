// CSV import through the Controller: the preview (counts, duplicates, categories, whole-file
// errors, Match the columns), importing (tag, note, one save, no questions), and undo. Built
// from docs/plans/csv-import.md "Reading rules", "Classification", "Saving" and Review Focus 3.
// Files are written to a QTemporaryDir; every case passes a fixed `today` (2026-12-03, so the
// tag is "Import Dec 3"). A BudgetStore holds a lock on its file, so the reopen cases end the
// first session's scope before reading the file again.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "CategoryRules.h"
#include "Subscriptions.h"
#include "persistence_test_support.h"

#include <QByteArray>
#include <QDate>
#include <QFile>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>

#include <memory>

using namespace persistence_test;

namespace {
const QDate kDec3(2026, 12, 3);
const QDate kJan5(2025, 1, 5);
const QDate kJan6(2025, 1, 6);

QString S(const char *text) { return QString::fromUtf8(text); }

const char *kChaseHeader = "Transaction Date,Post Date,Description,Category,Type,Amount,Memo\n";

QString writeFile(const QTemporaryDir &dir, const QString &name, const QByteArray &bytes) {
    const QString path = dir.filePath(name);
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(bytes);
    file.close();
    return path;
}

// One Chase card purchase line (the file stores spending as negative).
QByteArray chaseRow(const char *date, const QByteArray &name, const char *negativeAmount) {
    return QByteArray(date) + "," + date + "," + name + ",Shopping,Sale," + negativeAmount + ",\n";
}

struct Wired {
    QTemporaryDir dir;
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    Wired() { controller.setDisplay(&display); }

    QString csv(const QByteArray &body, const char *name = "chase.csv") {
        return writeFile(dir, S(name), QByteArray(kChaseHeader) + body);
    }
    void addExisting(const char *amount, const QDate &date, const char *name,
                     const char *category = "Other") {
        QString error;
        REQUIRE_MESSAGE(model.addExpense(S(amount), date, S(category), {}, S(name), QString(), &error),
                        error.toStdString());
    }
    qsizetype count() const { return model.expenses().size(); }
    // The expense with this name, or nullptr.
    const Expense *find(const char *name) const {
        for (const Expense &e : model.expenses())
            if (e.name == S(name)) return &e;
        return nullptr;
    }
};

// A saved file plus the store, model and controller on it. Ending its scope releases the file.
struct Session {
    std::unique_ptr<BudgetStore> store;
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    Session(const QString &path, const QDate &today) : store(std::make_unique<BudgetStore>(path)) {
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved(today));
    }
};

// A file of `count` distinct purchases, one per line.
QByteArray manyPurchases(int count) {
    QByteArray body;
    for (int i = 0; i < count; ++i)
        body += chaseRow("01/05/2025", "SHOP " + QByteArray::number(i), "-1.00");
    return body;
}
}  // namespace

TEST_CASE("preview counts what is new, already there, skipped and unreadable") {
    Wired w;
    w.addExisting("30.00", kJan6, "BOOKSTORE");
    const QString path = w.csv(chaseRow("01/05/2025", "CORNER CAFE", "-4.50") +
                               chaseRow("01/06/2025", "BOOKSTORE", "-30.00") +
                               "01/07/2025,01/08/2025,Payment Thank You,,Payment,100.00,\n" +
                               "01/08/2025,01/09/2025,BAD ROW,,Sale,,\n" +
                               chaseRow("01/09/2025", "GYM", "-20.00"));
    const ImportPreview p = w.controller.previewCsvImport(path);
    CHECK(p.error.isEmpty());
    CHECK_FALSE(p.needsColumns);
    CHECK(p.fileName == S("chase.csv"));
    CHECK(p.path == path);
    CHECK(p.formatName == S("Chase card"));
    CHECK(p.rowsFound == 5);
    CHECK(p.duplicates == 1);
    CHECK(p.notSpending == 1);
    CHECK(p.badRows == 1);
    REQUIRE(p.rows.size() == 2);
    CHECK(p.rows[0].name == S("CORNER CAFE"));
    CHECK(p.rows[0].date == kJan5);
    CHECK(p.rows[0].amount == S("$4.50"));
    CHECK(p.rows[0].amountText == S("4.50"));
    CHECK(p.rows[0].line == 2);
    CHECK(p.rows[1].name == S("GYM"));
    CHECK(p.rows[1].line == 6);
    CHECK(p.categories == ruleCategories());
}

TEST_CASE("previewing changes nothing") {
    Wired w;
    const QString path = w.csv(chaseRow("01/05/2025", "CORNER CAFE", "-4.50"));
    const ImportPreview p = w.controller.previewCsvImport(path);
    REQUIRE(p.rows.size() == 1);
    CHECK(w.count() == 0);
}

TEST_CASE("a row is a duplicate of an existing expense with the same date, amount and name, ignoring case and extra spaces") {
    Wired w;
    w.addExisting("4.50", kJan5, "corner   cafe");
    const QString path = w.csv(chaseRow("01/05/2025", "  CORNER CAFE ", "-4.50"));
    const ImportPreview p = w.controller.previewCsvImport(path);
    CHECK(p.duplicates == 1);
    CHECK(p.rows.isEmpty());
}

TEST_CASE("a row is not a duplicate when the date differs") {
    Wired w;
    w.addExisting("4.50", kJan6, "CORNER CAFE");
    const ImportPreview p = w.controller.previewCsvImport(w.csv(chaseRow("01/05/2025", "CORNER CAFE", "-4.50")));
    CHECK(p.duplicates == 0);
    CHECK(p.rows.size() == 1);
}

TEST_CASE("a row is not a duplicate when the amount differs") {
    Wired w;
    w.addExisting("4.50", kJan5, "CORNER CAFE");
    const ImportPreview p = w.controller.previewCsvImport(w.csv(chaseRow("01/05/2025", "CORNER CAFE", "-4.51")));
    CHECK(p.duplicates == 0);
    CHECK(p.rows.size() == 1);
}

TEST_CASE("a row is not a duplicate when the name differs") {
    Wired w;
    w.addExisting("4.50", kJan5, "CORNER CAFE");
    const ImportPreview p = w.controller.previewCsvImport(w.csv(chaseRow("01/05/2025", "OTHER CAFE", "-4.50")));
    CHECK(p.duplicates == 0);
    CHECK(p.rows.size() == 1);
}

TEST_CASE("a row repeated later in the same file is a duplicate of the earlier row") {
    Wired w;
    const ImportPreview p = w.controller.previewCsvImport(
        w.csv(chaseRow("01/05/2025", "CORNER CAFE", "-4.50") + chaseRow("01/05/2025", "corner cafe", "-4.50") +
              chaseRow("01/05/2025", "CORNER CAFE", "-4.75")));
    CHECK(p.duplicates == 1);
    REQUIRE(p.rows.size() == 2);
    CHECK(p.rows[0].amountText == S("4.50"));
    CHECK(p.rows[1].amountText == S("4.75"));
}

TEST_CASE("long names match after the cut: a 70-character description duplicates a name saved at 60") {
    Wired w;
    const QByteArray seventy = QByteArray("LONG NAME ") + QByteArray(60, 'x');
    REQUIRE(seventy.size() == 70);
    const QByteArray sixty = seventy.left(60);
    w.addExisting("4.50", kJan5, sixty.constData());
    const ImportPreview p = w.controller.previewCsvImport(w.csv(chaseRow("01/05/2025", seventy, "-4.50")));
    CHECK(p.duplicates == 1);
    CHECK(p.rows.isEmpty());
}

TEST_CASE("previewed names are cut to 60 characters") {
    Wired w;
    const ImportPreview p =
        w.controller.previewCsvImport(w.csv(chaseRow("01/05/2025", QByteArray(70, 'a'), "-4.50")));
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].name == QString(60, QLatin1Char('a')));
}

TEST_CASE("a student rule beats a built-in rule") {
    Wired w;
    QString error;
    REQUIRE(w.model.addRule({S("Starbucks"), S("Entertainment")}, &error));
    const ImportPreview p = w.controller.previewCsvImport(
        w.csv(chaseRow("01/05/2025", "STARBUCKS STORE 123", "-4.50") +
              chaseRow("01/05/2025", "PHILZ COFFEE", "-5.50")));
    REQUIRE(p.rows.size() == 2);
    CHECK(p.rows[0].category == S("Entertainment"));
    CHECK(p.rows[1].category == S("Dining out"));  // the built-in still works for a rule-free name
}

TEST_CASE("a built-in rule matches whole words only") {
    Wired w;
    const ImportPreview p = w.controller.previewCsvImport(
        w.csv(chaseRow("01/05/2025", "LUCKY #55", "-12.00") +
              chaseRow("01/05/2025", "LUCKYSTRIKE BOWLING", "-12.00") +
              chaseRow("01/05/2025", "SUPER LUCKYS DINER", "-12.00")));
    REQUIRE(p.rows.size() == 3);
    CHECK(p.rows[0].category == S("Groceries"));
    CHECK(p.rows[1].category == S("Other"));
    CHECK(p.rows[2].category == S("Other"));
}

TEST_CASE("a name with no matching rule gets Other") {
    Wired w;
    const ImportPreview p =
        w.controller.previewCsvImport(w.csv(chaseRow("01/05/2025", "ZZZ UNKNOWN VENDOR", "-4.50")));
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].category == S("Other"));
}

TEST_CASE("a built-in rule the student turned off does not categorize an imported row") {
    Wired w;
    QString error;
    REQUIRE(w.model.setBuiltInRuleEnabled(S("Starbucks"), false, &error));
    const ImportPreview p =
        w.controller.previewCsvImport(w.csv(chaseRow("01/05/2025", "STARBUCKS STORE 123", "-4.50")));
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].category == S("Other"));
}

TEST_CASE("SCU Student Budget export: only Expense rows import, they keep a valid category, and duplicates use date, amount and category") {
    Wired w;
    w.addExisting("12.50", kJan5, "", "Groceries");
    w.addExisting("7.00", kJan6, "", "Other");
    const QString path = writeFile(
        w.dir, S("export.csv"),
        "Type,Category,Amount (USD),Expense date,Budget start,Budget end,Tags\n"
        "Budget,Groceries,200.00,,2025-01-01,2025-01-31,\n"
        "Expense,Groceries,12.50,2025-01-05,,,\n"
        "Expense,Transport,7.00,2025-01-06,,,\n"
        "Expense,Pizza Night,3.00,2025-01-07,,,\n");
    const ImportPreview p = w.controller.previewCsvImport(path);
    CHECK(p.formatName == S("SCU Student Budget"));
    CHECK(p.notSpending == 1);
    CHECK(p.duplicates == 1);  // the Groceries 12.50 on Jan 5
    REQUIRE(p.rows.size() == 2);
    CHECK(p.rows[0].category == S("Transport"));  // same date and amount as an Other, different category
    CHECK(p.rows[1].category == S("Other"));      // Pizza Night is not one of ruleCategories()
}

TEST_CASE("importCsvRows adds the previewed rows and keeps a category the student edited") {
    Wired w;
    ImportPreview p = w.controller.previewCsvImport(
        w.csv(chaseRow("01/05/2025", "STARBUCKS STORE 123", "-4.50") + chaseRow("01/06/2025", "GYM", "-20.00")));
    REQUIRE(p.rows.size() == 2);
    p.rows[0].category = S("Entertainment");
    const ImportResult r = w.controller.importCsvRows(p, kDec3);
    CHECK(r.added == 2);
    REQUIRE(w.count() == 2);
    const Expense *starbucks = w.find("STARBUCKS STORE 123");
    REQUIRE(starbucks != nullptr);
    CHECK(starbucks->category == S("Entertainment"));
    CHECK(starbucks->date == kJan5);
    CHECK(starbucks->amountCents == 450);
    const Expense *gym = w.find("GYM");
    REQUIRE(gym != nullptr);
    CHECK(gym->category == S("Other"));
    CHECK(gym->amountCents == 2000);
}

TEST_CASE("every imported expense is tagged Import Dec 3 with a note naming the file and day") {
    Wired w;
    const ImportPreview p = w.controller.previewCsvImport(
        w.csv(chaseRow("01/05/2025", "CORNER CAFE", "-4.50") + chaseRow("01/06/2025", "GYM", "-20.00")));
    const ImportResult r = w.controller.importCsvRows(p, kDec3);
    CHECK(r.tag == S("Import Dec 3"));
    REQUIRE(w.count() == 2);
    for (const Expense &e : w.model.expenses()) {
        CHECK(e.tags == QStringList{S("Import Dec 3")});
        CHECK(e.note == S("Imported from chase.csv on Dec 3, 2026."));
    }
}

TEST_CASE("the note cuts a long file name to 80 characters") {
    Wired w;
    const QByteArray stem(90, 'f');
    const QString path = writeFile(w.dir, QString::fromUtf8(stem) + ".csv",
                                   QByteArray(kChaseHeader) + chaseRow("01/05/2025", "CORNER CAFE", "-4.50"));
    const ImportPreview p = w.controller.previewCsvImport(path);
    REQUIRE(p.rows.size() == 1);
    w.controller.importCsvRows(p, kDec3);
    REQUIRE(w.count() == 1);
    const QString fileName = QString::fromUtf8(stem) + ".csv";
    CHECK(w.model.expenses()[0].note == QStringLiteral("Imported from %1 on Dec 3, 2026.").arg(fileName.left(80)));
}

TEST_CASE("the summary says Added 2 expenses with the total and every skipped part") {
    Wired w;
    w.addExisting("30.00", kJan6, "BOOKSTORE");
    const QString path = w.csv(chaseRow("01/05/2025", "CORNER CAFE", "-10.00") +
                               chaseRow("01/06/2025", "BOOKSTORE", "-30.00") +
                               "01/07/2025,01/08/2025,Payment Thank You,,Payment,100.00,\n" +
                               "01/08/2025,01/09/2025,BAD ROW,,Sale,,\n" +
                               chaseRow("01/09/2025", "GYM", "-14.50"));
    const ImportResult r = w.controller.importCsvRows(w.controller.previewCsvImport(path), kDec3);
    CHECK(r.added == 2);
    CHECK(r.duplicates == 1);
    CHECK(r.notSpending == 1);
    CHECK(r.badRows == 1);
    CHECK(r.total.contains(S("24.50")));
    CHECK(r.canUndo);
    CHECK(r.message ==
          S("Added 2 expenses ($24.50). Skipped 1 already in Expenses, 1 payment or income, 1 unreadable row."));
    REQUIRE(w.display.messages.size() == 1);
    CHECK(w.display.messages[0].first == r.message);
    CHECK_FALSE(w.display.messages[0].second);
}

TEST_CASE("the summary says 1 expense when one was added and lists only the non-zero skipped parts") {
    Wired w;
    const ImportResult only = w.controller.importCsvRows(
        w.controller.previewCsvImport(w.csv(chaseRow("01/05/2025", "CORNER CAFE", "-5.00"))), kDec3);
    CHECK(only.message == S("Added 1 expense ($5.00)."));

    const ImportResult again = w.controller.importCsvRows(
        w.controller.previewCsvImport(w.csv(chaseRow("01/05/2025", "CORNER CAFE", "-5.00") +
                                            chaseRow("01/06/2025", "GYM", "-6.00"), "second.csv")),
        kDec3);
    CHECK(again.message == S("Added 1 expense ($6.00). Skipped 1 already in Expenses."));
}

TEST_CASE("importing the same file twice adds nothing the second time") {
    Wired w;
    const QString path = w.csv(chaseRow("01/05/2025", "CORNER CAFE", "-4.50") + chaseRow("01/06/2025", "GYM", "-20.00"));
    const ImportPreview first = w.controller.previewCsvImport(path);
    REQUIRE(first.rows.size() == 2);
    CHECK(w.controller.importCsvRows(first, kDec3).added == 2);
    REQUIRE(w.count() == 2);

    const ImportPreview second = w.controller.previewCsvImport(path);
    CHECK(second.rows.isEmpty());
    CHECK(second.duplicates == 2);

    // A stale preview is checked again against the model as it is now.
    const ImportResult stale = w.controller.importCsvRows(first, kDec3);
    CHECK(stale.added == 0);
    CHECK(w.count() == 2);
}

TEST_CASE("importing saves once, asks no budget decision, and the store holds the expenses") {
    TempDir tmp;
    const QByteArray row = chaseRow("12/05/2026", "SAFEWAY #44", "-20.40");
    {
        Wired reference;  // the same setup, adding the expense by hand: this does ask
        IncomePlan plan;
        plan.monthlyMoneyCents = 150000;
        plan.bills.append({S("Rent"), 50000});
        REQUIRE(reference.model.setIncomePlan(plan));
        REQUIRE(reference.model.addBudget({S("Groceries"), 10000, QDate(2026, 12, 1), QDate(2026, 12, 31)}));
        REQUIRE(reference.model.addExpense(S("92.00"), QDate(2026, 12, 5), S("Groceries")));
        reference.display = FakeDisplay();
        reference.controller.addExpense(S("20.40"), QDate(2026, 12, 5), S("Groceries"));
        REQUIRE(reference.display.decisions.size() == 1);
    }
    {
        Session s(tmp.path(), kDec3);
        IncomePlan plan;
        plan.monthlyMoneyCents = 150000;
        plan.bills.append({S("Rent"), 50000});
        REQUIRE(s.model.setIncomePlan(plan));
        REQUIRE(s.model.addBudget({S("Groceries"), 10000, QDate(2026, 12, 1), QDate(2026, 12, 31)}));
        REQUIRE(s.model.addExpense(S("92.00"), QDate(2026, 12, 5), S("Groceries")));
        const QString path = writeFile(tmp.dir, S("safeway.csv"), QByteArray(kChaseHeader) + row);
        s.display = FakeDisplay();

        const ImportPreview p = s.controller.previewCsvImport(path);
        REQUIRE(p.rows.size() == 1);
        CHECK(p.rows[0].category == S("Groceries"));
        const ImportResult r = s.controller.importCsvRows(p, kDec3);
        CHECK(r.added == 1);
        CHECK(s.display.decisions.empty());
        CHECK(s.display.conflicts.empty());
        CHECK(s.display.deletions.empty());
        CHECK(s.display.incomeSetupQuestions == 0);
        for (char event : s.display.events) CHECK((event == 'S' || event == 'M'));
        CHECK(s.model.expenses().size() == 2);
    }
    const BudgetModel onDisk = reopen(tmp.path());
    REQUIRE(onDisk.expenses().size() == 2);
    CHECK(onDisk.expenses().back().name == S("SAFEWAY #44"));
    CHECK(onDisk.expenses().back().tags == QStringList{S("Import Dec 3")});
}

TEST_CASE("a subscription that is due is not posted by the import") {
    Wired w;
    Subscription sub;
    sub.name = S("Spotify");
    sub.amountCents = 1099;
    sub.category = S("Subscriptions");
    sub.billingDay = 1;
    sub.lastChargedMonth = QDate(2026, 11, 1);
    QString error;
    REQUIRE_MESSAGE(w.model.addSubscription(sub, &error), error.toStdString());
    const qsizetype before = w.count();
    const ImportPreview p = w.controller.previewCsvImport(
        w.csv(chaseRow("01/05/2025", "CORNER CAFE", "-4.50") + chaseRow("01/06/2025", "GYM", "-20.00")));
    w.controller.importCsvRows(p, kDec3);
    CHECK(w.count() == before + 2);
    REQUIRE(w.model.subscriptions().size() == 1);
    CHECK(w.model.subscriptions()[0].lastChargedMonth == QDate(2026, 11, 1));
}

TEST_CASE("undo removes exactly the imported batch and saves") {
    TempDir tmp;
    {
        Session s(tmp.path(), kDec3);
        REQUIRE(s.controller.addExpense(S("9.99"), kJan5, S("Other"), {}, S("MY OWN EXPENSE")));
        const QString path = writeFile(tmp.dir, S("chase.csv"),
                                       QByteArray(kChaseHeader) + chaseRow("01/05/2025", "CORNER CAFE", "-4.50") +
                                           chaseRow("01/06/2025", "GYM", "-20.00"));
        const ImportResult r = s.controller.importCsvRows(s.controller.previewCsvImport(path), kDec3);
        REQUIRE(r.added == 2);
        REQUIRE(r.canUndo);
        REQUIRE(s.model.expenses().size() == 3);

        CHECK(s.controller.undoLastImport());
        REQUIRE(s.model.expenses().size() == 1);
        CHECK(s.model.expenses()[0].name == S("MY OWN EXPENSE"));
    }
    const BudgetModel onDisk = reopen(tmp.path());
    REQUIRE(onDisk.expenses().size() == 1);
    CHECK(onDisk.expenses()[0].name == S("MY OWN EXPENSE"));
}

TEST_CASE("undo refuses as a whole after one imported expense was edited") {
    Wired w;
    const ImportPreview p = w.controller.previewCsvImport(
        w.csv(chaseRow("01/05/2025", "CORNER CAFE", "-4.50") + chaseRow("01/06/2025", "GYM", "-20.00")));
    REQUIRE(w.controller.importCsvRows(p, kDec3).added == 2);
    REQUIRE(w.count() == 2);
    qsizetype gymAt = -1;
    for (qsizetype i = 0; i < w.count(); ++i)
        if (w.model.expenses()[i].name == S("GYM")) gymAt = i;
    REQUIRE(gymAt >= 0);
    const Expense gym = w.model.expenses()[gymAt];
    REQUIRE(w.model.replaceExpense(gymAt, S("21.00"), gym.date, gym.category, gym.tags, gym.name, gym.note));
    w.display = FakeDisplay();

    CHECK_FALSE(w.controller.undoLastImport());
    CHECK(w.count() == 2);
    REQUIRE_FALSE(w.display.messages.empty());
    CHECK(w.display.messages.back().second);
    CHECK(w.display.messages.back().first ==
          S("Some imported expenses changed, so the import can't be undone. Filter by the tag Import Dec 3 to find them."));
}

TEST_CASE("undoing a second time, or with nothing imported, returns false") {
    Wired w;
    CHECK_FALSE(w.controller.undoLastImport());
    const ImportPreview p = w.controller.previewCsvImport(w.csv(chaseRow("01/05/2025", "CORNER CAFE", "-4.50")));
    REQUIRE(w.controller.importCsvRows(p, kDec3).added == 1);
    CHECK(w.controller.undoLastImport());
    CHECK(w.count() == 0);
    CHECK_FALSE(w.controller.undoLastImport());
    CHECK(w.count() == 0);
}

TEST_CASE("a missing file is a whole-file error and nothing else is set") {
    Wired w;
    const ImportPreview p = w.controller.previewCsvImport(w.dir.filePath(S("nope.csv")));
    CHECK_FALSE(p.error.isEmpty());
    CHECK_FALSE(p.needsColumns);
    CHECK(p.rows.isEmpty());
    CHECK(p.rowsFound == 0);
    CHECK(p.duplicates == 0);
    CHECK(p.badRows == 0);
}

TEST_CASE("a file over 2 MiB is refused with the export-a-shorter-range message") {
    Wired w;
    QByteArray big = QByteArray(kChaseHeader);
    big += QByteArray(2 * 1024 * 1024, ' ');
    const ImportPreview p = w.controller.previewCsvImport(writeFile(w.dir, S("big.csv"), big));
    CHECK(p.error == S("This file is over 2 MB. Export a shorter date range."));
    CHECK(p.rows.isEmpty());
    CHECK(p.rowsFound == 0);
}

TEST_CASE("a file with a NUL byte is not a CSV file") {
    Wired w;
    QByteArray bytes = QByteArray(kChaseHeader) + chaseRow("01/05/2025", "CORNER CAFE", "-4.50");
    bytes.insert(bytes.size() / 2, '\0');
    const ImportPreview p = w.controller.previewCsvImport(writeFile(w.dir, S("binary.csv"), bytes));
    CHECK(p.error == S("This isn't a CSV file."));
    CHECK(p.rows.isEmpty());
}

TEST_CASE("an empty file and a header-only file each say so") {
    Wired w;
    const ImportPreview empty = w.controller.previewCsvImport(writeFile(w.dir, S("empty.csv"), QByteArray()));
    CHECK_FALSE(empty.error.isEmpty());
    const ImportPreview headerOnly = w.controller.previewCsvImport(w.csv(QByteArray()));
    CHECK_FALSE(headerOnly.error.isEmpty());
    CHECK(headerOnly.rows.isEmpty());
}

TEST_CASE("exactly 2,000 data rows import fine and 2,001 is an error") {
    Wired w;
    const ImportPreview ok = w.controller.previewCsvImport(w.csv(manyPurchases(2000), "ok.csv"));
    CHECK(ok.error.isEmpty());
    CHECK(ok.rowsFound == 2000);
    CHECK(ok.rows.size() == 2000);

    const ImportPreview tooMany = w.controller.previewCsvImport(w.csv(manyPurchases(2001), "many.csv"));
    CHECK(tooMany.error == S("This file has more than 2,000 rows. Export a shorter date range."));
    CHECK(tooMany.rows.isEmpty());
}

TEST_CASE("an unknown header asks for the columns, with titles and up to two samples each") {
    Wired w;
    const QString path = writeFile(w.dir, S("odd.csv"),
                                   "When,Who,How much\n"
                                   "01/05/2025,Coffee Shop,-4.50\n"
                                   "01/06/2025,Book Store,-12.00\n"
                                   "01/07/2025,Gym,-30.00\n");
    const ImportPreview p = w.controller.previewCsvImport(path);
    CHECK(p.error.isEmpty());
    CHECK(p.needsColumns);
    CHECK(p.fileName == S("odd.csv"));
    CHECK(p.columnTitles == QStringList{S("When"), S("Who"), S("How much")});
    REQUIRE(p.samples.size() == 3);
    CHECK(p.samples[0] == QStringList{S("01/05/2025"), S("01/06/2025")});
    CHECK(p.samples[1] == QStringList{S("Coffee Shop"), S("Book Store")});
    CHECK(p.samples[2] == QStringList{S("-4.50"), S("-12.00")});
    CHECK(p.columns.hasHeader);
    CHECK(p.columns.spendingNegative);  // the file's majority sign
    CHECK(p.rows.isEmpty());
    CHECK(w.count() == 0);
}

TEST_CASE("a bare Date, Description, Amount file asks for the columns pre-filled, with spending positive when most amounts are") {
    Wired w;
    const QString path = writeFile(w.dir, S("bare.csv"),
                                   "Date,Description,Amount\n"
                                   "01/05/2025,Coffee,5.25\n"
                                   "01/06/2025,Books,12.00\n"
                                   "01/07/2025,Refund,-3.00\n");
    const ImportPreview p = w.controller.previewCsvImport(path);
    CHECK(p.needsColumns);
    CHECK(p.columns.hasHeader);
    CHECK(p.columns.date == 0);
    CHECK(p.columns.name == 1);
    CHECK(p.columns.amount == 2);
    CHECK_FALSE(p.columns.spendingNegative);
}

TEST_CASE("previewing with chosen columns yields the rows, with spending negative or positive") {
    Wired w;
    const QString path = writeFile(w.dir, S("odd.csv"),
                                   "When,Who,How much\n"
                                   "01/05/2025,Coffee Shop,-4.50\n"
                                   "01/06/2025,Paycheck,100.00\n");
    CsvColumns columns;
    columns.hasHeader = true;
    columns.date = 0;
    columns.name = 1;
    columns.amount = 2;

    columns.spendingNegative = true;
    const ImportPreview negative = w.controller.previewCsvImport(path, columns);
    CHECK(negative.error.isEmpty());
    CHECK_FALSE(negative.needsColumns);
    CHECK(negative.notSpending == 1);
    REQUIRE(negative.rows.size() == 1);
    CHECK(negative.rows[0].name == S("Coffee Shop"));
    CHECK(negative.rows[0].amountText == S("4.50"));
    CHECK(negative.rows[0].date == kJan5);

    columns.spendingNegative = false;
    const ImportPreview positive = w.controller.previewCsvImport(path, columns);
    CHECK(positive.notSpending == 1);
    REQUIRE(positive.rows.size() == 1);
    CHECK(positive.rows[0].name == S("Paycheck"));
    CHECK(positive.rows[0].amountText == S("100.00"));
}

TEST_CASE("previewing with chosen Debit and Credit columns imports the filled Debit rows") {
    Wired w;
    const QString path = writeFile(w.dir, S("split.csv"),
                                   "Posted,Memo,Withdrawal,Deposit\n"
                                   "01/05/2025,Coffee,4.50,\n"
                                   "01/06/2025,Paycheck,,100.00\n");
    CsvColumns columns;
    columns.hasHeader = true;
    columns.date = 0;
    columns.name = 1;
    columns.debit = 2;
    columns.credit = 3;
    const ImportPreview p = w.controller.previewCsvImport(path, columns);
    CHECK_FALSE(p.needsColumns);
    CHECK(p.notSpending == 1);
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].name == S("Coffee"));
    CHECK(p.rows[0].amountText == S("4.50"));
}

TEST_CASE("previewing with chosen columns and no header reads the first row as data") {
    Wired w;
    const QString path = writeFile(w.dir, S("noheader.csv"),
                                   "01/05/2025,Coffee Shop,-4.50\n"
                                   "01/06/2025,Book Store,-12.00\n");
    CsvColumns columns;
    columns.hasHeader = false;
    columns.date = 0;
    columns.name = 1;
    columns.amount = 2;
    columns.spendingNegative = true;
    const ImportPreview p = w.controller.previewCsvImport(path, columns);
    REQUIRE(p.rows.size() == 2);
    CHECK(p.rows[0].name == S("Coffee Shop"));
    CHECK(p.rows[0].line == 1);
}

TEST_CASE("bad rows are counted with Line N notes, at most five") {
    Wired w;
    QByteArray body = chaseRow("01/05/2025", "GOOD ROW", "-4.50");
    for (int i = 0; i < 7; ++i) body += ",01/06/2025,NO DATE ROW,Food,Sale,-5.00,\n";
    const ImportPreview p = w.controller.previewCsvImport(w.csv(body));
    CHECK(p.badRows == 7);
    REQUIRE(p.badNotes.size() == 5);
    CHECK(p.badNotes[0] == S("Line 3: no date"));
    CHECK(p.badNotes[4] == S("Line 7: no date"));
    CHECK(p.rows.size() == 1);
}

// ---- Round 2: review findings ---------------------------------------------------------

TEST_CASE("re-importing the app's own export adds nothing, uncategorized included") {
    Wired w;
    w.addExisting("12.50", kJan5, "", "Groceries");
    w.addExisting("7.25", kJan5, "", "");           // no category
    w.addExisting("30.00", kJan6, "", "Textbooks");  // outside ruleCategories()
    REQUIRE(w.count() == 3);
    const QString path = w.dir.filePath(S("own-export.csv"));
    QString error;
    REQUIRE_MESSAGE(w.controller.exportCsv(path, &error), error.toStdString());

    const ImportPreview p = w.controller.previewCsvImport(path);
    CHECK(p.error.isEmpty());
    CHECK(p.formatName == S("SCU Student Budget"));
    CHECK(p.duplicates == 3);
    CHECK(p.rows.isEmpty());
}

TEST_CASE("a row with a 20-digit amount is one bad row and the other rows still import") {
    Wired w;
    const QString path = w.csv(chaseRow("01/05/2025", "CORNER CAFE", "-4.50") +
                               chaseRow("01/06/2025", "HUGE ROW", "-12345678901234567890.00") +
                               chaseRow("01/07/2025", "GYM", "-20.00"));
    const ImportPreview p = w.controller.previewCsvImport(path);
    CHECK(p.badRows == 1);
    REQUIRE(p.rows.size() == 2);

    const ImportResult r = w.controller.importCsvRows(p, kDec3);
    CHECK(r.added == 2);
    CHECK(r.badRows == 1);
    CHECK(w.count() == 2);
    CHECK(w.find("CORNER CAFE") != nullptr);
    CHECK(w.find("GYM") != nullptr);
}

TEST_CASE("an import whose rows all became duplicates saves nothing, shows no not-saved message and keeps the earlier undo") {
    TempDir tmp;
    Session s(tmp.path(), kDec3);
    const QString path = writeFile(tmp.dir, S("chase.csv"),
                                   QByteArray(kChaseHeader) + chaseRow("01/05/2025", "CORNER CAFE", "-4.50") +
                                       chaseRow("01/06/2025", "GYM", "-20.00"));
    const ImportPreview first = s.controller.previewCsvImport(path);
    REQUIRE(first.rows.size() == 2);
    REQUIRE(s.controller.importCsvRows(first, kDec3).added == 2);
    REQUIRE(s.model.expenses().size() == 2);

    // From here every save fails, so an import that saves anything shows a not-saved message.
    REQUIRE(rawExec(tmp.path(), {S("CREATE TRIGGER block_expenses BEFORE INSERT ON expenses "
                                   "BEGIN SELECT RAISE(ABORT, 'disk is full'); END")}));
    s.display = FakeDisplay();

    const ImportResult again = s.controller.importCsvRows(first, kDec3);  // all duplicates now
    CHECK(again.added == 0);
    CHECK(again.duplicates == 2);
    for (const auto &message : s.display.messages)
        CHECK_FALSE(message.first.contains(S("not saved"), Qt::CaseInsensitive));

    // The first import can still be undone, and undo removes that whole batch.
    s.display = FakeDisplay();
    CHECK(s.controller.undoLastImport());
    CHECK(s.model.expenses().isEmpty());
}

TEST_CASE("Money out columns holding minus amounts still import as spending with positive amounts") {
    Wired w;
    const QString path = writeFile(w.dir, S("split-minus.csv"),
                                   "Posted,Memo,Money out,Money in\n"
                                   "01/05/2025,Coffee,-4.50,\n"
                                   "01/06/2025,Paycheck,,100.00\n"
                                   "01/07/2025,Books,-12.00,\n");
    CsvColumns columns;
    columns.hasHeader = true;
    columns.date = 0;
    columns.name = 1;
    columns.debit = 2;
    columns.credit = 3;
    const ImportPreview p = w.controller.previewCsvImport(path, columns);
    CHECK_FALSE(p.needsColumns);
    CHECK(p.badRows == 0);
    CHECK(p.notSpending == 1);  // the Money in row
    REQUIRE(p.rows.size() == 2);
    CHECK(p.rows[0].name == S("Coffee"));
    CHECK(p.rows[0].amountText == S("4.50"));
    CHECK(p.rows[1].name == S("Books"));
    CHECK(p.rows[1].amountText == S("12.00"));

    const ImportResult r = w.controller.importCsvRows(p, kDec3);
    CHECK(r.added == 2);
    REQUIRE(w.find("Coffee") != nullptr);
    CHECK(w.find("Coffee")->amountCents == 450);
}

// ---- Round 3: final-review findings ---------------------------------------------------

TEST_CASE("with only a Money out column chosen, filled rows import as spending and a blank one is Bad") {
    Wired w;
    const QString path = writeFile(w.dir, S("money-out-only.csv"),
                                   "Posted,Memo,Money out\n"
                                   "01/05/2025,Coffee,4.50\n"
                                   "01/06/2025,Paycheck,\n"
                                   "01/07/2025,Books,12.00\n");
    CsvColumns columns;
    columns.hasHeader = true;
    columns.date = 0;
    columns.name = 1;
    columns.debit = 2;  // credit and amount stay -1
    const ImportPreview p = w.controller.previewCsvImport(path, columns);
    CHECK_FALSE(p.needsColumns);
    CHECK(p.error.isEmpty());
    CHECK(p.badRows == 1);
    REQUIRE(p.badNotes.size() == 1);
    CHECK(p.badNotes[0] == S("Line 3: no amount"));
    REQUIRE(p.rows.size() == 2);
    CHECK(p.rows[0].name == S("Coffee"));
    CHECK(p.rows[0].amountText == S("4.50"));
    CHECK(p.rows[1].name == S("Books"));
    CHECK(p.rows[1].amountText == S("12.00"));
}

TEST_CASE("a bank row with a blank description is new, not a duplicate of a named expense with the same date, amount and category") {
    Wired w;
    w.addExisting("4.50", kJan5, "LUNCH", "Other");
    const ImportPreview p = w.controller.previewCsvImport(w.csv(chaseRow("01/05/2025", "", "-4.50")));
    CHECK(p.error.isEmpty());
    CHECK(p.duplicates == 0);
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].category == S("Other"));
}
