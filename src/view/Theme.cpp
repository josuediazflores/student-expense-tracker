// The app's stylesheet and colors, for light and dark.
#include "BudgetView.h"

#include "BudgetPageStack.h"
#include "BudgetsPage.h"
#include "ChartCarousel.h"
#include "Charts.h"
#include "ExpenseSheet.h"
#include "Theme.h"

void BudgetView::applyAppearance() {
    const QPalette colors = QApplication::palette();
    appearancePalette_ = colors;
    // Drop resolved stylesheet colors before applying a changed system palette.
    setStyleSheet(QString());
    const bool dark = colors.color(QPalette::Window).lightness() < 128;
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    const QColor accent = colors.color(QPalette::Active, QPalette::Accent);
#else
    const QColor accent = colors.color(QPalette::Active, QPalette::Highlight);
#endif
    const QColor canvas = Theme::canvasColor(dark);
    const QColor card = Theme::cardColor(dark);
    const QColor grid(dark ? "#414148" : "#dcdce3");
    const QColor muted(dark ? "#b5b5bf" : "#60606b");
    QPalette windowPalette = colors;
    windowPalette.setColor(QPalette::Window, canvas);
    setPalette(windowPalette);
    weeklyChart_->setColors({accent}, grid, muted);
    homeGraphs_->setColors(accent, grid, muted);
    // The Home graphs and the Spending page pick their colors for light or dark as they fill.
    if (homeRing_) showHome(controller_.screen());
    refreshSpending();
    auto *navigation = static_cast<NavigationTabBar *>(tabs_->tabBar());
    navigation->setCapsuleColors(card, grid);
    navigation->setTabColors(QColor(dark ? "#293a55" : "#e8f0fc"), QColor(dark ? "#95c1ff" : "#1158b3"),
                             muted, QColor(dark ? "#323237" : "#ededf2"));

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
        QLabel#statusBadge {
            border: 1px solid; border-radius: 9px; padding: 1px 8px; font-size: 11pt; font-weight: 600;
        }
        QLabel#statusBadge[status="onTrack"] { color: @statusOnTrack; border-color: @statusOnTrack; }
        QLabel#statusBadge[status="watch"] { color: @statusWatch; border-color: @statusWatch; }
        QLabel#statusBadge[status="over"] { color: @statusOver; border-color: @statusOver; }
        QTabWidget#navigationTabs::pane { background: @canvas; border: none; }
        QTabWidget#navigationTabs::tab-bar { alignment: center; }
        QWidget#periodSegments { background: @fill; border-radius: 10px; }
        QPushButton[periodSegment="true"] {
            min-height: 0; padding: 6px 0; border: 1px solid transparent; border-radius: 8px;
            background: transparent; color: palette(text); font-size: 12pt;
        }
        QPushButton[periodSegment="true"]:checked { background: @card; font-weight: 600; }
        QPushButton[periodSegment="true"]:focus { border-color: @link; }
        QScrollArea#spendingScroll, QWidget#spendingPage,
        QScrollArea#homeScroll, QScrollArea#budgetsScroll, QWidget#homePage, QWidget#budgetsPage,
        QScrollArea#recurringScroll, QWidget#recurringPage,
        QDialog#settingsSheet { background: @canvas; border: none; }
        QScrollArea#homeScroll QScrollBar:vertical, QScrollArea#budgetsScroll QScrollBar:vertical, QScrollArea#recurringScroll QScrollBar:vertical, QScrollArea#spendingScroll QScrollBar:vertical {
            background: @canvas; width: 7px; margin: 2px 0; border: none;
        }
        QScrollArea#homeScroll QScrollBar::handle:vertical, QScrollArea#budgetsScroll QScrollBar::handle:vertical, QScrollArea#recurringScroll QScrollBar::handle:vertical, QScrollArea#spendingScroll QScrollBar::handle:vertical {
            background: @scrollThumb; min-height: 26px; border-radius: 3px;
        }
        QScrollArea#homeScroll QScrollBar::add-line:vertical, QScrollArea#homeScroll QScrollBar::sub-line:vertical,
        QScrollArea#budgetsScroll QScrollBar::add-line:vertical, QScrollArea#recurringScroll QScrollBar::add-line:vertical, QScrollArea#budgetsScroll QScrollBar::sub-line:vertical, QScrollArea#recurringScroll QScrollBar::sub-line:vertical,
        QScrollArea#spendingScroll QScrollBar::add-line:vertical, QScrollArea#spendingScroll QScrollBar::sub-line:vertical {
            height: 0;
        }
        QScrollArea#homeScroll QScrollBar::add-page:vertical, QScrollArea#homeScroll QScrollBar::sub-page:vertical,
        QScrollArea#budgetsScroll QScrollBar::add-page:vertical, QScrollArea#recurringScroll QScrollBar::add-page:vertical, QScrollArea#budgetsScroll QScrollBar::sub-page:vertical, QScrollArea#recurringScroll QScrollBar::sub-page:vertical,
        QScrollArea#spendingScroll QScrollBar::add-page:vertical, QScrollArea#spendingScroll QScrollBar::sub-page:vertical {
            background: @canvas;
        }
        QFrame#categoryGlyph { background: @fill; border: none; border-radius: 10px; }
        QScrollArea#expenseSheetPanel {
            background: @card; border: 1px solid @grid; border-radius: @sheetRadius;
        }
        QWidget#expenseSheetForm { background: @card; }
        QScrollArea#expenseTagsScroll { background: transparent; border: none; }
        QLabel#expenseTagBubble, QLabel#expenseTagPill, QWidget#expenseEditTagContainer {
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
            background: transparent; color: @tagInk; border: none;
            border-radius: 0; padding: 0; min-height: 0;
        }
        QPushButton#removeExpenseEditTag[hovered="true"] {
            background: @tagInk; color: @tagFill; border-radius: 9px;
        }
        QPushButton#budgetCard {
            background: @card; border: 1px solid @grid; border-radius: 15px; padding: 0;
        }
        QPushButton#budgetCard:hover { border-color: @scrollThumb; }
        QPushButton#budgetCard:focus { border: 2px solid @link; }
        QPushButton#budgetCard:pressed { background: @fill; }
        QPushButton#budgetCard QFrame#categoryGlyph { background: transparent; }
        QPushButton#budgetCard QProgressBar { border-radius: 3px; }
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
        QWidget#quickExpenseAmountCard, QWidget#incomeAmountCard { background: @fill; border-radius: 12px; }
        QWidget#incomeSetupForm { background: @card; }
        QLineEdit#monthlyIncome {
            background: @fill; color: palette(text); border: 1px solid @fill;
            border-radius: 6px; padding: 0 3px;
        }
        QLineEdit#monthlyIncome:focus { border-color: @accent; }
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
        QLineEdit#quickExpenseAmount {
            background: @fill; color: palette(text); border: 1px solid @fill;
            border-radius: 6px; padding: 0 3px;
        }
        QLineEdit#quickExpenseAmount:focus { border-color: @accent; }
        QPushButton {
            background: @fill; color: palette(text); border: 1px solid @fill;
            border-radius: 9px; padding: 0 10px;
        }
        QPushButton:hover { border-color: @grid; }
        QPushButton:focus { border: 2px solid @accent; }
        QPushButton:pressed { background: @grid; }
        QPushButton[primary="true"] {
            background: @accent; color: @onAccent; border-color: @accent; font-weight: 600;
        }
        QPushButton[primary="true"]:hover { background: @hover; }
        QPushButton[primary="true"]:pressed { background: @pressed; }
        QPushButton[primary="true"]:focus { border: 2px solid @onAccent; }
        QPushButton:disabled { color: @disabled; background: @fill; border-color: @fill; }
        QPushButton#recentExpensesAction, QPushButton#homeBudgetLink, QPushButton#budgetOverviewBack,
        QPushButton[pageBack="true"], QPushButton#cancelExpense, QPushButton#skipIncomeSetup, QPushButton#monthlyMoneyAction {
            min-height: 28px; color: @link; background: none; border: 1px solid transparent; padding: 0 2px;
        }
        QPushButton#homeBudgetLink { font-size: 13pt; font-weight: 600; text-align: left; }
        QPushButton#recentExpensesAction:hover, QPushButton#homeBudgetLink:hover,
        QPushButton#budgetOverviewBack:hover, QPushButton[pageBack="true"]:hover,
        QPushButton#cancelExpense:hover, QPushButton#skipIncomeSetup:hover, QPushButton#monthlyMoneyAction:hover { text-decoration: underline; }
        QPushButton#recentExpensesAction:focus, QPushButton#homeBudgetLink:focus,
        QPushButton#budgetOverviewBack:focus, QPushButton[pageBack="true"]:focus,
        QPushButton#cancelExpense:focus, QPushButton#skipIncomeSetup:focus, QPushButton#monthlyMoneyAction:focus { border-color: @accent; }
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
    style.replace("@scrollThumb", dark ? "#67676f" : "#aaaab3");
    style.replace("@fill", dark ? "#323237" : "#ededf2");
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
