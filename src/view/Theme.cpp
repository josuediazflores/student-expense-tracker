// The app's stylesheet and colors, for light and dark.
#include "BudgetView.h"

#include "BudgetPageStack.h"
#include "BudgetsPage.h"
#include "ChartCarousel.h"
#include "Charts.h"
#include "DiningPage.h"
#include "ExpenseSheet.h"
#include "Theme.h"

void BudgetView::applyAppearance() {
    const QPalette colors = QApplication::palette();
    appearancePalette_ = colors;
    // Drop resolved stylesheet colors before applying a changed system palette.
    setStyleSheet(QString());
    const bool dark = Theme::isDark(colors);
    const QColor accent = Theme::accentColor(colors);
    const QColor canvas = Theme::canvasColor(dark);
    const QColor card = Theme::cardColor(dark);
    const QColor grid = Theme::gridColor(dark);
    const QColor muted = Theme::mutedColor(dark);
    QPalette windowPalette = colors;
    windowPalette.setColor(QPalette::Window, canvas);
    setPalette(windowPalette);
    weeklyChart_->setColors({accent}, grid, muted);
    homeGraphs_->setColors(accent, grid, muted);
    // The Home graphs and the Spending page pick their colors for light or dark as they fill.
    if (homeRing_) showHome(controller_.screen());
    refreshSpending();
    if (budgetsPage_) budgetsPage_->refresh();
    if (diningPage_) diningPage_->refresh();
    auto *navigation = static_cast<NavigationTabBar *>(tabs_->tabBar());
    navigation->setCapsuleColors(card, grid);
    navigation->setTabColors(QColor(dark ? "#293a55" : "#e8f0fc"), QColor(dark ? "#95c1ff" : "#1158b3"),
                             muted, Theme::fillColor(dark));
    // A calendar keeps the colors it was made with until it is styled again.
    for (auto *edit : findChildren<QDateEdit *>())
        if (QCalendarWidget *calendar = edit->calendarWidget()) RoundedPopups::styleCalendar(calendar, dark);

    QString style = QStringLiteral(R"(
        QPushButton[weekButton="true"] {
            min-height: 0; padding: 0; font-size: 18pt; border: 1px solid transparent;
            background: @fill; color: palette(text); border-radius: 7px;
        }
        QPushButton[weekButton="true"]:disabled { color: @disabled; }
        QPushButton[weekButton="true"]:focus { border-color: @link; }
        QPushButton[weekButton="true"]:pressed { background: @grid; }
        QLabel[muted="true"] { color: @muted; }
        QToolBar#activeTransactionFilters { background: transparent; border: none; spacing: 6px; padding: 0; }
        QToolButton[filterChip="true"] {
            background: @tagFill; color: @tagInk; border: 1px solid @grid;
            border-radius: 11px; padding: 4px 9px; min-height: 18px; font-size: 11pt;
        }
        QToolButton[filterChip="true"]:hover, QToolButton[filterChip="true"]:focus { border-color: @link; }
        QLabel[negative="true"], QLabel[error="true"] { color: @negative; }
        QLabel[warning="true"] { color: @warning; }
        QLabel#statusBadge, QLabel#homeAlertStatus {
            border: 1px solid; border-radius: 9px; padding: 1px 8px; font-size: 11pt; font-weight: 600;
        }
        QLabel#statusBadge[status="onTrack"] { color: @statusOnTrack; border-color: @statusOnTrack; }
        QLabel#statusBadge[status="watch"], QLabel#homeAlertStatus[status="watch"] {
            color: @statusWatch; border-color: @statusWatch;
        }
        QLabel#statusBadge[status="over"], QLabel#homeAlertStatus[status="over"] {
            color: @statusOver; border-color: @statusOver;
        }
        QLabel#homeAlertStatus[status="bill"] { color: @link; border-color: @link; }
        QPushButton[roundButton="true"] {
            background: @fill; color: palette(text); border: 1px solid transparent;
            border-radius: 22px; padding: 0; font-size: 16pt;
        }
        QPushButton[roundButton="true"]:hover { border-color: @grid; }
        QPushButton[roundButton="true"]:pressed { background: @grid; }
        QPushButton[roundButton="true"]:focus { border: 2px solid @accent; }
        QPushButton[roundButton="true"]:disabled { color: @disabled; background: @fill; border-color: transparent; }
        QTabWidget#navigationTabs::pane { background: @canvas; border: none; }
        QTabWidget#navigationTabs::tab-bar { alignment: center; }
        QWidget#periodSegments, QWidget#monthSourceChoices { background: @fill; border-radius: 10px; }
        QPushButton[periodSegment="true"] {
            min-height: 0; padding: 6px 0; border: 1px solid transparent; border-radius: 8px;
            background: transparent; color: palette(text); font-size: 12pt;
        }
        QPushButton[periodSegment="true"]:checked { background: @card; font-weight: 600; }
        QPushButton[periodSegment="true"]:focus { border-color: @link; }
        QPushButton[periodKey="true"] {
            border: 1px solid transparent; border-radius: 6px; background: transparent;
            color: palette(text); text-align: left; padding: 2px 5px; font-size: 12pt;
        }
        QPushButton[periodKey="true"]:checked, QPushButton[periodKey="true"]:hover { background: @fill; }
        QPushButton[periodKey="true"]:focus { border-color: @link; }
        QScrollArea#spendingScroll, QWidget#spendingPage,
        QScrollArea#homeScroll, QScrollArea#budgetsScroll, QWidget#homePage, QWidget#budgetsPage,
        QDialog#settingsSheet { background: @canvas; border: none; }
        QScrollBar:vertical {
            background: transparent; width: 7px; margin: 2px 0; border: none;
        }
        QScrollBar:horizontal {
            background: transparent; height: 7px; margin: 0 2px; border: none;
        }
        QScrollBar::handle:vertical { background: @scrollThumb; min-height: 26px; border-radius: 3px; }
        QScrollBar::handle:horizontal { background: @scrollThumb; min-width: 26px; border-radius: 3px; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; background: none; }
        QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
        QFrame#categoryGlyph { background: @fill; border: none; border-radius: 10px; }
        QScrollArea#expenseSheetPanel {
            background: @card; border: 1px solid @grid; border-radius: @sheetRadius;
        }
        QWidget#expenseSheetForm { background: @card; }
        QScrollArea#expenseTagsScroll { background: transparent; border: none; }
        QLabel#expenseTagBubble, QLabel#expenseTagPill, QLabel#homeUpcomingSubscriptionTag,
        QWidget#expenseEditTagContainer {
            background: @tagFill; color: @tagInk; border: 1px solid transparent;
            border-radius: 10px; padding: 0 5px; min-height: 0;
        }
        QWidget#expenseEditTagContainer[tagHovered="true"] { border-color: @tagInk; }
        QPushButton#expenseTagOverflow {
            background: @tint; color: @link; border: 1px solid @link;
            border-radius: 10px; padding: 0 8px; min-height: 0; font-weight: 600;
        }
        QPushButton#expenseTagOverflow:hover { background: @link; color: @onAccent; }
        QPushButton#expenseTagOverflow:focus { border-width: 2px; }
        QPushButton#expenseEditTagPill, QPushButton#removeExpenseEditTag {
            background: transparent; color: @tagInk; border: none; padding: 0; min-height: 0;
        }
        QPushButton#removeExpenseEditTag[hovered="true"] {
            background: @tagInk; color: @tagFill; border-radius: 9px;
        }
        QPushButton#newBudgetAction {
            color: @link; background: transparent; border: 1px solid transparent;
            font-weight: 600; padding: 0 6px;
        }
        QPushButton#newBudgetAction:hover { text-decoration: underline; }
        QPushButton#newBudgetAction:focus { border-color: @link; }
        QWidget[pageCard="true"] { background: @card; border-radius: 16px; }
        QWidget#balanceCard, QWidget#budgetOverviewSummary { background: @hero; border-radius: 18px; }
        QWidget#balanceCard QLabel, QWidget#budgetOverviewSummary QLabel { color: #ffffff; }
        QWidget#balanceCard QLabel[muted="true"] { color: #cbd6e8; }
        QWidget#balanceCard QLabel[negative="true"], QWidget#budgetOverviewSummary QLabel[negative="true"] {
            color: #ffa8a3;
        }
        QWidget#quickExpenseAmountCard, QWidget#monthlyMoneyCard {
            background: @fill; border-radius: 12px;
        }
        QLineEdit#monthlyMoney {
            background: @fill; color: palette(text); border: 1px solid @fill;
            border-radius: 6px; padding: 0 3px;
        }
        QLineEdit#monthlyMoney:focus { border-color: @accent; }
        QLineEdit {
            background: @fill; color: palette(text);
            border: 1px solid @fill; border-radius: 9px; padding: 0 10px;
        }
        QLineEdit:focus { border-color: @accent; }
        QAbstractSpinBox QLineEdit, QAbstractSpinBox QLineEdit:focus,
        QComboBox QLineEdit, QComboBox QLineEdit:focus {
            background: transparent; border: none; padding: 0;
        }
        QPlainTextEdit {
            background: @fill; color: palette(text);
            border: 1px solid @fill; border-radius: 12px; padding: 6px 8px;
        }
        QPlainTextEdit:focus { border-color: @accent; }
        QLineEdit[formField="true"] {
            background: @fill; color: palette(text);
            border: 1px solid @fill; border-radius: 9px; padding: 0 10px;
        }
        QLineEdit[formField="true"]:focus { border-color: @accent; }
        QPushButton#removeBill { color: @muted; background: transparent; border-radius: 22px; }
        QPushButton#removeBill:hover { background: @fill; }
        QWidget[recentExpenseRow="true"] { border-bottom: 1px solid @grid; }
        QProgressBar#homeSpendingProgress { background: @fill; border: none; border-radius: 2px; }
        QProgressBar#homeSpendingProgress::chunk { background: @accent; border-radius: 2px; }
        QProgressBar#homeSpendingProgress[negative="true"]::chunk { background: @negative; }
        QProgressBar#homeSpendingProgress[warning="true"]::chunk { background: @warning; }
        QTabBar#mainNavigation::tab { border: none; background: transparent; }
        QToolButton#settingsGear {
            background: @card; color: palette(text); padding: 0; font-size: 23px;
            border: 1px solid @grid; border-radius: 22px;
        }
        QToolButton#settingsGear:hover { background: @fill; }
        QToolButton#settingsGear:focus { border: 2px solid @accent; }
        QToolButton#settingsGear:pressed { background: @grid; }
        QToolButton#quickExpenseButton {
            font-size: 26px; font-weight: 500; padding: 0;
            background: @accent; color: @onAccent; border: 2px solid @accent; border-radius: 22px;
        }
        QToolButton#quickExpenseButton:hover { background: @hover; }
        QToolButton#quickExpenseButton:focus { border-color: @onAccent; }
        QToolButton#quickExpenseButton:pressed { background: @pressed; }
        QLineEdit[amountField="true"], QComboBox, QDateEdit {
            background: @fill; color: palette(text);
            border: 1px solid @fill; border-radius: 9px; padding: 0 10px;
        }
        QComboBox, QDateEdit { padding-right: 25px; }
        QComboBox::drop-down, QDateEdit::drop-down {
            subcontrol-origin: padding; subcontrol-position: top right; width: 25px; border: none;
        }
        QComboBox::down-arrow, QDateEdit::down-arrow {
            image: url(:/ui/chevron-down.png); width: 12px; height: 12px;
        }
        QLineEdit[amountField="true"]:focus, QComboBox:focus, QDateEdit:focus { border-color: @accent; }
        QComboBox { combobox-popup: 0; }
        QComboBoxPrivateContainer { background: transparent; border: none; }
        QComboBox QAbstractItemView {
            background: @card; color: palette(text); border: 1px solid @grid; border-radius: 12px;
            padding: 4px; outline: 0; selection-background-color: @tint; selection-color: palette(text);
        }
        QComboBox QAbstractItemView::item {
            min-height: 34px; border-radius: 8px; padding: 0 10px; color: palette(text);
        }
        QComboBox QAbstractItemView::item:hover, QComboBox QAbstractItemView::item:selected {
            background: @tint; color: palette(text);
        }
        QMenu {
            background: @card; color: palette(text); border: 1px solid @grid; border-radius: 12px;
            padding: 6px;
        }
        QMenu::item { padding: 8px 14px 8px 28px; border-radius: 8px; background: transparent; }
        QMenu::item:selected { background: @tint; color: palette(text); }
        QMenu::item:disabled { color: @disabled; }
        QMenu::indicator { width: 14px; height: 14px; left: 8px; }
        QMenu::separator { height: 1px; background: @grid; margin: 4px 8px; }
        QCalendarWidget { background: @card; border: 1px solid @grid; border-radius: 12px; }
        QCalendarWidget QWidget#qt_calendar_navigationbar { background: @card; border: none; }
        QCalendarWidget QToolButton {
            background: transparent; color: palette(text); border: 1px solid transparent;
            border-radius: 8px; padding: 4px 8px; font-weight: 600;
        }
        QCalendarWidget QToolButton:hover { background: @fill; }
        QCalendarWidget QToolButton:focus { border-color: @accent; }
        QCalendarWidget QToolButton#qt_calendar_prevmonth, QCalendarWidget QToolButton#qt_calendar_nextmonth {
            color: @link; font-size: 20px; padding: 0 10px;
        }
        QCalendarWidget QToolButton::menu-indicator { image: none; width: 0; }
        QCalendarWidget QSpinBox {
            background: @fill; color: palette(text); border: 1px solid @fill; border-radius: 8px;
            padding: 0 6px; selection-background-color: @accent; selection-color: @onAccent;
        }
        QCalendarWidget QSpinBox:focus { border-color: @accent; }
        QCalendarWidget QSpinBox::up-button, QCalendarWidget QSpinBox::down-button { width: 0; border: none; }
        QCalendarWidget QAbstractItemView {
            background: @card; color: palette(text); border: none; outline: 0;
            selection-background-color: transparent; selection-color: palette(text);
        }
        QToolTip {
            background: @card; color: @text; border: 1px solid @grid; border-radius: 8px;
            padding: 4px 8px;
        }
        QLineEdit#quickExpenseAmount {
            background: @fill; color: palette(text); border: 1px solid @fill;
            border-radius: 6px; padding: 0 3px;
        }
        QLineEdit#quickExpenseAmount:focus { border-color: @accent; }
        QPushButton {
            background: @fill; color: palette(text); border: 1px solid @fill;
            border-radius: 9px; padding: 0 10px;
        }
        QPushButton#transactionFiltersButton, QPushButton#transactionRulesButton,
        QPushButton#transactionImportButton { padding: 0 4px; }
        QPushButton:hover { border-color: @grid; }
        QPushButton:focus { border: 2px solid @accent; }
        QPushButton:pressed { background: @grid; }
        QPushButton[choicePill="true"] {
            background: transparent; color: palette(text); border: 1px solid @grid;
            border-radius: 22px; padding: 0 8px; font-size: 11pt;
        }
        QPushButton[choicePill="true"]:hover { border-color: @accent; }
        QPushButton[choicePill="true"]:checked {
            background: @tint; color: @link; border-color: @accent; font-weight: 600;
        }
        QPushButton[choicePill="true"]:focus { border: 2px solid @accent; }
        QPushButton[primary="true"] {
            background: @accent; color: @onAccent; border-color: @accent; font-weight: 600;
        }
        QPushButton[primary="true"]:hover { background: @hover; }
        QPushButton[primary="true"]:pressed { background: @pressed; }
        QPushButton[primary="true"]:focus { border: 2px solid @onAccent; }
        QPushButton:disabled { color: @disabled; background: @fill; border-color: @fill; }
        QPushButton#budgetOverviewBack,
        QPushButton[pageBack="true"], QPushButton#cancelExpense {
            min-height: 28px; color: @link; background: none; border: 1px solid transparent; padding: 0 2px;
        }
        QPushButton#budgetOverviewBack:hover, QPushButton[pageBack="true"]:hover,
        QPushButton#cancelExpense:hover { text-decoration: underline; }
        QPushButton#budgetOverviewBack:focus, QPushButton[pageBack="true"]:focus,
        QPushButton#cancelExpense:focus { border-color: @accent; }
        QFrame#settingsDivider { background: @grid; border: none; }
        QPushButton#exportCsvAction, QPushButton#deleteDataAction {
            background: @card; text-align: left; padding: 0 15px; border-radius: 12px;
        }
        QPushButton#exportCsvAction { color: @link; }
        QPushButton#deleteDataAction, QPushButton[destructive="true"]:enabled { color: @negative; }
        QPushButton#exportCsvAction:pressed, QPushButton#deleteDataAction:pressed { background: @fill; }
        QTableWidget {
            border: 1px solid @grid; border-radius: 10px; background: @card;
            selection-background-color: @tint; selection-color: palette(text);
        }
        QTableWidget::item { padding: 5px 6px; border: none; border-bottom: 1px solid @grid; }
        QHeaderView::section {
            background: @card; color: @muted;
            border: none; border-bottom: 1px solid @grid; padding: 7px 6px;
        }
    )");
    style.replace("@tagFill", dark ? "#2d3948" : "#eaf0f6");
    style.replace("@tagInk", dark ? "#c0d1e2" : "#425b72");
    style.replace("@muted", muted.name());
    style.replace("@card", card.name());
    style.replace("@canvas", canvas.name());
    style.replace("@grid", grid.name());
    style.replace("@scrollThumb", Theme::scrollThumbColor(dark).name());
    style.replace("@text", Theme::textColor(dark).name());
    style.replace("@fill", Theme::fillColor(dark).name());
    style.replace("@hero", dark ? "#212e45" : "#192a46");
    style.replace("@negative", negativeColor().name());
    style.replace("@warning", warningColor().name());
    style.replace("@statusOnTrack", Theme::statusColor(Theme::Status::OnTrack, dark).name());
    style.replace("@statusWatch", Theme::statusColor(Theme::Status::Watch, dark).name());
    style.replace("@statusOver", Theme::statusColor(Theme::Status::Over, dark).name());
    style.replace("@accent", accent.name());
    style.replace("@onAccent", textOnAccent(accent));
    style.replace("@hover", accent.lighter(105).name());
    style.replace("@pressed", accent.darker(112).name());
    style.replace("@link", dark ? "#95c1ff" : "#1158b3");
    style.replace("@tint", dark ? "#293a55" : "#e8f0fc");
    style.replace("@disabled", dark ? "#a0a0aa" : "#747480");
    style.replace("@sheetRadius", QString::number(kSheetRadius) + "px");
    setStyleSheet(style);
}
