// The CSV import sheet's form: Match the columns, then the list of new expenses with a category
// pill on each. Checked offscreen through the child objectNames the widget promises in
// src/view/ImportSheet.h, with no controller. Built from docs/plans/csv-import.md "What the
// student gets" and "Interfaces".
#include "doctest.h"

#include "view/ImportSheet.h"

#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QLayout>
#include <QList>
#include <QPushButton>

#include <memory>

namespace {
ImportPreviewRow makeRow(int line, const char *name, const char *amount, const char *category,
                         int day) {
    ImportPreviewRow row;
    row.line = line;
    row.date = QDate(2025, 1, day);
    row.dateText = row.date.toString("MMM d, yyyy");
    row.name = name;
    row.amount = QString("$") + amount;
    row.amountText = amount;
    row.category = category;
    return row;
}

ImportPreview makePreview() {
    ImportPreview p;
    p.fileName = "chase.csv";
    p.formatName = "Chase card";
    p.rowsFound = 18;
    p.duplicates = 4;
    p.notSpending = 5;
    p.badRows = 6;
    p.badNotes = {"Line 7: no date"};
    p.categories = {"Dining points", "Groceries", "Dining out", "Other"};
    p.rows = {makeRow(2, "STARBUCKS STORE 123", "20.54", "Dining out", 5),
              makeRow(3, "TRADER JOE'S #123", "45.67", "Groceries", 6),
              makeRow(5, "ZZZ UNKNOWN VENDOR", "9.00", "Other", 7)};
    return p;
}

ImportPreview makeColumnsPreview() {
    ImportPreview p;
    p.fileName = "odd.csv";
    p.needsColumns = true;
    p.columnTitles = {"When", "Who", "How much"};
    p.samples = {{"01/05/2025", "01/06/2025"}, {"Coffee Shop", "Book Store"}, {"-4.50", "-12.00"}};
    p.columns.hasHeader = true;
    p.columns.date = 0;
    p.columns.name = 1;
    p.columns.amount = 2;
    p.columns.spendingNegative = false;
    return p;
}

template <class T> T *child(QWidget &w, const char *name) {
    T *c = w.findChild<T *>(name);
    REQUIRE(c != nullptr);
    return c;
}

QPushButton *pillFor(ImportSheet &sheet, int line) {
    const QList<QPushButton *> pills = sheet.findChildren<QPushButton *>("importCategoryPill");
    for (QPushButton *pill : pills)
        if (pill->property("line").toInt() == line) return pill;
    return nullptr;
}

bool anyLabelContains(QWidget &w, const QString &text) {
    const QList<QLabel *> labels = w.findChildren<QLabel *>();
    for (QLabel *label : labels)
        if (label->text().contains(text)) return true;
    return false;
}

void layoutAt(ImportSheet &sheet, int width) {
    sheet.resize(width, 900);
    if (sheet.layout()) sheet.layout()->activate();
    sheet.show();
    QApplication::processEvents();
}
}  // namespace

TEST_CASE("an unknown layout shows the Match the columns step and not the list") {
    ImportSheet sheet;
    sheet.showPreview(makeColumnsPreview());
    QWidget *step = child<QWidget>(sheet, "importColumnsStep");
    CHECK(step->isVisibleTo(&sheet));
    CHECK(sheet.findChildren<QWidget *>("importSheetRow").isEmpty());
}

TEST_CASE("the column pickers list the file's columns and pre-select the guessed ones") {
    ImportSheet sheet;
    sheet.showPreview(makeColumnsPreview());
    QComboBox *date = child<QComboBox>(sheet, "importDateColumn");
    QComboBox *name = child<QComboBox>(sheet, "importNameColumn");
    QComboBox *amount = child<QComboBox>(sheet, "importAmountColumn");
    child<QComboBox>(sheet, "importDebitColumn");
    child<QComboBox>(sheet, "importCreditColumn");
    CHECK(date->currentText().contains("When"));
    CHECK(name->currentText().contains("Who"));
    CHECK(amount->currentText().contains("How much"));
    for (QComboBox *box : {date, name, amount}) {
        QString all;
        for (int i = 0; i < box->count(); ++i) all += box->itemText(i) + "|";
        CHECK(all.contains("When"));
        CHECK(all.contains("Who"));
        CHECK(all.contains("How much"));
    }
}

TEST_CASE("the step shows the sample values under the pickers") {
    ImportSheet sheet;
    sheet.showPreview(makeColumnsPreview());
    CHECK(anyLabelContains(sheet, "01/05/2025"));
    CHECK(anyLabelContains(sheet, "Coffee Shop"));
    CHECK(anyLabelContains(sheet, "-12.00"));
}

TEST_CASE("Spending shows as is pre-set from the guess, and the header pill is on") {
    ImportSheet sheet;
    sheet.showPreview(makeColumnsPreview());  // the guess says spending is positive
    CHECK(child<QPushButton>(sheet, "importSpendingPositive")->isChecked());
    CHECK_FALSE(child<QPushButton>(sheet, "importSpendingNegative")->isChecked());
    CHECK(child<QPushButton>(sheet, "importHasHeader")->isChecked());
}

TEST_CASE("choosing Negative amounts changes the answer Continue hands back") {
    ImportSheet sheet;
    sheet.showPreview(makeColumnsPreview());
    CHECK_FALSE(sheet.chosenColumns().spendingNegative);
    child<QPushButton>(sheet, "importSpendingNegative")->click();
    CHECK(sheet.chosenColumns().spendingNegative);
    CHECK(child<QPushButton>(sheet, "importSpendingNegative")->isChecked());
    CHECK_FALSE(child<QPushButton>(sheet, "importSpendingPositive")->isChecked());
}

TEST_CASE("Continue calls onColumnsChosen with the chosen columns") {
    ImportSheet sheet;
    sheet.showPreview(makeColumnsPreview());
    int calls = 0;
    CsvColumns got;
    sheet.onColumnsChosen = [&](const CsvColumns &columns) {
        ++calls;
        got = columns;
    };
    child<QPushButton>(sheet, "importColumnsContinue")->click();
    CHECK(calls == 1);
    CHECK(got.hasHeader);
    CHECK(got.date == 0);
    CHECK(got.name == 1);
    CHECK(got.amount == 2);
    CHECK_FALSE(got.spendingNegative);
}

TEST_CASE("picking other columns shows up in chosenColumns") {
    ImportSheet sheet;
    sheet.showPreview(makeColumnsPreview());
    QComboBox *date = child<QComboBox>(sheet, "importDateColumn");
    int target = -1;
    for (int i = 0; i < date->count(); ++i)
        if (date->itemText(i).contains("Who")) target = i;
    REQUIRE(target >= 0);
    date->setCurrentIndex(target);
    CHECK(sheet.chosenColumns().date == 1);
}

TEST_CASE("a preview with rows shows one row and one category pill per new expense") {
    ImportSheet sheet;
    sheet.showPreview(makePreview());
    CHECK(sheet.findChildren<QWidget *>("importSheetRow").size() == 3);
    CHECK(sheet.findChildren<QPushButton *>("importCategoryPill").size() == 3);
    QWidget *step = sheet.findChild<QWidget *>("importColumnsStep");
    CHECK((step == nullptr || !step->isVisibleTo(&sheet)));
    REQUIRE(pillFor(sheet, 2) != nullptr);
    CHECK(pillFor(sheet, 2)->text().contains("Dining out"));
    REQUIRE(pillFor(sheet, 3) != nullptr);
    CHECK(pillFor(sheet, 3)->text().contains("Groceries"));
    REQUIRE(pillFor(sheet, 5) != nullptr);
    CHECK(pillFor(sheet, 5)->text().contains("Other"));
    CHECK(anyLabelContains(sheet, "STARBUCKS STORE 123"));
    CHECK(anyLabelContains(sheet, "$45.67"));
}

TEST_CASE("the summary line mentions the new, already-in-Expenses, skipped and unreadable counts") {
    ImportSheet sheet;
    sheet.showPreview(makePreview());
    const QString text = child<QLabel>(sheet, "importSheetSummary")->text();
    CHECK(text.contains("3 new expense"));
    CHECK(text.contains("4 already in Expenses"));
    CHECK(text.contains("5 payments, refunds or income"));
    CHECK(text.contains("6 rows couldn't be read"));
}

TEST_CASE("the unreadable rows' reasons are listed") {
    ImportSheet sheet;
    sheet.showPreview(makePreview());
    CHECK(anyLabelContains(sheet, "Line 7: no date"));
}

TEST_CASE("choosing a category changes the pill text and the edited preview") {
    ImportSheet sheet;
    sheet.showPreview(makePreview());
    sheet.chooseCategory(2, "Groceries");
    REQUIRE(pillFor(sheet, 2) != nullptr);
    CHECK(pillFor(sheet, 2)->text().contains("Groceries"));
    CHECK_FALSE(pillFor(sheet, 2)->text().contains("Dining out"));

    const ImportPreview edited = sheet.editedPreview();
    REQUIRE(edited.rows.size() == 3);
    CHECK(edited.rows[0].line == 2);
    CHECK(edited.rows[0].category == "Groceries");
    CHECK(edited.rows[1].category == "Groceries");  // unchanged
    CHECK(edited.rows[2].category == "Other");      // unchanged
    CHECK(edited.rows[0].name == "STARBUCKS STORE 123");
}

TEST_CASE("the edited preview keeps the rows as shown when nothing was changed") {
    ImportSheet sheet;
    const ImportPreview original = makePreview();
    sheet.showPreview(original);
    const ImportPreview edited = sheet.editedPreview();
    REQUIRE(edited.rows.size() == original.rows.size());
    for (int i = 0; i < original.rows.size(); ++i) {
        CHECK(edited.rows[i].line == original.rows[i].line);
        CHECK(edited.rows[i].category == original.rows[i].category);
        CHECK(edited.rows[i].amountText == original.rows[i].amountText);
    }
}

TEST_CASE("the Import button names the count and hands the edited preview to onImport") {
    ImportSheet sheet;
    sheet.showPreview(makePreview());
    QPushButton *confirm = child<QPushButton>(sheet, "importConfirm");
    CHECK(confirm->isEnabled());
    CHECK(confirm->text().contains("3"));
    int calls = 0;
    ImportPreview got;
    sheet.onImport = [&](const ImportPreview &preview) {
        ++calls;
        got = preview;
    };
    sheet.chooseCategory(3, "Dining points");
    confirm->click();
    CHECK(calls == 1);
    REQUIRE(got.rows.size() == 3);
    CHECK(got.rows[1].line == 3);
    CHECK(got.rows[1].category == "Dining points");
    CHECK(got.rows[0].category == "Dining out");
}

TEST_CASE("the Import button is disabled when there are no new rows") {
    ImportSheet sheet;
    ImportPreview p = makePreview();
    p.rows.clear();
    p.duplicates = 18;
    sheet.showPreview(p);
    QPushButton *confirm = child<QPushButton>(sheet, "importConfirm");
    CHECK_FALSE(confirm->isEnabled());
    CHECK(sheet.findChildren<QWidget *>("importSheetRow").isEmpty());
    int calls = 0;
    sheet.onImport = [&](const ImportPreview &) { ++calls; };
    confirm->click();
    CHECK(calls == 0);
    CHECK(child<QLabel>(sheet, "importSheetSummary")->text().contains("18 already in Expenses"));
}

TEST_CASE("showing a new preview replaces the rows of the earlier one") {
    ImportSheet sheet;
    sheet.showPreview(makePreview());
    ImportPreview smaller = makePreview();
    smaller.rows.resize(1);
    sheet.showPreview(smaller);
    CHECK(sheet.findChildren<QWidget *>("importSheetRow").size() == 1);
    CHECK(sheet.findChildren<QPushButton *>("importCategoryPill").size() == 1);
    CHECK(sheet.editedPreview().rows.size() == 1);
}

TEST_CASE("at 390 px wide nothing in the preview is wider than the sheet") {
    ImportSheet sheet;
    ImportPreview p = makePreview();
    p.rows.append(makeRow(9, "AN EXTREMELY LONG MERCHANT NAME THAT KEEPS GOING AND GOING UNTIL SIXTY", "1234.56",
                          "Rent & utilities", 8));
    sheet.showPreview(p);
    layoutAt(sheet, 390);
    const QList<QWidget *> kids = sheet.findChildren<QWidget *>();
    REQUIRE_FALSE(kids.isEmpty());
    for (QWidget *kid : kids) {
        if (!kid->isVisibleTo(&sheet)) continue;
        CHECK_MESSAGE(kid->width() <= sheet.width(), kid->objectName().toStdString());
        const int right = kid->mapTo(&sheet, QPoint(0, 0)).x() + kid->width();
        CHECK_MESSAGE(right <= sheet.width(), kid->objectName().toStdString());
    }
}

TEST_CASE("at 390 px wide nothing in the Match the columns step is wider than the sheet") {
    ImportSheet sheet;
    sheet.setDark(true);
    ImportPreview p = makeColumnsPreview();
    p.columnTitles = {"A very long column heading for the transaction date", "Who", "How much"};
    p.samples[0] = {"Sunday, the fifth of January, 2025", "Monday, the sixth of January, 2025"};
    sheet.showPreview(p);
    layoutAt(sheet, 390);
    const QList<QWidget *> kids = sheet.findChildren<QWidget *>();
    REQUIRE_FALSE(kids.isEmpty());
    for (QWidget *kid : kids) {
        if (!kid->isVisibleTo(&sheet)) continue;
        CHECK_MESSAGE(kid->width() <= sheet.width(), kid->objectName().toStdString());
        const int right = kid->mapTo(&sheet, QPoint(0, 0)).x() + kid->width();
        CHECK_MESSAGE(right <= sheet.width(), kid->objectName().toStdString());
    }
}

// ---- Round 2: review findings ---------------------------------------------------------

namespace {
void pick(QComboBox *box, const char *title) {
    for (int i = 0; i < box->count(); ++i)
        if (box->itemText(i).contains(title)) {
            box->setCurrentIndex(i);
            return;
        }
    FAIL("no column titled " << title);
}
void pickNone(QComboBox *box) { box->setCurrentIndex(box->findText("None")); }
}  // namespace

TEST_CASE("Continue starts enabled when the guess has a date and an amount column") {
    ImportSheet sheet;
    sheet.showPreview(makeColumnsPreview());
    CHECK(child<QPushButton>(sheet, "importColumnsContinue")->isEnabled());
}

TEST_CASE("Continue is disabled while there is no date column and enabled once one is picked") {
    ImportSheet sheet;
    sheet.showPreview(makeColumnsPreview());
    QPushButton *go = child<QPushButton>(sheet, "importColumnsContinue");
    QComboBox *date = child<QComboBox>(sheet, "importDateColumn");
    pickNone(date);
    CHECK_FALSE(go->isEnabled());
    pick(date, "When");
    CHECK(go->isEnabled());
}

TEST_CASE("Continue is disabled while there is neither an amount nor a debit column") {
    ImportSheet sheet;
    sheet.showPreview(makeColumnsPreview());
    QPushButton *go = child<QPushButton>(sheet, "importColumnsContinue");
    QComboBox *amount = child<QComboBox>(sheet, "importAmountColumn");
    pickNone(amount);
    CHECK_FALSE(go->isEnabled());
    pick(amount, "How much");
    CHECK(go->isEnabled());
}

TEST_CASE("Continue is enabled with a date, a Money out and a Money in column and no Amount column") {
    ImportSheet sheet;
    sheet.showPreview(makeColumnsPreview());
    QPushButton *go = child<QPushButton>(sheet, "importColumnsContinue");
    pickNone(child<QComboBox>(sheet, "importAmountColumn"));
    REQUIRE_FALSE(go->isEnabled());
    pick(child<QComboBox>(sheet, "importDebitColumn"), "How much");
    pick(child<QComboBox>(sheet, "importCreditColumn"), "Who");
    CHECK(go->isEnabled());
}

TEST_CASE("Continue is disabled from the start when the guess found no date column") {
    ImportPreview p = makeColumnsPreview();
    p.columns.date = -1;
    ImportSheet sheet;
    sheet.showPreview(p);
    CHECK_FALSE(child<QPushButton>(sheet, "importColumnsContinue")->isEnabled());
}

TEST_CASE("a disabled Continue does not call onColumnsChosen") {
    ImportSheet sheet;
    sheet.showPreview(makeColumnsPreview());
    int calls = 0;
    sheet.onColumnsChosen = [&](const CsvColumns &) { ++calls; };
    pickNone(child<QComboBox>(sheet, "importDateColumn"));
    child<QPushButton>(sheet, "importColumnsContinue")->click();
    CHECK(calls == 0);
}

TEST_CASE("a preview row with an empty name shows its category as the row title and a pill name that does not end in for") {
    ImportPreview p = makePreview();
    p.rows = {makeRow(2, "", "12.50", "Groceries", 5)};
    ImportSheet sheet;
    sheet.showPreview(p);
    QList<QWidget *> rows = sheet.findChildren<QWidget *>("importSheetRow");
    REQUIRE(rows.size() == 1);
    const QList<QLabel *> labels = rows[0]->findChildren<QLabel *>();
    REQUIRE_FALSE(labels.isEmpty());
    CHECK(labels.first()->text() == QString("Groceries"));  // the first line is not blank
    for (QLabel *label : labels) CHECK_FALSE(label->text().isEmpty());

    QPushButton *pill = pillFor(sheet, 2);
    REQUIRE(pill != nullptr);
    CHECK_FALSE(pill->accessibleName().isEmpty());
    CHECK_FALSE(pill->accessibleName().trimmed().endsWith("for"));
}

TEST_CASE("a preview row with a name keeps the name as its title") {
    ImportSheet sheet;
    sheet.showPreview(makePreview());
    QList<QWidget *> rows = sheet.findChildren<QWidget *>("importSheetRow");
    REQUIRE(rows.size() == 3);
    const QList<QLabel *> labels = rows[0]->findChildren<QLabel *>();
    REQUIRE_FALSE(labels.isEmpty());
    CHECK(labels.first()->text() == QString("STARBUCKS STORE 123"));
    CHECK(pillFor(sheet, 2)->accessibleName().contains("STARBUCKS STORE 123"));
}

TEST_CASE("a row carrying the file's category shows it on the pill, and the edited preview keeps it until a pick") {
    ImportPreview p = makePreview();
    p.rows = {makeRow(2, "", "30.00", "Other", 5), makeRow(3, "", "7.25", "Other", 6),
              makeRow(4, "", "9.00", "Other", 7)};
    p.rows[0].fileCategory = QString("Textbooks");
    p.rows[1].fileCategory = QString("");  // Uncategorized
    ImportSheet sheet;
    sheet.showPreview(p);

    REQUIRE(pillFor(sheet, 2) != nullptr);
    CHECK(pillFor(sheet, 2)->text().contains("Textbooks"));
    CHECK_FALSE(pillFor(sheet, 2)->text().contains("Other"));
    REQUIRE(pillFor(sheet, 3) != nullptr);
    CHECK_FALSE(pillFor(sheet, 3)->text().contains("Other"));
    REQUIRE(pillFor(sheet, 4) != nullptr);
    CHECK(pillFor(sheet, 4)->text().contains("Other"));  // no file category: the row's own

    ImportPreview edited = sheet.editedPreview();
    REQUIRE(edited.rows.size() == 3);
    REQUIRE(edited.rows[0].fileCategory.has_value());
    CHECK(*edited.rows[0].fileCategory == QString("Textbooks"));
    REQUIRE(edited.rows[1].fileCategory.has_value());
    CHECK(edited.rows[1].fileCategory->isEmpty());
    CHECK_FALSE(edited.rows[2].fileCategory.has_value());

    sheet.chooseCategory(2, "Groceries");
    edited = sheet.editedPreview();
    CHECK_FALSE(edited.rows[0].fileCategory.has_value());
    CHECK(edited.rows[0].category == "Groceries");
    CHECK(edited.rows[1].fileCategory.has_value());  // the other line is untouched
    CHECK(pillFor(sheet, 2)->text().contains("Groceries"));
}
