// CategoryBars when comparing two periods: a key at the top, and two bars per row told apart
// by fill (solid against striped), not by color alone.
#include "doctest.h"

#include "SpendingWidgets.h"

#include <QApplication>
#include <QCoreApplication>
#include <QEvent>
#include <QList>

namespace {
// Also runs deferred deletes, so rows that setRows replaced are really gone.
void process() {
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QApplication::processEvents();
}

CompareKey decemberKey() {
    CompareKey key;
    key.currentName = QStringLiteral("December 2026");
    key.currentTotal = QStringLiteral("$149.00");
    key.otherName = QStringLiteral("November 2026");
    key.otherTotal = QStringLiteral("$130.00");
    return key;
}

CategoryBarRow comparedRow(const QString &label, const QString &amount, const QString &otherAmount,
                           const QString &detail, double fraction, double otherFraction) {
    CategoryBarRow row;
    row.label = label;
    row.amount = amount;
    row.otherAmount = otherAmount;
    row.detail = detail;
    row.fraction = fraction;
    row.otherFraction = otherFraction;
    row.color = QColor(Qt::red);
    return row;
}

QVector<CategoryBarRow> comparedRows() {
    return {comparedRow(QStringLiteral("Groceries"), QStringLiteral("$122.00"), QStringLiteral("$80.00"),
                        QStringLiteral("+$42.00 more"), 1.0, 80.0 / 122.0),
            comparedRow(QStringLiteral("Dining out"), QStringLiteral("$15.00"), QStringLiteral("$0.00"),
                        QStringLiteral("New"), 15.0 / 122.0, 0.0)};
}

QVector<CategoryBarRow> plainRows() {
    CategoryBarRow row;
    row.label = QStringLiteral("Groceries");
    row.amount = QStringLiteral("$120.00");
    row.detail = QStringLiteral("42%");
    row.fraction = 0.5;
    row.color = QColor(Qt::blue);
    return {row};
}

// Descendants of `root` with this object name that a user could see.
QList<QWidget *> shownNamed(QWidget *root, const QString &name, const QWidget *within) {
    QList<QWidget *> shown;
    for (QWidget *widget : root->findChildren<QWidget *>(name))
        if (widget->isVisibleTo(within)) shown.append(widget);
    return shown;
}
}  // namespace

TEST_CASE("Compare bars: a key sits above the rows and reads out both bars and totals") {
    CategoryBars bars;
    bars.resize(390, 600);
    bars.setRows(comparedRows(), decemberKey());
    bars.show();
    process();

    QWidget *key = bars.findChild<QWidget *>("compareKey");
    REQUIRE(key != nullptr);
    CHECK(key->isVisibleTo(&bars));
    CHECK(key->accessibleName() ==
          QStringLiteral("Solid bar: December 2026, $149.00. Striped bar: November 2026, $130.00."));
    REQUIRE(bars.rowCount() == 2);
    CHECK(key->mapTo(&bars, QPoint(0, 0)).y() < bars.rowWidget(0)->mapTo(&bars, QPoint(0, 0)).y());
}

TEST_CASE("Compare bars: every compared row has one solid bar and one striped bar with the given fractions") {
    CategoryBars bars;
    bars.resize(390, 600);
    bars.setRows(comparedRows(), decemberKey());
    bars.show();
    process();

    const QVector<CategoryBarRow> rows = comparedRows();
    REQUIRE(bars.rowCount() == 2);
    for (int i = 0; i < bars.rowCount(); ++i) {
        CAPTURE(i);
        const QList<QWidget *> current = bars.rowWidget(i)->findChildren<QWidget *>("currentBar");
        const QList<QWidget *> other = bars.rowWidget(i)->findChildren<QWidget *>("otherBar");
        REQUIRE(current.size() == 1);
        REQUIRE(other.size() == 1);
        CHECK(current.first()->isVisibleTo(&bars));
        CHECK(other.first()->isVisibleTo(&bars));
        CHECK(current.first()->property("fill").toString() == QStringLiteral("solid"));
        CHECK(other.first()->property("fill").toString() == QStringLiteral("striped"));
        CHECK(current.first()->property("fraction").toDouble() == doctest::Approx(rows.at(i).fraction));
        CHECK(other.first()->property("fraction").toDouble() == doctest::Approx(rows.at(i).otherFraction));
    }
}

TEST_CASE("Compare bars: a compared row is named label, both periods with amounts, then the change") {
    CategoryBars bars;
    bars.resize(390, 600);
    bars.setRows(comparedRows(), decemberKey());
    bars.show();
    process();

    REQUIRE(bars.rowCount() == 2);
    CHECK(bars.rowText(0) ==
          QStringLiteral("Groceries, December 2026 $122.00, November 2026 $80.00, +$42.00 more"));
    CHECK(bars.rowText(1) ==
          QStringLiteral("Dining out, December 2026 $15.00, November 2026 $0.00, New"));
    CHECK(bars.rowWidget(0)->accessibleName() == bars.rowText(0));
}

TEST_CASE("Compare bars: without a key there is no key, no striped bar, and the plain row name") {
    CategoryBars bars;
    bars.resize(390, 600);
    bars.setRows(plainRows());
    bars.show();
    process();

    CHECK(shownNamed(&bars, QStringLiteral("compareKey"), &bars).isEmpty());
    CHECK(bars.findChildren<QWidget *>("otherBar").isEmpty());
    REQUIRE(bars.rowCount() == 1);
    CHECK(bars.rowText(0) == QStringLiteral("Groceries, $120.00, 42%"));
    CHECK(bars.rowWidget(0)->accessibleName() == QStringLiteral("Groceries, $120.00, 42%"));
}

TEST_CASE("Compare bars: going from keyed rows back to plain rows hides the key and drops the striped bars") {
    CategoryBars bars;
    bars.resize(390, 600);
    bars.setRows(comparedRows(), decemberKey());
    bars.show();
    process();
    REQUIRE(shownNamed(&bars, QStringLiteral("compareKey"), &bars).size() == 1);
    REQUIRE(shownNamed(&bars, QStringLiteral("otherBar"), &bars).size() == 2);

    bars.setRows(plainRows());
    process();
    CHECK(shownNamed(&bars, QStringLiteral("compareKey"), &bars).isEmpty());
    CHECK(shownNamed(&bars, QStringLiteral("otherBar"), &bars).isEmpty());
    REQUIRE(bars.rowCount() == 1);
    CHECK(bars.rowText(0) == QStringLiteral("Groceries, $120.00, 42%"));

    // And back again: the key returns.
    bars.setRows(comparedRows(), decemberKey());
    process();
    CHECK(shownNamed(&bars, QStringLiteral("compareKey"), &bars).size() == 1);
    CHECK(shownNamed(&bars, QStringLiteral("otherBar"), &bars).size() == 2);
}

TEST_CASE("Compare bars: long names and big amounts stay inside a 300 px wide list") {
    CompareKey key;
    key.currentName = QStringLiteral("Dec 27, 2026 to Jan 2, 2027");
    key.currentTotal = QStringLiteral("$12,345.67");
    key.otherName = QStringLiteral("Dec 20–26, 2026");
    key.otherTotal = QStringLiteral("$12,345.67");
    QVector<CategoryBarRow> rows;
    for (int i = 0; i < 3; ++i)
        rows.append(comparedRow(QStringLiteral("Entertainment and subscriptions"),
                                QStringLiteral("$12,345.67"), QStringLiteral("$12,345.67"),
                                QStringLiteral("+$1,234.56 more"), 1.0, 0.9));

    CategoryBars bars;
    bars.resize(300, 800);
    bars.setRows(rows, key);
    bars.show();
    process();

    CHECK(bars.minimumSizeHint().width() <= 300);
    int checked = 0;
    for (QWidget *widget : bars.findChildren<QWidget *>()) {
        if (!widget->isVisible()) continue;
        CAPTURE(widget->objectName());
        CAPTURE(widget->metaObject()->className());
        const int right = widget->mapTo(&bars, QPoint(0, 0)).x() + widget->width();
        CHECK(right <= 300);
        ++checked;
    }
    CHECK(checked > 0);
}
