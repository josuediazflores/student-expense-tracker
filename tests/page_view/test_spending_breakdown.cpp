// The Spending page's Breakdown card: a ring chart above the category bars, sharing colours.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "BudgetView.h"
#include "Charts.h"
#include "SpendingWidgets.h"

#include <QApplication>
#include <QComboBox>
#include <QDate>
#include <QDir>
#include <QImage>
#include <QPalette>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryDir>

#include <memory>

namespace {

// The real object graph with a temp database and temp settings, on the Spending tab at
// phone width. Members are destroyed in reverse order: view, controller, model, store, dir.
struct SpendingFixture {
    QTemporaryDir dir;
    std::unique_ptr<BudgetStore> store;
    std::unique_ptr<BudgetModel> model;
    std::unique_ptr<BudgetController> controller;
    std::unique_ptr<BudgetView> view;

    SpendingFixture() {
        QCoreApplication::setApplicationName(QStringLiteral("SCU Student Budget page view tests"));
        QCoreApplication::setOrganizationName(QStringLiteral("SCU page view tests"));
        QStandardPaths::setTestModeEnabled(true);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
        QSettings settings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("SCU"),
                           QStringLiteral("Student Budget"));
        settings.setValue(QStringLiteral("navigation/animateTabChanges"), false);
        settings.sync();

        store = std::make_unique<BudgetStore>(dir.filePath(QStringLiteral("budget.sqlite")));
        model = std::make_unique<BudgetModel>();
        controller = std::make_unique<BudgetController>(*model);
        view = std::make_unique<BudgetView>(*controller);
        controller->setStore(store.get());
        controller->setDisplay(view.get());
        controller->loadSaved();
    }

    void seed() {
        const QDate today = QDate::currentDate();
        const struct {
            const char *category;
            const char *amount;
        } spending[] = {{"Groceries", "120.00"}, {"Dining", "95.50"},   {"Transport", "70.25"},
                        {"Entertainment", "45.75"}, {"Shopping", "33.10"}, {"Health", "21.40"},
                        {"Books", "12.30"}};
        for (const auto &item : spending)
            REQUIRE(controller->addExpense(QString::fromLatin1(item.amount), today,
                                           QString::fromLatin1(item.category)));
        // "Bills" in the Breakdown comes from the income plan's bills, not from a category.
        REQUIRE(controller->saveIncomePlan(QStringLiteral("1500"),
                                           {BillEntry{QStringLiteral("Phone plan"),
                                                      QStringLiteral("55.00"), QString()}}));
    }

    // Average and vs. average need earlier months to compare against.
    void seedHistory() {
        const QDate today = QDate::currentDate();
        for (int k = 1; k <= 3; ++k)
            for (const char *category : {"Groceries", "Dining", "Transport"})
                REQUIRE(controller->addExpense(QStringLiteral("40.00"), today.addMonths(-k),
                                               QString::fromLatin1(category)));
    }

    void openSpendingAtPhoneSize() {
        view->resize(390, 844);
        view->show();
        QApplication::processEvents();
        QTabBar *tabs = nullptr;
        int index = -1;
        for (QTabBar *bar : view->findChildren<QTabBar *>())
            for (int i = 0; i < bar->count(); ++i)
                if (bar->tabText(i) == QStringLiteral("Spending")) {
                    tabs = bar;
                    index = i;
                }
        REQUIRE(tabs != nullptr);
        tabs->setCurrentIndex(index);
        QApplication::processEvents();
    }

    RingChart *ring() const { return view->findChild<RingChart *>(QStringLiteral("spendingRing")); }
    CategoryBars *bars() const {
        return view->findChild<CategoryBars *>(QStringLiteral("spendingBars"));
    }
    QPushButton *includeBills() const {
        return view->findChild<QPushButton *>(QStringLiteral("spendingIncludeBills"));
    }
    QComboBox *compare() const {
        return view->findChild<QComboBox *>(QStringLiteral("spendingCompare"));
    }
};

bool hasSliceLabelled(const RingChart *ring, const QString &label) {
    for (const RingSlice &slice : ring->slices())
        if (slice.label == label) return true;
    return false;
}

bool hasRowLabelled(const CategoryBars *bars, const QString &label) {
    for (int i = 0; i < bars->rowCount(); ++i)
        if (bars->rowText(i).startsWith(label)) return true;
    return false;
}

QPalette darkPalette() {
    QPalette palette;
    palette.setColor(QPalette::Window, QColor("#1e1e1e"));
    palette.setColor(QPalette::WindowText, QColor("#eeeeee"));
    palette.setColor(QPalette::Base, QColor("#252528"));
    palette.setColor(QPalette::Text, QColor("#eeeeee"));
    palette.setColor(QPalette::Button, QColor("#303034"));
    palette.setColor(QPalette::ButtonText, QColor("#eeeeee"));
    return palette;
}

void checkRingMatchesBars(SpendingFixture &f, const QString &shot) {
    RingChart *ring = f.ring();
    CategoryBars *bars = f.bars();
    REQUIRE(ring != nullptr);
    REQUIRE(bars != nullptr);

    CHECK(ring->isVisible());
    CHECK(ring->height() >= 150);
    CHECK(ring->mapTo(f.view.get(), QPoint(ring->width(), 0)).x() <= 390);

    const QImage image = ring->grab().toImage();
    REQUIRE(image.width() > 2);
    REQUIRE(image.height() > 2);
    const QRgb background = image.pixel(2, 2);
    int differing = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.pixel(x, y) != background) ++differing;
    CHECK(differing > 500);

    const QVector<RingSlice> slices = ring->slices();
    const QVector<QColor> colors = ring->colors();
    REQUIRE(slices.size() == 5);
    CHECK(slices.last().label == QStringLiteral("Everything else"));
    CHECK(hasSliceLabelled(ring, QStringLiteral("Bills")));
    CHECK(f.view->findChild<QWidget *>(QStringLiteral("spendingRingToggle")) == nullptr);

    REQUIRE(colors.size() >= slices.size());
    REQUIRE(bars->rowCount() > 0);
    for (int row = 0; row < bars->rowCount(); ++row) {
        int match = -1;
        for (int k = 0; k < 4; ++k)
            if (bars->rowText(row).startsWith(slices.at(k).label)) match = k;
        INFO("bar row " << row << ": " << bars->rowText(row).toStdString());
        if (match >= 0)
            CHECK(bars->rowColor(row) == colors.at(match));
        else
            CHECK(bars->rowColor(row) == colors.last());
    }

    QDir().mkpath(QStringLiteral("/tmp/uifix-shots"));
    CHECK(ring->parentWidget()->grab().save(shot));
}

}  // namespace

TEST_CASE("the breakdown shows a ring whose slice colours match the bars") {
    SpendingFixture f;
    f.seed();
    f.openSpendingAtPhoneSize();
    checkRingMatchesBars(f, QStringLiteral("/tmp/uifix-shots/breakdown-light.png"));
}

TEST_CASE("the breakdown ring and bars match in dark mode too") {
    const QPalette original = QApplication::palette();
    QApplication::setPalette(darkPalette());
    {
        SpendingFixture f;
        f.seed();
        f.openSpendingAtPhoneSize();
        checkRingMatchesBars(f, QStringLiteral("/tmp/uifix-shots/breakdown-dark.png"));
    }
    QApplication::setPalette(original);
}

TEST_CASE("leaving out bills updates the ring and the bars") {
    SpendingFixture f;
    f.seed();
    f.openSpendingAtPhoneSize();
    RingChart *ring = f.ring();
    CategoryBars *bars = f.bars();
    QPushButton *toggle = f.includeBills();
    REQUIRE(ring != nullptr);
    REQUIRE(bars != nullptr);
    REQUIRE(toggle != nullptr);

    REQUIRE(hasSliceLabelled(ring, QStringLiteral("Bills")));
    REQUIRE(hasRowLabelled(bars, QStringLiteral("Bills")));

    toggle->click();
    QApplication::processEvents();
    CHECK_FALSE(hasSliceLabelled(ring, QStringLiteral("Bills")));
    CHECK_FALSE(hasRowLabelled(bars, QStringLiteral("Bills")));

    toggle->click();
    QApplication::processEvents();
    CHECK(hasSliceLabelled(ring, QStringLiteral("Bills")));
    CHECK(hasRowLabelled(bars, QStringLiteral("Bills")));
}

TEST_CASE("the ring hides in comparison views") {
    SpendingFixture f;
    f.seed();
    f.seedHistory();
    f.openSpendingAtPhoneSize();
    RingChart *ring = f.ring();
    CategoryBars *bars = f.bars();
    QComboBox *combo = f.compare();
    REQUIRE(ring != nullptr);
    REQUIRE(bars != nullptr);
    REQUIRE(combo != nullptr);
    REQUIRE(ring->isVisible());

    for (int index : {2, 3, 1}) {
        INFO("compare index " << index);
        combo->setCurrentIndex(index);
        emit combo->activated(index);
        QApplication::processEvents();
        CHECK_FALSE(ring->isVisible());
        CHECK(bars->isVisible());
    }

    combo->setCurrentIndex(0);
    emit combo->activated(0);
    QApplication::processEvents();
    CHECK(ring->isVisible());
}
