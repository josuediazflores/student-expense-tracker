// Rounded pop-up windows (combo lists, menus) and the calendar styler, checked offscreen.
#include "doctest.h"

#include "view/RoundedPopups.h"

#include <QAbstractItemDelegate>
#include <QAbstractItemView>
#include <QApplication>
#include <QCalendarWidget>
#include <QComboBox>
#include <QMenu>
#include <QTableView>
#include <QTextCharFormat>
#include <QWidget>

TEST_CASE("a plain widget is not a rounded window") {
    QWidget plain;
    CHECK_FALSE(RoundedPopups::isRounded(&plain));
}

TEST_CASE("a combo box list opens in a rounded window of its own") {
    RoundedPopups::install(*qApp);
    QWidget host;
    host.resize(375, 400);
    auto *combo = new QComboBox(&host);
    combo->addItems({"Groceries", "Rent", "Fun"});
    host.show();
    QApplication::processEvents();
    combo->showPopup();
    QApplication::processEvents();
    QWidget *popup = combo->view()->window();
    CHECK(popup != combo->window());
    CHECK(RoundedPopups::isRounded(popup));
    combo->hidePopup();
}

TEST_CASE("a menu pop-up is rounded") {
    RoundedPopups::install(*qApp);
    QMenu menu;
    menu.addAction("Delete");
    menu.popup(QPoint(0, 0));
    QApplication::processEvents();
    CHECK(RoundedPopups::isRounded(&menu));
    menu.hide();
}

TEST_CASE("installing the pop-up filter twice is harmless") {
    RoundedPopups::install(*qApp);
    RoundedPopups::install(*qApp);
    QMenu menu;
    menu.addAction("Delete");
    menu.popup(QPoint(0, 0));
    QApplication::processEvents();
    CHECK(RoundedPopups::isRounded(&menu));
    menu.hide();
}

TEST_CASE("the light calendar has plain weekends, no grid and a muted header") {
    QCalendarWidget cal;
    RoundedPopups::styleCalendar(&cal, false);
    const QColor text("#1d1d1f");
    CHECK(cal.weekdayTextFormat(Qt::Monday).foreground().color() == text);
    CHECK(cal.weekdayTextFormat(Qt::Saturday).foreground().color() == text);
    CHECK(cal.weekdayTextFormat(Qt::Sunday).foreground().color() == text);
    CHECK_FALSE(cal.isGridVisible());
    CHECK(cal.verticalHeaderFormat() == QCalendarWidget::NoVerticalHeader);
    CHECK(cal.headerTextFormat().foreground().color() == QColor("#60606b"));
}

TEST_CASE("restyling an existing calendar for dark mode switches its colors") {
    QCalendarWidget cal;
    RoundedPopups::styleCalendar(&cal, false);
    RoundedPopups::styleCalendar(&cal, true);
    const QColor text("#f5f5f7");
    CHECK(cal.weekdayTextFormat(Qt::Monday).foreground().color() == text);
    CHECK(cal.weekdayTextFormat(Qt::Saturday).foreground().color() == text);
    CHECK(cal.weekdayTextFormat(Qt::Sunday).foreground().color() == text);
    CHECK(cal.headerTextFormat().foreground().color() == QColor("#b5b5bf"));
    CHECK_FALSE(cal.isGridVisible());
    CHECK(cal.verticalHeaderFormat() == QCalendarWidget::NoVerticalHeader);
}

TEST_CASE("the calendar day table uses the rounded day delegate") {
    QCalendarWidget cal;
    RoundedPopups::styleCalendar(&cal, false);
    auto *table = cal.findChild<QTableView *>("qt_calendar_calendarview");
    REQUIRE(table != nullptr);
    REQUIRE(table->itemDelegate() != nullptr);
    CHECK(table->itemDelegate()->objectName() == "roundedDayDelegate");
}
