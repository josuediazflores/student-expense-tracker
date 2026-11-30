#include "BudgetView.h"

#include "GlassSheet.h"

#include <QAccessible>

#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QComboBox>
#include <QDateEdit>
#include <QEvent>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QStackedWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>
#include <memory>
#include <utility>

namespace {
const QString kDateFormat = QStringLiteral("MMM d, yyyy");
constexpr int kExpenseHistoryRowHeight = 48;
constexpr int kVisibleExpenseHistoryRows = 6;
// Budgets table columns hidden in a compact window.
constexpr int kPeriodColumn = 4;
constexpr int kPlannedPerDayColumn = 5;
// Below this content width the pages stack into one column.
constexpr int kCompactWidth = 660;
// Desktop view's left sidebar; mobile view swaps it for a bottom bar.
constexpr int kSideNavWidth = 200;
// Mobile view: an iPhone 14-sized window, with slimmer outer margins like a phone app.
constexpr int kMobileWidth = 390;
constexpr int kMobileHeight = 844;
constexpr int kDesktopMargin = 20;
constexpr int kMobileMargin = 8;
// Buttons and fields are this tall; buttons are capsules, so their radius is half of it.
// Mobile view uses a 44px touch target (brief B2).
constexpr int kDesktopControlHeight = 32;
constexpr int kMobileControlHeight = 44;

// Where the chosen view is remembered: the app's preferences, apart from the budget data.
QSettings viewSettings() {
    return QSettings(QStringLiteral("SCU Student Budget"), QStringLiteral("SCU Student Budget"));
}
const QString kMobileViewKey = QStringLiteral("view/mobile");

class ExpenseHistoryDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override {
        QStyleOptionViewItem cell(option);
        initStyleOption(&cell, index);
        const QString category = std::exchange(cell.text, QString());
        const QStyle *style = cell.widget ? cell.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &cell, painter, cell.widget);

        QFont categoryFont = cell.font;
        categoryFont.setWeight(QFont::DemiBold);
        QFont dateFont = cell.font;
        dateFont.setPointSizeF(13);
        const QFontMetrics categoryMetrics(categoryFont);
        const QFontMetrics dateMetrics(dateFont);
        const auto bounds = cell.rect.adjusted(6, 0, -6, 0);
        const int top = bounds.top() + (bounds.height() - categoryMetrics.height() - dateMetrics.height()) / 2;
        const QRect categoryLine(bounds.left(), top, bounds.width(), categoryMetrics.height());
        const QRect dateLine(bounds.left(), top + categoryMetrics.height(), bounds.width(), dateMetrics.height());

        painter->save();
        painter->setClipRect(cell.rect, Qt::IntersectClip);
        painter->setFont(categoryFont);
        painter->setPen(cell.palette.color(QPalette::Text));
        painter->drawText(categoryLine, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                          categoryMetrics.elidedText(category, Qt::ElideRight, bounds.width()));
        painter->setFont(dateFont);
        painter->setPen(cell.palette.color(QPalette::PlaceholderText));
        painter->drawText(dateLine, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                          dateMetrics.elidedText(index.data(Qt::UserRole).toString(), Qt::ElideRight, bounds.width()));
        painter->restore();
    }
};

struct NavItem {
    const char *label;
    const char *tip;
};
// In BudgetView::Page order.
constexpr NavItem kNavItems[] = {
    {"Dashboard", "Your balance, active budgets, and recent activity"},
    {"Recurring", "Monthly income and fixed bills"},
    {"Spending", "Budgets and what each one has spent"},
    {"Transactions", "Log an expense and see every expense, newest first"},
};

// Simple line icons, drawn so they follow the system's light or dark colors.
QPixmap navIconPixmap(int page, const QColor &color) {
    constexpr qreal ratio = 2.0;
    QPixmap pixmap(QSize(22, 22) * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    QPen pen(color, 1.7);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    switch (page) {
    case 0:  // Dashboard: a grid of tiles
        painter.drawRoundedRect(QRectF(3, 3, 7, 9), 1.5, 1.5);
        painter.drawRoundedRect(QRectF(12, 3, 7, 5), 1.5, 1.5);
        painter.drawRoundedRect(QRectF(3, 14, 7, 5), 1.5, 1.5);
        painter.drawRoundedRect(QRectF(12, 10, 7, 9), 1.5, 1.5);
        break;
    case 1:  // Recurring: a calendar with a repeat arrow
        painter.drawRoundedRect(QRectF(3, 5, 16, 14), 2, 2);
        painter.drawLine(QPointF(3, 9.5), QPointF(19, 9.5));
        painter.drawLine(QPointF(7.5, 3), QPointF(7.5, 6.5));
        painter.drawLine(QPointF(14.5, 3), QPointF(14.5, 6.5));
        painter.drawArc(QRectF(8, 11.5, 6, 6), 90 * 16, 270 * 16);
        painter.drawLine(QPointF(11, 11.5), QPointF(12.6, 10.6));
        painter.drawLine(QPointF(11, 11.5), QPointF(12.6, 12.6));
        break;
    case 2:  // Spending: a pie chart with one slice filled
        painter.drawEllipse(QRectF(3, 3, 16, 16));
        painter.setBrush(color);
        painter.drawPie(QRectF(3, 3, 16, 16), 90 * 16, -100 * 16);
        break;
    default:  // Transactions: a list
        for (qreal y : {6.0, 11.0, 16.0}) {
            painter.drawPoint(QPointF(4.5, y));
            painter.drawLine(QPointF(8, y), QPointF(19, y));
        }
        break;
    }
    return pixmap;
}

QString textOnAccent(const QColor &accent) {
    const auto linear = [](qreal channel) {
        return channel <= 0.04045 ? channel / 12.92
                                  : std::pow((channel + 0.055) / 1.055, 2.4);
    };
    const qreal luminance = 0.2126 * linear(accent.redF()) +
                            0.7152 * linear(accent.greenF()) +
                            0.0722 * linear(accent.blueF());
    // Choose the stronger contrast for the user's accent, including pale colors.
    return luminance > 0.179 ? QStringLiteral("#000000") : QStringLiteral("#ffffff");
}

// Joins the parts of each "Nov 29, 2026" date with non-breaking spaces, so a wrapped
// sentence never splits a date across lines (design review A6). Display only: the
// controller's message text is unchanged.
QString keepDatesTogether(QString text) {
    static const QRegularExpression date(QStringLiteral("\\b([A-Z][a-z]{2}) (\\d{1,2}), (\\d{4})\\b"));
    return text.replace(date, QStringLiteral("\\1\u00a0\\2,\u00a0\\3"));
}

// Marks a button or field so setMobileView can give it the touch-target height.
template <typename Widget>
Widget *asControl(Widget *widget) {
    widget->setProperty("control", true);
    widget->setFixedHeight(kDesktopControlHeight);
    return widget;
}

QLabel *makeLabel(const QString &text, int size, bool bold = false, bool muted = false) {
    auto *label = new QLabel(text);
    QFont font = label->font();
    font.setPointSize(size);
    // Apple's headings use semibold, not bold (brief B7).
    font.setWeight(bold ? QFont::DemiBold : QFont::Normal);
    label->setFont(font);
    label->setProperty("muted", muted);
    return label;
}

QProgressBar *makeSpendingProgress(const QString &accessibleName, int height) {
    auto *progress = new QProgressBar;
    progress->setObjectName(QStringLiteral("homeSpendingProgress"));
    progress->setAccessibleName(accessibleName);
    progress->setTextVisible(false);
    progress->setFixedHeight(height);
    // The radius must stay at half the height, or Qt draws square ends.
    progress->setProperty("slim", height < 6);
    progress->setValue(0);
    return progress;
}

QFormLayout *makeForm() {
    auto *form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(8);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    return form;
}

void addField(QFormLayout *form, const QString &text, QWidget *field) {
    auto *label = new QLabel(text);
    label->setFixedWidth(76);
    label->setBuddy(field);
    asControl(field);
    field->setAccessibleName(text);
    form->addRow(label, field);
}

QPushButton *makeButton(const QString &text, bool primary = false) {
    auto *button = asControl(new QPushButton(text));
    button->setProperty("primary", primary);
    return button;
}

QDateEdit *makeDateEdit(const QDate &date) {
    auto *edit = new QDateEdit(date);
    edit->setCalendarPopup(true);
    edit->setDisplayFormat(kDateFormat);
    return edit;
}

// One category list for both pickers, so a budget and an expense always offer the same names.
QComboBox *makeCategoryPicker() {
    auto *picker = new QComboBox;
    picker->addItems({QStringLiteral("Meal plan"), QStringLiteral("Groceries"),
                      QStringLiteral("Dining out"), QStringLiteral("Transport"),
                      QStringLiteral("School supplies"), QStringLiteral("Other")});
    // Don't reserve the longest name's width, so two pickers fit side by side at 390px with
    // the 13pt type; a long name is cut off in the closed box but shown in full in the list.
    picker->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    picker->setMinimumContentsLength(6);
    return picker;
}

QTableWidget *makeTable(const QStringList &headers) {
    auto *table = new QTableWidget(0, headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->horizontalHeader()->setMinimumSectionSize(100);
    table->horizontalHeader()->setHighlightSections(false);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(34);
    table->setShowGrid(false);
    table->setMinimumHeight(108);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    return table;
}

// The hint lives in the empty viewport, so it stays centered when the window resizes.
QWidget *makeEmptyState(QTableWidget *table, const QString &title, const QString &hint) {
    auto *empty = new QWidget(table->viewport());
    empty->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *content = new QVBoxLayout(empty);
    content->setSpacing(4);
    content->setAlignment(Qt::AlignCenter);
    auto *titleLabel = makeLabel(title, 13, true);
    auto *hintLabel = makeLabel(hint, 13, false, true);
    titleLabel->setAlignment(Qt::AlignCenter);
    hintLabel->setAlignment(Qt::AlignCenter);
    content->addWidget(titleLabel);
    content->addWidget(hintLabel);
    auto *viewportLayout = new QVBoxLayout(table->viewport());
    viewportLayout->setContentsMargins(0, 0, 0, 0);
    viewportLayout->addWidget(empty);
    return empty;
}

// The highlighted row, or -1. currentRow() can be set by keyboard focus or a Ctrl+click
// deselect with nothing highlighted, so a destructive action must use the selection instead.
int selectedRow(const QTableWidget *table) {
    const QModelIndexList rows = table->selectionModel()->selectedRows();
    return rows.isEmpty() ? -1 : rows.first().row();
}

void fillRow(QTableWidget *table, int row, const QStringList &values) {
    for (int col = 0; col < values.size(); ++col) {
        auto *item = new QTableWidgetItem(values.at(col));
        item->setTextAlignment(Qt::Alignment(table->horizontalHeaderItem(col)->textAlignment()));
        table->setItem(row, col, item);
    }
}

void alignColumns(QTableWidget *table, const QList<int> &moneyColumns) {
    for (int col = 0; col < table->columnCount(); ++col) {
        const auto alignment = moneyColumns.contains(col) ? Qt::AlignRight : Qt::AlignLeft;
        table->horizontalHeaderItem(col)->setTextAlignment(alignment | Qt::AlignVCenter);
    }
}

// The stylesheet's negative color, for table cells that a stylesheet property cannot reach.
QColor negativeColor() {
    const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
    return QColor(dark ? QStringLiteral("#ff8a80") : QStringLiteral("#b3261e"));
}

// The stylesheet's near-limit color, for the same reason.
QColor warningColor() {
    const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
    return QColor(dark ? QStringLiteral("#ffb74d") : QStringLiteral("#8a5300"));
}


QVBoxLayout *makePageLayout(QWidget *page) {
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    return layout;
}
}  // namespace

BudgetView::BudgetView(BudgetController &controller, QWidget *parent)
    : QWidget(parent), controller_(controller) {
    setWindowTitle(QStringLiteral("SCU Student Budget"));
    resize(kSideNavWidth + 840, 720);
    QFont bodyFont = font();
    bodyFont.setPointSize(13);
    // Equal-width digits keep money amounts lined up (brief A13).
    bodyFont.setFeature(QFont::Tag("tnum"), 1);
    setFont(bodyFont);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    // On macOS this is the system menu bar; elsewhere the layout puts it above the pages.
    root->setMenuBar(makeMenuBar());

    auto *body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    sideNav_ = makeNavigation(false, sideButtons_);
    body->addWidget(sideNav_);

    auto *content = new QWidget;
    content->setObjectName(QStringLiteral("content"));
    contentLayout_ = new QVBoxLayout(content);
    contentLayout_->setContentsMargins(kDesktopMargin, 18, kDesktopMargin, 18);
    contentLayout_->setSpacing(10);
    pageTitle_ = makeLabel(QString(), 20, true);
    pageTitle_->setContentsMargins(16, 0, 16, 0);
    pageTitle_->setAccessibleDescription(QStringLiteral("Current page"));
    contentLayout_->addWidget(pageTitle_);

    pages_ = new QStackedWidget;
    pages_->setObjectName(QStringLiteral("pages"));
    pages_->setAccessibleName(QStringLiteral("Pages"));
    pages_->insertWidget(Dashboard, makeHomePage());
    pages_->insertWidget(Recurring, makeRecurringPage());
    pages_->insertWidget(Spending, makeBudgetsPage());
    pages_->insertWidget(Transactions, makeExpensesPage());
    contentLayout_->addWidget(pages_, 1);

    connect(recentExpensesAction_, &QPushButton::clicked, this, [this] {
        showPage(Transactions);
        if (expensesTable_->rowCount() > 0) expensesTable_->setFocus();
        else expenseAmount_->setFocus();
    });
    connect(addBudgetAction_, &QPushButton::clicked, this, [this] {
        showPage(Spending);
        budgetAmount_->setFocus();
    });
    connect(pages_, &QStackedWidget::currentChanged, this, [this](int page) {
        if (page == Dashboard) showHome(controller_.screen());
    });

    feedback_ = new QLabel;
    feedback_->setAccessibleDescription(QStringLiteral("Status"));
    feedback_->setWordWrap(true);
    feedback_->setContentsMargins(16, 0, 16, 0);
    feedback_->hide();
    contentLayout_->addWidget(feedback_);
    body->addWidget(content, 1);
    root->addLayout(body, 1);

    bottomNav_ = makeNavigation(true, bottomButtons_);
    bottomNav_->hide();
    root->addWidget(bottomNav_);
    for (QButtonGroup *group : {sideButtons_, bottomButtons_}) {
        connect(group, &QButtonGroup::idClicked, this, [this](int page) {
            showPage(Page(page));
            if (page == Transactions) expenseAmount_->setFocus();
        });
    }

    showPage(Dashboard);
    applyAppearance();
    setMobileView(viewSettings().value(kMobileViewKey, false).toBool());
}

QWidget *BudgetView::makeNavigation(bool bottomBar, QButtonGroup *&buttons) {
    auto *nav = new QWidget;
    nav->setObjectName(bottomBar ? QStringLiteral("bottomNav") : QStringLiteral("sideNav"));
    nav->setAccessibleName(QStringLiteral("Main navigation"));
    buttons = new QButtonGroup(nav);
    buttons->setExclusive(true);

    QBoxLayout *layout = nullptr;
    if (bottomBar) {
        layout = new QHBoxLayout(nav);
        layout->setContentsMargins(0, 0, 0, 4);
        layout->setSpacing(0);
    } else {
        nav->setFixedWidth(kSideNavWidth);
        layout = new QVBoxLayout(nav);
        layout->setContentsMargins(12, 18, 12, 18);
        layout->setSpacing(2);
        auto *brand = new QHBoxLayout;
        brand->setContentsMargins(6, 0, 0, 14);
        brand->setSpacing(8);
        auto *logo = new QLabel;
        logo->setPixmap(QPixmap(QStringLiteral(":/ui/student-mascot.png")));
        logo->setScaledContents(true);
        logo->setFixedSize(28, 28);
        brand->addWidget(logo);
        auto *name = makeLabel(QStringLiteral("Student Budget"), 15, true);
        brand->addWidget(name, 1);
        layout->addLayout(brand);
    }

    for (int page = 0; page < PageCount; ++page) {
        const QString label = QString::fromLatin1(kNavItems[page].label);
        QAbstractButton *button = nullptr;
        if (bottomBar) {
            auto *tool = new QToolButton;
            tool->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
            tool->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            tool->setFixedHeight(62);
            button = tool;
        } else {
            auto *push = new QPushButton;
            push->setFixedHeight(40);
            button = push;
        }
        button->setText(label);
        button->setIconSize(QSize(22, 22));
        button->setCheckable(true);
        button->setProperty("navButton", true);
        button->setToolTip(QString::fromLatin1(kNavItems[page].tip));
        button->setAccessibleName(label);
        buttons->addButton(button, page);
        layout->addWidget(button);
    }
    if (!bottomBar) layout->addStretch(1);
    return nav;
}

void BudgetView::showPage(Page page) {
    for (QButtonGroup *group : {sideButtons_, bottomButtons_})
        if (group) group->button(page)->setChecked(true);
    pageTitle_->setText(QString::fromLatin1(kNavItems[page].label));
    pages_->setCurrentIndex(page);
}

void BudgetView::applyNavigationIcons() {
    const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
    // The stylesheet's muted and link colors, so each icon matches its label.
    const QColor normal(dark ? QStringLiteral("#afb3ba") : QStringLiteral("#5b6169"));
    const QColor selected(dark ? QStringLiteral("#92baff") : QStringLiteral("#1758b5"));
    for (int page = 0; page < PageCount; ++page) {
        QIcon icon;
        icon.addPixmap(navIconPixmap(page, normal), QIcon::Normal, QIcon::Off);
        icon.addPixmap(navIconPixmap(page, selected), QIcon::Normal, QIcon::On);
        for (QButtonGroup *group : {sideButtons_, bottomButtons_})
            group->button(page)->setIcon(icon);
    }
}

QMenuBar *BudgetView::makeMenuBar() {
    auto *menuBar = new QMenuBar(this);
    QMenu *viewMenu = menuBar->addMenu(QStringLiteral("View"));
    auto *choices = new QActionGroup(this);
    desktopViewAction_ = viewMenu->addAction(QStringLiteral("Desktop view"));
    desktopViewAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_1));
    mobileViewAction_ = viewMenu->addAction(QStringLiteral("Mobile view"));
    mobileViewAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_2));
    mobileViewAction_->setToolTip(QStringLiteral("Preview the app at a phone's width."));
    for (QAction *action : {desktopViewAction_, mobileViewAction_}) {
        action->setCheckable(true);
        choices->addAction(action);
    }
    desktopViewAction_->setChecked(true);
    connect(desktopViewAction_, &QAction::triggered, this, [this] { setMobileView(false); });
    connect(mobileViewAction_, &QAction::triggered, this, [this] { setMobileView(true); });
    return menuBar;
}

void BudgetView::setMobileView(bool mobile) {
    (mobile ? mobileViewAction_ : desktopViewAction_)->setChecked(true);
    viewSettings().setValue(kMobileViewKey, mobile);
    if (mobile == mobileView_) return;
    mobileView_ = mobile;
    applyControlHeight();
    applyAppearance();

    const int margin = mobile ? kMobileMargin : kDesktopMargin;
    contentLayout_->setContentsMargins(margin, mobile ? 12 : 18, margin, mobile ? 8 : 18);
    sideNav_->setVisible(!mobile);
    bottomNav_->setVisible(mobile);
    if (mobile) {
        desktopSize_ = size();
        // Stack first: the side-by-side layout needs more than a phone's width, and the window
        // cannot shrink below the minimum of the layout it has at that moment.
        applyCompactLayout(true);
        layout()->activate();
        // Only a maximum: the layout keeps setting the minimum, so content is never cut off,
        // and leaving mobile view has nothing to undo but this cap.
        setMaximumWidth(kMobileWidth);
        // A phone's height, unless the screen is shorter; the height can still be dragged.
        const QScreen *display = screen();
        const int available = display ? display->availableGeometry().height() - 40 : kMobileHeight;
        resize(kMobileWidth, qMin(kMobileHeight, available));
    } else {
        setMaximumWidth(QWIDGETSIZE_MAX);
        resize(desktopSize_.isValid() ? desktopSize_ : QSize(kSideNavWidth + 840, 720));
        applyCompactLayout(width() - kSideNavWidth < kCompactWidth);
    }
}

int BudgetView::controlHeight() const {
    return mobileView_ ? kMobileControlHeight : kDesktopControlHeight;
}

void BudgetView::applyControlHeight(QWidget *root) {
    for (QWidget *widget : (root ? root : this)->findChildren<QWidget *>()) {
        if (widget->property("control").toBool()) widget->setFixedHeight(controlHeight());
    }
}

QWidget *BudgetView::makeHomePage() {
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("homeScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("homePage"));
    auto *layout = makePageLayout(page);

    auto *balanceCard = new QWidget;
    balanceCard->setObjectName(QStringLiteral("balanceCard"));
    homeSummary_ = new QHBoxLayout(balanceCard);
    homeSummary_->setContentsMargins(20, 16, 20, 16);
    homeSummary_->setSpacing(12);

    auto *balance = new QVBoxLayout;
    balance->setSpacing(3);
    balance->addWidget(makeLabel(QStringLiteral("Remaining budget"), 13, true));
    remaining_ = makeLabel(QStringLiteral("$0.00"), 34, true);
    remaining_->setAccessibleDescription(QStringLiteral("Remaining budget"));
    balance->addWidget(remaining_);
    dailyAllowance_ = makeLabel(QString(), 13, false, true);
    dailyAllowance_->setTextFormat(Qt::PlainText);
    balance->addWidget(dailyAllowance_);
    homeSummary_->addLayout(balance, 1);

    auto *spending = new QVBoxLayout;
    spending->setSpacing(7);
    spending->addStretch();
    auto *totals = new QHBoxLayout;
    totalSpending_ = makeLabel(QString(), 13, true);
    totalBudget_ = makeLabel(QString(), 13, true);
    totals->addWidget(totalSpending_);
    totals->addStretch();
    totals->addWidget(totalBudget_);
    spending->addLayout(totals);
    spendingProgress_ = makeSpendingProgress(QStringLiteral("Overall budget used"), 6);
    spending->addWidget(spendingProgress_);
    spending->addSpacing(5);
    homeSummary_->addLayout(spending, 1);
    layout->addWidget(balanceCard);

    auto *incomePanel = new QWidget;
    incomePanel->setProperty("pageCard", true);
    auto *income = new QVBoxLayout(incomePanel);
    income->setContentsMargins(15, 12, 15, 12);
    income->setSpacing(4);
    auto *incomeHeading = new QHBoxLayout;
    incomeHeading->addWidget(makeLabel(QStringLiteral("Monthly money"), 15, true));
    incomeHeading->addStretch();
    incomePlanAction_ = new QPushButton;
    incomePlanAction_->setObjectName(QStringLiteral("incomePlanAction"));
    incomePlanAction_->setFlat(true);
    connect(incomePlanAction_, &QPushButton::clicked, this, [this] { showIncomeSetup(false); });
    incomeHeading->addWidget(incomePlanAction_);
    income->addLayout(incomeHeading);
    incomePlanSummary_ = makeLabel(QString(), 13, false, true);
    incomePlanSummary_->setTextFormat(Qt::PlainText);
    incomePlanSummary_->setWordWrap(true);
    income->addWidget(incomePlanSummary_);
    leftAfterBills_ = makeLabel(QString(), 15, true);
    leftAfterBills_->setTextFormat(Qt::PlainText);
    leftAfterBills_->setAccessibleDescription(QStringLiteral("Left after bills each month"));
    income->addWidget(leftAfterBills_);
    layout->addWidget(incomePanel);

    homeColumns_ = new QHBoxLayout;
    homeColumns_->setSpacing(12);
    auto *budgetPanel = new QWidget;
    budgetPanel->setProperty("pageCard", true);
    auto *budgets = new QVBoxLayout(budgetPanel);
    budgets->setContentsMargins(15, 12, 15, 12);
    budgets->setSpacing(6);
    budgets->addWidget(makeLabel(QStringLiteral("Active budgets"), 15, true));
    activeBudgetRows_ = new QVBoxLayout;
    activeBudgetRows_->setSpacing(0);
    budgets->addLayout(activeBudgetRows_);

    activeBudgetsEmpty_ = new QWidget;
    auto *empty = new QHBoxLayout(activeBudgetsEmpty_);
    empty->setContentsMargins(0, 5, 0, 4);
    empty->setSpacing(10);
    homeMascot_ = new QLabel;
    homeMascot_->setPixmap(QPixmap(QStringLiteral(":/ui/student-mascot.png")));
    homeMascot_->setScaledContents(true);
    homeMascot_->setFixedSize(54, 54);
    empty->addWidget(homeMascot_);
    auto *emptyContent = new QVBoxLayout;
    emptyContent->setSpacing(5);
    activeBudgetsEmptyTitle_ = makeLabel(QString(), 13, true);
    emptyContent->addWidget(activeBudgetsEmptyTitle_);
    addBudgetAction_ = makeButton(QStringLiteral("Add a budget"), true);
    emptyContent->addWidget(addBudgetAction_, 0, Qt::AlignLeft);
    empty->addLayout(emptyContent);
    empty->addStretch();
    budgets->addWidget(activeBudgetsEmpty_);
    homeColumns_->addWidget(budgetPanel, 6, Qt::AlignTop);

    auto *activityPanel = new QWidget;
    activityPanel->setProperty("pageCard", true);
    auto *activity = new QVBoxLayout(activityPanel);
    activity->setContentsMargins(15, 12, 15, 12);
    activity->setSpacing(0);
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Recent activity"), 15, true));
    heading->addStretch();
    recentExpensesAction_ = new QPushButton;
    recentExpensesAction_->setObjectName(QStringLiteral("recentExpensesAction"));
    recentExpensesAction_->setFlat(true);
    heading->addWidget(recentExpensesAction_);
    activity->addLayout(heading);

    for (auto &expense : recentExpenses_) {
        expense.container = new QWidget;
        expense.container->setProperty("recentExpenseRow", true);
        auto *row = new QHBoxLayout(expense.container);
        row->setContentsMargins(0, 7, 0, 7);
        expense.category = makeLabel(QString(), 13);
        expense.category->setTextFormat(Qt::PlainText);
        expense.date = makeLabel(QString(), 13, false, true);
        expense.amount = makeLabel(QString(), 13, true);
        auto *details = new QVBoxLayout;
        details->setSpacing(2);
        details->addWidget(expense.category);
        details->addWidget(expense.date);
        row->addLayout(details);
        row->addStretch();
        row->addWidget(expense.amount);
        activity->addWidget(expense.container);
    }
    recentExpensesEmpty_ = makeLabel(QStringLiteral("No expenses yet."), 13, false, true);
    activity->addWidget(recentExpensesEmpty_);
    homeColumns_->addWidget(activityPanel, 5, Qt::AlignTop);
    layout->addLayout(homeColumns_);
    layout->addStretch(1);
    scroll->setWidget(page);
    return scroll;
}

QWidget *BudgetView::makeActiveBudgetRow(const ActiveBudgetRow &budget) {
    auto *widget = new QWidget;
    widget->setProperty("homeBudgetRow", true);
    auto *layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 6, 0, 8);
    layout->setSpacing(4);

    auto *heading = new QHBoxLayout;
    QString categoryText = budget.category;
    categoryText.replace(QStringLiteral("&"), QStringLiteral("&&"));
    auto *category = new QPushButton(categoryText);
    category->setObjectName(QStringLiteral("homeBudgetLink"));
    category->setFlat(true);
    category->setAccessibleName(QStringLiteral("View expenses for %1").arg(budget.category));
    connect(category, &QPushButton::clicked, this, [this, row = budget.shownRow] {
        showPage(Spending);
        budgetsTable_->selectRow(row);
        if (expandedBudgetRow_ != row) toggleBudgetDetails(row);
    });
    heading->addWidget(category, 0, Qt::AlignLeft);
    heading->addStretch();
    auto *amount = makeLabel(budget.balance, 13, true);
    amount->setProperty("negative", budget.overBudget);
    amount->setProperty("warning", budget.nearLimit);
    if (budget.nearLimit) amount->setToolTip(QStringLiteral("Near this budget's limit."));
    heading->addWidget(amount);
    layout->addLayout(heading);

    auto *details = new QHBoxLayout;
    auto *timing = makeLabel(QStringLiteral("%1 · %2").arg(budget.endDate, budget.dailyAllowance),
                             11, false, true);
    timing->setToolTip(QStringLiteral("What is left, spread over the days left including today."));
    details->addWidget(timing);
    details->addStretch();
    details->addWidget(makeLabel(budget.spending, 13, false, true));
    layout->addLayout(details);

    auto *progress = makeSpendingProgress(QStringLiteral("%1 budget used").arg(budget.category), 4);
    progress->setProperty("negative", budget.overBudget);
    progress->setProperty("warning", budget.nearLimit);
    progress->setValue(budget.spendingPercent);
    layout->addWidget(progress);
    return widget;
}

QWidget *BudgetView::makeRecurringPage() {
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("recurringScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("recurringPage"));
    auto *layout = makePageLayout(page);

    auto *incomePanel = new QWidget;
    incomePanel->setProperty("pageCard", true);
    auto *income = new QVBoxLayout(incomePanel);
    income->setContentsMargins(15, 12, 15, 14);
    income->setSpacing(4);
    auto *incomeHeading = new QHBoxLayout;
    incomeHeading->addWidget(makeLabel(QStringLiteral("Monthly income"), 15, true));
    incomeHeading->addStretch();
    recurringAction_ = new QPushButton;
    recurringAction_->setObjectName(QStringLiteral("incomePlanAction"));
    recurringAction_->setFlat(true);
    connect(recurringAction_, &QPushButton::clicked, this, [this] { showIncomeSetup(false); });
    incomeHeading->addWidget(recurringAction_);
    income->addLayout(incomeHeading);
    recurringIncome_ = makeLabel(QString(), 34, true);
    recurringIncome_->setTextFormat(Qt::PlainText);
    recurringIncome_->setAccessibleDescription(QStringLiteral("Monthly income"));
    income->addWidget(recurringIncome_);
    recurringLeft_ = makeLabel(QString(), 13, true);
    recurringLeft_->setTextFormat(Qt::PlainText);
    recurringLeft_->setWordWrap(true);
    income->addWidget(recurringLeft_);
    layout->addWidget(incomePanel);

    auto *billsPanel = new QWidget;
    billsPanel->setProperty("pageCard", true);
    auto *bills = new QVBoxLayout(billsPanel);
    bills->setContentsMargins(15, 12, 15, 12);
    bills->setSpacing(0);
    auto *billsHeading = new QHBoxLayout;
    billsHeading->addWidget(makeLabel(QStringLiteral("Fixed bills"), 15, true));
    billsHeading->addStretch();
    recurringBillsTotal_ = makeLabel(QString(), 13, true);
    recurringBillsTotal_->setAccessibleDescription(QStringLiteral("Fixed bills per month"));
    billsHeading->addWidget(recurringBillsTotal_);
    bills->addLayout(billsHeading);
    recurringBillRows_ = new QVBoxLayout;
    recurringBillRows_->setSpacing(0);
    bills->addLayout(recurringBillRows_);
    recurringEmpty_ = makeLabel(
        QStringLiteral("No fixed bills yet. Add rent, utilities, or a phone plan to see what "
                       "repeats every month."), 12, false, true);
    recurringEmpty_->setWordWrap(true);
    recurringEmpty_->setContentsMargins(0, 8, 0, 4);
    bills->addWidget(recurringEmpty_);
    layout->addWidget(billsPanel);
    layout->addStretch(1);
    scroll->setWidget(page);
    return scroll;
}

void BudgetView::showRecurring(const BudgetScreen &screen) {
    const bool hasPlan = !screen.monthlyIncome.isEmpty() || !screen.monthlyBills.isEmpty();
    recurringAction_->setText(hasPlan ? QStringLiteral("Edit")
                                      : QStringLiteral("Add income && bills"));  // && shows one &
    recurringIncome_->setText(screen.monthlyIncome.isEmpty() ? QStringLiteral("Not set")
                                                             : screen.monthlyIncome);
    recurringIncome_->setProperty("muted", screen.monthlyIncome.isEmpty());
    recurringLeft_->setVisible(!screen.leftAfterBills.isEmpty());
    recurringLeft_->setText(QStringLiteral("%1 left after bills each month")
                                .arg(screen.leftAfterBills));
    recurringLeft_->setProperty("negative", screen.billsExceedIncome);
    for (QWidget *widget : std::array<QWidget *, 2>{recurringIncome_, recurringLeft_}) {
        widget->style()->unpolish(widget);
        widget->style()->polish(widget);
    }

    recurringBillsTotal_->setText(screen.monthlyBills.isEmpty()
        ? QString() : QStringLiteral("%1 / month").arg(screen.monthlyBills));
    while (auto *item = recurringBillRows_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (const BillRow &bill : screen.bills) {
        auto *widget = new QWidget;
        widget->setProperty("recentExpenseRow", true);
        auto *row = new QHBoxLayout(widget);
        row->setContentsMargins(0, 8, 0, 8);
        auto *details = new QVBoxLayout;
        details->setSpacing(2);
        auto *name = makeLabel(bill.name, 13);
        name->setTextFormat(Qt::PlainText);
        details->addWidget(name);
        details->addWidget(makeLabel(QStringLiteral("Every month"), 13, false, true));
        row->addLayout(details);
        row->addStretch();
        row->addWidget(makeLabel(bill.amount, 13, true));
        recurringBillRows_->addWidget(widget);
    }
    recurringEmpty_->setVisible(screen.bills.isEmpty());
}

QWidget *BudgetView::makeBudgetsPage() {
    auto *page = new QWidget;
    auto *layout = makePageLayout(page);
    category_ = makeCategoryPicker();
    budgetAmount_ = new QLineEdit;
    budgetAmount_->setProperty("amountField", true);
    budgetAmount_->setPlaceholderText(QStringLiteral("250.00"));
    startDate_ = makeDateEdit(QDate::currentDate());
    endDate_ = makeDateEdit(QDate::currentDate().addMonths(1));

    auto *budgetBox = new QGroupBox(QStringLiteral("Budget"));
    auto *budgetLayout = new QVBoxLayout(budgetBox);
    budgetLayout->setContentsMargins(14, 22, 14, 14);
    budgetLayout->setSpacing(12);
    auto *budgetForm = makeForm();
    addField(budgetForm, QStringLiteral("Category"), category_);
    addField(budgetForm, QStringLiteral("Amount ($)"), budgetAmount_);
    addField(budgetForm, QStringLiteral("Start date"), startDate_);
    addField(budgetForm, QStringLiteral("End date"), endDate_);
    auto *addBudget = makeButton(QStringLiteral("Add budget"), true);
    auto *updateBudget = makeButton(QStringLiteral("Update budget"));
    updateBudget->setToolTip(
        QStringLiteral("Save the category, amount, and dates above to the selected budget."));
    updateBudget->setEnabled(false);
    auto *deleteBudget = makeButton(QStringLiteral("Delete budget"));
    deleteBudget->setEnabled(false);
    connect(addBudget, &QPushButton::clicked, this, [this] { saveBudget(); });
    connect(updateBudget, &QPushButton::clicked, this, [this] { updateSelectedBudget(); });
    connect(deleteBudget, &QPushButton::clicked, this, [this] {
        controller_.requestDeleteBudget(selectedRow(budgetsTable_));
    });
    auto *budgetButtons = new QHBoxLayout;
    budgetButtons_ = budgetButtons;
    budgetButtons->addWidget(addBudget);
    budgetButtons->addWidget(updateBudget);
    budgetButtons->addWidget(deleteBudget);
    budgetButtons->setSpacing(8);
    budgetLayout->addLayout(budgetForm);
    budgetLayout->addLayout(budgetButtons);
    budgetBox->setMaximumWidth(520);
    layout->addWidget(budgetBox);

    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Budgets"), 13, true));
    heading->addStretch();
    heading->addWidget(makeLabel(QStringLiteral("Double-click a budget to see its expenses"), 13, false, true));
    layout->addLayout(heading);
    budgetsTable_ = makeTable({QStringLiteral("Category"), QStringLiteral("Total"),
                               QStringLiteral("Spent"), QStringLiteral("Left"),
                               QStringLiteral("Period"), QStringLiteral("Planned per day")});
    budgetsTable_->setAccessibleName(QStringLiteral("Budgets"));
    // Size money columns to their text so four columns fit the narrowest window.
    budgetsTable_->horizontalHeader()->setMinimumSectionSize(0);
    budgetsTable_->viewport()->installEventFilter(this);
    alignColumns(budgetsTable_, {1, 2, 3, 5});
    for (int col : {0, 1, 2, 3, 5})
        budgetsTable_->horizontalHeader()->setSectionResizeMode(col, QHeaderView::ResizeToContents);
    budgetsEmpty_ = makeEmptyState(budgetsTable_, QStringLiteral("No budgets yet"),
                                   QStringLiteral("Add your first budget above."));
    layout->addWidget(budgetsTable_, 1);
    layout->addWidget(makeBudgetDetailsPanel(), 2);

    connect(budgetsTable_, &QTableWidget::cellDoubleClicked, this,
            [this](int row, int) { toggleBudgetDetails(row); });
    auto *showDetails = new QShortcut(budgetsTable_);
    showDetails->setKeys({QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter)});
    showDetails->setContext(Qt::WidgetShortcut);
    connect(showDetails, &QShortcut::activated, this,
            [this] { toggleBudgetDetails(selectedRow(budgetsTable_)); });

    connect(budgetsTable_, &QTableWidget::itemSelectionChanged, this,
            [this, updateBudget, deleteBudget] {
                const int row = selectedRow(budgetsTable_);
                updateBudget->setEnabled(row >= 0);
                deleteBudget->setEnabled(row >= 0);
                // Start editing from the budget's saved values, not whatever was typed last.
                if (const auto form = controller_.budgetForm(row)) {
                    category_->setCurrentText(form->category);
                    budgetAmount_->setText(form->amount);
                    startDate_->setDate(form->startDate);
                    endDate_->setDate(form->endDate);
                }
            });
    return page;
}

QWidget *BudgetView::makeBudgetDetailsPanel() {
    budgetDetailsPanel_ = new QGroupBox;
    auto *layout = new QVBoxLayout(budgetDetailsPanel_);
    layout->setContentsMargins(14, 22, 14, 14);

    auto *header = new QHBoxLayout;
    auto *summary = new QVBoxLayout;
    budgetDetailsPeriod_ = makeLabel(QString(), 13, false, true);
    budgetDetailsPeriod_->setWordWrap(true);  // the period and planned amount can outgrow a narrow window
    budgetDetailsTotal_ = makeLabel(QString(), 13, true);
    summary->addWidget(budgetDetailsPeriod_);
    summary->addWidget(budgetDetailsTotal_);
    header->addLayout(summary, 1);
    auto *hideDetails = makeButton(QStringLiteral("Hide expenses"));
    connect(hideDetails, &QPushButton::clicked, this, [this] {
        hideBudgetDetails();
        budgetsTable_->setFocus();
    });
    header->addWidget(hideDetails);
    layout->addLayout(header);

    budgetDetailsTable_ = makeTable({QStringLiteral("Date"), QStringLiteral("Amount")});
    budgetDetailsTable_->setAccessibleName(QStringLiteral("Expenses for this budget"));
    budgetDetailsTable_->setAccessibleDescription(QStringLiteral("Newest first."));
    alignColumns(budgetDetailsTable_, {1});
    budgetDetailsEmpty_ = makeEmptyState(budgetDetailsTable_, QStringLiteral("No matching expenses"),
                                         QStringLiteral("Expenses must match this category and date range."));
    layout->addWidget(budgetDetailsTable_, 1);
    budgetDetailsPanel_->hide();
    return budgetDetailsPanel_;
}

void BudgetView::toggleBudgetDetails(int row) {
    if (row < 0) return;
    if (row == expandedBudgetRow_) {
        hideBudgetDetails();
        return;
    }

    const auto details = controller_.budgetDetails(row);
    if (!details) return;
    expandedBudgetRow_ = row;
    budgetDetailsPanel_->setTitle(QStringLiteral("Expenses for %1").arg(details->category));
    budgetDetailsPeriod_->setText(
        QStringLiteral("%1 · Planned %2 per day").arg(details->period, details->plannedPerDay));
    budgetDetailsTotal_->setText(
        QStringLiteral("%1 · %2").arg(details->spending, details->balance));
    budgetDetailsTotal_->setProperty("negative", details->overBudget);
    budgetDetailsTotal_->style()->unpolish(budgetDetailsTotal_);
    budgetDetailsTotal_->style()->polish(budgetDetailsTotal_);
    budgetDetailsTable_->setRowCount(details->expenses.size());
    for (int index = 0; index < details->expenses.size(); ++index) {
        const auto &expense = details->expenses.at(index);
        fillRow(budgetDetailsTable_, index, {expense.date, expense.amount});
    }
    budgetDetailsTable_->selectionModel()->clear();
    budgetDetailsTable_->scrollToTop();
    budgetDetailsEmpty_->setVisible(details->expenses.isEmpty());
    budgetDetailsPanel_->show();
    // Keep the expanded row visible when the details panel reduces the table height.
    budgetDetailsPanel_->parentWidget()->layout()->activate();
    budgetsTable_->scrollToItem(budgetsTable_->item(row, 0));
}

void BudgetView::hideBudgetDetails() {
    expandedBudgetRow_ = -1;
    budgetDetailsPanel_->hide();
}

QWidget *BudgetView::makeExpensesPage() {
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("expenseScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("expensePage"));
    auto *layout = makePageLayout(page);
    expenseColumns_ = new QHBoxLayout;
    expenseColumns_->setSpacing(12);

    auto *expenseBox = new QWidget;
    expenseBox->setProperty("pageCard", true);
    auto *expenseLayout = new QVBoxLayout(expenseBox);
    expenseLayout->setContentsMargins(15, 12, 15, 12);
    expenseLayout->setSpacing(10);
    expenseLayout->addWidget(makeLabel(QStringLiteral("Log an expense"), 15, true));

    auto *amountCard = new QWidget;
    amountCard->setObjectName(QStringLiteral("quickExpenseAmountCard"));
    auto *amountLayout = new QVBoxLayout(amountCard);
    amountLayout->setContentsMargins(12, 9, 12, 9);
    amountLayout->setSpacing(3);
    auto *amountLabel = makeLabel(QStringLiteral("Amount"), 13, false, true);
    amountLayout->addWidget(amountLabel);
    auto *amountRow = new QHBoxLayout;
    amountRow->setSpacing(4);
    amountRow->addWidget(makeLabel(QStringLiteral("$"), 34, true, true));
    expenseAmount_ = new QLineEdit;
    expenseAmount_->setObjectName(QStringLiteral("quickExpenseAmount"));
    expenseAmount_->setAccessibleName(QStringLiteral("Amount ($)"));
    expenseAmount_->setPlaceholderText(QStringLiteral("0.00"));
    expenseAmount_->setFixedHeight(44);
    QFont amountFont = expenseAmount_->font();
    amountFont.setPointSize(34);
    amountFont.setWeight(QFont::DemiBold);
    expenseAmount_->setFont(amountFont);
    amountLabel->setBuddy(expenseAmount_);
    amountRow->addWidget(expenseAmount_, 1);
    amountLayout->addLayout(amountRow);
    expenseLayout->addWidget(amountCard);

    expenseCategory_ = makeCategoryPicker();
    expenseDate_ = makeDateEdit(QDate::currentDate());
    auto *fields = new QHBoxLayout;
    fields->setSpacing(10);
    const auto addColumn = [fields](const QString &name, QWidget *input) {
        auto *column = new QVBoxLayout;
        column->setSpacing(4);
        auto *label = makeLabel(name, 13, false, true);
        label->setBuddy(input);
        input->setAccessibleName(name);
        asControl(input);
        column->addWidget(label);
        column->addWidget(input);
        fields->addLayout(column, 1);
    };
    addColumn(QStringLiteral("Category"), expenseCategory_);
    addColumn(QStringLiteral("Date"), expenseDate_);
    expenseLayout->addLayout(fields);
    auto *saveExpenseButton = makeButton(QStringLiteral("Save expense"), true);
    connect(saveExpenseButton, &QPushButton::clicked, this, &BudgetView::saveExpense);
    connect(expenseAmount_, &QLineEdit::returnPressed, this, &BudgetView::saveExpense);
    expenseLayout->addWidget(saveExpenseButton);
    expenseColumns_->addWidget(expenseBox, 5, Qt::AlignTop);

    auto *historyBox = new QWidget;
    historyBox->setProperty("pageCard", true);
    auto *history = new QVBoxLayout(historyBox);
    history->setContentsMargins(15, 12, 15, 12);
    history->setSpacing(6);
    auto *historyHeading = new QHBoxLayout;
    auto *historyTitle = new QVBoxLayout;
    historyTitle->setSpacing(3);
    historyTitle->addWidget(makeLabel(QStringLiteral("Expense history"), 15, true));
    historyTitle->addWidget(makeLabel(QStringLiteral("Newest first"), 13, false, true));
    historyHeading->addLayout(historyTitle);
    historyHeading->addStretch();
    auto *deleteExpense = makeButton(QStringLiteral("Delete expense"));
    deleteExpense->setObjectName(QStringLiteral("deleteExpenseAction"));
    deleteExpense->hide();
    historyHeading->addWidget(deleteExpense);
    history->addLayout(historyHeading);
    connect(deleteExpense, &QPushButton::clicked, this, [this] {
        controller_.requestDeleteExpense(selectedRow(expensesTable_));
    });

    expensesTable_ = makeTable({QStringLiteral("Category and date"), QStringLiteral("Amount")});
    expensesTable_->setObjectName(QStringLiteral("expenseHistory"));
    expensesTable_->setAccessibleName(QStringLiteral("Expense history"));
    expensesTable_->horizontalHeader()->hide();
    expensesTable_->horizontalHeader()->setMinimumSectionSize(0);
    expensesTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    expensesTable_->verticalHeader()->setDefaultSectionSize(kExpenseHistoryRowHeight);
    alignColumns(expensesTable_, {1});
    expensesTable_->setItemDelegateForColumn(0, new ExpenseHistoryDelegate(expensesTable_));
    expensesEmpty_ = makeEmptyState(expensesTable_, QStringLiteral("No expenses yet"),
                                    QStringLiteral("Save an expense to see it here."));
    history->addWidget(expensesTable_);
    connect(expensesTable_, &QTableWidget::itemSelectionChanged, this,
            [this, deleteExpense] { deleteExpense->setVisible(selectedRow(expensesTable_) >= 0); });
    expenseColumns_->addWidget(historyBox, 6, Qt::AlignTop);
    layout->addLayout(expenseColumns_);
    layout->addStretch(1);
    scroll->setWidget(page);
    QWidget::setTabOrder(expenseAmount_, expenseCategory_);
    QWidget::setTabOrder(expenseCategory_, expenseDate_);
    QWidget::setTabOrder(expenseDate_, saveExpenseButton);
    QWidget::setTabOrder(saveExpenseButton, expensesTable_);
    QWidget::setTabOrder(expensesTable_, deleteExpense);
    return scroll;
}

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
    // Opaque surfaces and system colors keep both macOS appearances readable.
    // On this branch, translucent surfaces are allowed when text stays at 4.5:1
    // (docs/design-briefs/rounded-glass-ui/brief.md A2); GlassSheet is the one that uses it.
    // Radii follow one scale (brief A3, D1): fields 10, cards and tables 14, capsules at half
    // their fixed height. Full-bleed regions (sidebar, bottom bar, content) stay square (B6).
    const int capsule = controlHeight() / 2;
    const QColor selected = dark ? QColor(QStringLiteral("#203757")) : QColor(QStringLiteral("#e9f2ff"));
    setStyleSheet(QStringLiteral(R"(
        QLabel[muted="true"] { color: %1; }
        QLabel[negative="true"], QLabel[error="true"] { color: %2; }
        QLabel[warning="true"] { color: %13; }
        QLabel, QLineEdit, QComboBox, QDateEdit, QTableWidget { color: %16; }
        QWidget#content { background: %10; }
        QScrollArea#glassSheetScroll, QWidget#glassSheetContent { background: transparent; border: none; }
        QWidget#sideNav { background: %17; border-right: 1px solid %3; }
        QWidget#bottomNav { background: %17; border-top: 1px solid %3; }
        QScrollArea#homeScroll, QWidget#homePage,
        QScrollArea#recurringScroll, QWidget#recurringPage,
        QScrollArea#expenseScroll, QWidget#expensePage { background: %10; border: none; }
        QWidget#balanceCard, QWidget#quickExpenseAmountCard { background: %11; border-radius: 14px; }
        QWidget[pageCard="true"] { background: %12; border-radius: 14px; }
        QWidget[recentExpenseRow="true"], QWidget[homeBudgetRow="true"] { border-bottom: 1px solid %3; }
        QProgressBar#homeSpendingProgress { background: %3; border: none; border-radius: 3px; }
        QProgressBar#homeSpendingProgress::chunk { background: %4; border-radius: 3px; }
        QProgressBar#homeSpendingProgress[negative="true"]::chunk { background: %2; }
        QProgressBar#homeSpendingProgress[warning="true"]::chunk { background: %13; }
        QProgressBar#homeSpendingProgress[slim="true"],
        QProgressBar#homeSpendingProgress[slim="true"]::chunk { border-radius: 2px; }
        QGroupBox { background: %12; border: none; border-radius: 14px; margin-top: 8px; padding-top: 8px; }
        QGroupBox::title { subcontrol-origin: margin; left: 14px; padding: 0 4px; }
        QLineEdit[amountField="true"], QComboBox, QDateEdit {
            background: palette(base);
            border: 1px solid %3; border-radius: 10px; padding: 0 10px;
        }
        QComboBox, QDateEdit { padding-right: 27px; }
        QComboBox::drop-down, QDateEdit::drop-down {
            subcontrol-origin: padding; subcontrol-position: top right;
            width: 25px; border: none;
        }
        QComboBox::down-arrow, QDateEdit::down-arrow {
            image: url(:/ui/chevron-down.png); width: 12px; height: 12px;
        }
        QLineEdit[amountField="true"]:focus, QComboBox:focus, QDateEdit:focus {
            border: 2px solid %4; padding: 0 9px;
        }
        QLineEdit[amountField="true"][invalid="true"] { border: 2px solid %2; padding: 0 9px; }
        QComboBox:focus, QDateEdit:focus { padding-right: 26px; }
        QLineEdit#quickExpenseAmount {
            background: %11; border: 2px solid %11;
            border-radius: 10px; padding: 0 3px;
        }
        QLineEdit#quickExpenseAmount:focus { border-color: %4; }
        QPushButton {
            background: palette(button); color: palette(button-text);
            border: 1px solid %3; border-radius: %14px; padding: 0 14px;
        }
        QPushButton:hover { border-color: %1; }
        QPushButton:focus { border: 2px solid %4; padding: 0 13px; }
        QPushButton:pressed { background: palette(mid); }
        QPushButton[primary="true"] {
            background: %4; color: %5; border-color: %4; font-weight: 600;
        }
        QPushButton[primary="true"]:hover { background: %6; }
        QPushButton[primary="true"]:pressed { background: %7; }
        QPushButton[primary="true"]:focus { border: 2px solid #ffffff; }
        QPushButton[destructive="true"] { color: %2; font-weight: 600; }
        QPushButton:disabled { color: %8; background: palette(window); border-color: %3; }
        QPushButton#removeBill { padding: 0; }
        QPushButton#recentExpensesAction, QPushButton#homeBudgetLink, QPushButton#incomePlanAction {
            min-height: 24px; color: %9; background: none; border: 1px solid transparent;
            border-radius: 10px; padding: 0 2px;
        }
        QPushButton#homeBudgetLink { font-size: 13pt; font-weight: 600; text-align: left; }
        QPushButton#recentExpensesAction:hover, QPushButton#homeBudgetLink:hover,
        QPushButton#incomePlanAction:hover { text-decoration: underline; }
        QPushButton#recentExpensesAction:pressed, QPushButton#homeBudgetLink:pressed,
        QPushButton#incomePlanAction:pressed { color: %7; }
        QPushButton#recentExpensesAction:focus, QPushButton#homeBudgetLink:focus,
        QPushButton#incomePlanAction:focus { border: 1px solid %4; padding: 0 2px; }
        QPushButton#deleteExpenseAction { color: %2; }
        QPushButton[navButton="true"] {
            text-align: left; padding: 0 12px; min-height: 40px;
            background: transparent; color: %1; border: 2px solid transparent; border-radius: 20px;
        }
        QPushButton[navButton="true"]:hover { background: %10; }
        QPushButton[navButton="true"]:pressed { background: %15; }
        QPushButton[navButton="true"]:checked { background: %11; color: %9; font-weight: 600; }
        QPushButton[navButton="true"]:focus { border-color: %4; padding: 0 12px; }
        QToolButton[navButton="true"] {
            background: transparent; color: %1; font-size: 13pt;
            border: 2px solid transparent; border-radius: 28px; padding: 4px 0 6px; margin: 3px 3px;
        }
        QToolButton[navButton="true"]:pressed { background: %15; }
        QToolButton[navButton="true"]:checked { background: %11; color: %9; font-weight: 600; }
        QToolButton[navButton="true"]:focus { border-color: %4; }
        QTableWidget {
            border: none; border-radius: 14px; background: palette(base);
            selection-background-color: %4; selection-color: %5;
        }
        QTableWidget::item { padding: 5px 10px; border: none; }
        QTableWidget#expenseHistory {
            border: none; background: %12;
            selection-background-color: %11; selection-color: palette(text);
        }
        QTableWidget#expenseHistory::item { padding: 0 6px; border-bottom: 1px solid %3; }
        QHeaderView::section {
            background: transparent; color: %1;
            border: none; border-bottom: 1px solid %3; padding: 7px 10px;
        }
    )")
        .arg(dark ? QStringLiteral("#afb3ba") : QStringLiteral("#5b6169"),
             dark ? QStringLiteral("#ff8a80") : QStringLiteral("#b3261e"),
             dark ? QStringLiteral("rgba(255,255,255,0.08)") : QStringLiteral("#e0e0e0"),
             accent.name(), textOnAccent(accent),
             accent.lighter(110).name(), accent.darker(115).name(),
             dark ? QStringLiteral("#7e8289") : QStringLiteral("#7d828a"),
             dark ? QStringLiteral("#92baff") : QStringLiteral("#1758b5"),
             // Apple neutrals (brief B5): page ground, selected fill, cards and nav.
             dark ? QStringLiteral("#252527") : QStringLiteral("#f5f5f7"),
             selected.name(),
             dark ? QStringLiteral("#2a2a2c") : QStringLiteral("#ffffff"),
             warningColor().name())
        .arg(QString::number(capsule), selected.darker(108).name(),
             dark ? colors.color(QPalette::Text).name() : QStringLiteral("#1d1d1f"),
             // The nav has its own surface: Apple's #272729 in dark mode (brief B5).
             dark ? QStringLiteral("#272729") : QStringLiteral("#ffffff")));
    applyNavigationIcons();
}

void BudgetView::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if ((event->type() == QEvent::PaletteChange ||
         event->type() == QEvent::ApplicationPaletteChange) &&
        appearancePalette_ != QApplication::palette())
        applyAppearance();
}

void BudgetView::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    if (!expenseColumns_) return;

    applyCompactLayout(mobileView_ || event->size().width() - kSideNavWidth < kCompactWidth);
}

void BudgetView::applyCompactLayout(bool compact) {
    const auto direction = compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
    if (homeColumns_->direction() == direction) return;
    // Three buttons in a row are wider than a phone, so they stack too.
    budgetButtons_->setDirection(direction);
    homeSummary_->setDirection(direction);
    homeSummary_->setStretch(0, compact ? 0 : 1);
    homeSummary_->setStretch(1, compact ? 0 : 1);
    homeColumns_->setDirection(direction);
    homeColumns_->setStretch(0, compact ? 0 : 6);
    homeColumns_->setStretch(1, compact ? 0 : 5);
    expenseColumns_->setDirection(direction);
    expenseColumns_->setStretch(0, compact ? 0 : 5);
    expenseColumns_->setStretch(1, compact ? 0 : 6);
}

bool BudgetView::eventFilter(QObject *watched, QEvent *event) {
    if (watched == budgetsTable_->viewport() && event->type() == QEvent::Resize)
        fitBudgetColumns();
    return QWidget::eventFilter(watched, event);
}

void BudgetView::fitBudgetColumns() {
    // When all six columns are wider than the table, drop the two the details panel also
    // shows and let the category take the spare width, instead of squeezing or scrolling.
    QHeaderView *header = budgetsTable_->horizontalHeader();
    // QTableView hides this hint; the QAbstractItemView one is public and the same function.
    const QAbstractItemView *view = budgetsTable_;
    int needed = 0;
    for (int col = 0; col < budgetsTable_->columnCount(); ++col) {
        // A hidden section's hint is 0, so keep the one from when it was last shown.
        if (!budgetsTable_->isColumnHidden(col))
            budgetHeaderHints_[col] = header->sectionSizeHint(col);
        needed += qMax(view->sizeHintForColumn(col), budgetHeaderHints_[col]);
    }
    const bool narrow = needed > budgetsTable_->viewport()->width();
    budgetsTable_->setColumnHidden(kPeriodColumn, narrow);
    budgetsTable_->setColumnHidden(kPlannedPerDayColumn, narrow);
    header->setSectionResizeMode(0, narrow ? QHeaderView::Stretch : QHeaderView::ResizeToContents);
}

void BudgetView::saveBudget() {
    if (controller_.createBudget(category_->currentText(), budgetAmount_->text(),
                                 startDate_->date(), endDate_->date()))
        budgetAmount_->clear();
}

void BudgetView::updateSelectedBudget() {
    // Not currentRow(): see selectedRow.
    if (controller_.updateBudget(selectedRow(budgetsTable_), category_->currentText(),
                                 budgetAmount_->text(), startDate_->date(), endDate_->date()))
        budgetAmount_->clear();
}

void BudgetView::saveExpense() {
    if (controller_.addExpense(expenseAmount_->text(), expenseDate_->date(),
                               expenseCategory_->currentText()))
        expenseAmount_->clear();
    expenseAmount_->setFocus();
}

void BudgetView::showHome(const BudgetScreen &screen) {
    totalBudget_->setText(QStringLiteral("%1 budgeted").arg(screen.totalBudget));
    totalSpending_->setText(QStringLiteral("%1 spent").arg(screen.totalSpending));
    remaining_->setText(screen.remaining);
    dailyAllowance_->setText(
        QStringLiteral("You can spend %1 across active budgets").arg(screen.dailyAllowance));
    dailyAllowance_->setVisible(!screen.dailyAllowance.isEmpty());
    const bool overBudget = screen.remaining.startsWith(QLatin1Char('-'));
    for (QWidget *widget : std::array<QWidget *, 2>{remaining_, spendingProgress_}) {
        widget->setProperty("negative", overBudget);
        widget->style()->unpolish(widget);
        widget->style()->polish(widget);
    }
    spendingProgress_->setValue(screen.spendingPercent);

    const bool hasPlan = !screen.monthlyIncome.isEmpty() || !screen.monthlyBills.isEmpty();
    QStringList parts;
    if (!screen.monthlyIncome.isEmpty())
        parts << QStringLiteral("Income %1").arg(screen.monthlyIncome);
    if (!screen.monthlyBills.isEmpty())
        parts << QStringLiteral("Fixed bills %1").arg(screen.monthlyBills);
    incomePlanSummary_->setText(hasPlan
        ? parts.join(QStringLiteral(" \u00b7 ")) + QStringLiteral(" per month")
        : QStringLiteral("Add your income and fixed bills, such as rent, to see what’s left "
                         "to spend each month. On an irregular allowance? You can leave this "
                         "out and use budgets."));
    leftAfterBills_->setVisible(!screen.leftAfterBills.isEmpty());
    leftAfterBills_->setText(QStringLiteral("%1 left after bills each month")
                                 .arg(screen.leftAfterBills));
    leftAfterBills_->setProperty("negative", screen.billsExceedIncome);
    leftAfterBills_->style()->unpolish(leftAfterBills_);
    leftAfterBills_->style()->polish(leftAfterBills_);
    incomePlanAction_->setText(hasPlan ? QStringLiteral("Edit")
                                       : QStringLiteral("Add income && bills"));  // && shows one &

    while (auto *item = activeBudgetRows_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (const ActiveBudgetRow &budget : screen.activeBudgets)
        activeBudgetRows_->addWidget(makeActiveBudgetRow(budget));
    const bool noBudgets = screen.budgets.isEmpty();
    activeBudgetsEmpty_->setVisible(screen.activeBudgets.isEmpty());
    activeBudgetsEmptyTitle_->setText(noBudgets ? QStringLiteral("No budgets yet.")
                                              : QStringLiteral("No active budgets."));
    homeMascot_->setVisible(noBudgets);

    const bool noExpenses = screen.expenses.isEmpty();
    recentExpensesEmpty_->setVisible(noExpenses);
    recentExpensesAction_->setText(noExpenses ? QStringLiteral("Log your first expense")
                                              : QStringLiteral("See all transactions"));
    for (qsizetype index = 0; index < static_cast<qsizetype>(recentExpenses_.size()); ++index) {
        auto &row = recentExpenses_[index];
        const bool hasExpense = index < screen.expenses.size();
        row.container->setVisible(hasExpense);
        if (hasExpense) {
            const auto &expense = screen.expenses.at(index);
            row.category->setText(expense.category);
            row.date->setText(expense.date);
            row.amount->setText(expense.amount);
        }
    }
}

void BudgetView::showScreen(const BudgetScreen &screen) {
    // A refresh can change the budget at a row index.
    hideBudgetDetails();
    showHome(screen);
    showRecurring(screen);
    budgetsTable_->setRowCount(screen.budgets.size());
    for (int row = 0; row < screen.budgets.size(); ++row) {
        const BudgetRow &budget = screen.budgets.at(row);
        fillRow(budgetsTable_, row, {budget.category, budget.total, budget.spent, budget.balance,
                                     budget.period, budget.perDay});
        if (budget.overBudget) budgetsTable_->item(row, 3)->setForeground(negativeColor());
        if (budget.nearLimit) budgetsTable_->item(row, 3)->setForeground(warningColor());
    }
    fitBudgetColumns();
    expensesTable_->setRowCount(screen.expenses.size());
    const int visibleExpenseRows = qMin(expensesTable_->rowCount(), kVisibleExpenseHistoryRows);
    expensesTable_->setFixedHeight(visibleExpenseRows > 0
        ? kExpenseHistoryRowHeight * visibleExpenseRows : 96);
    QFont amountFont = expensesTable_->font();
    amountFont.setWeight(QFont::DemiBold);
    for (int row = 0; row < screen.expenses.size(); ++row) {
        const ExpenseRow &expense = screen.expenses.at(row);
        fillRow(expensesTable_, row, {expense.category, expense.amount});
        auto *category = expensesTable_->item(row, 0);
        category->setData(Qt::UserRole, expense.date);
        const QString description = QStringLiteral("%1, %2").arg(expense.category, expense.date);
        category->setData(Qt::AccessibleTextRole, description);
        category->setToolTip(description);
        auto *amount = expensesTable_->item(row, 1);
        amount->setFont(amountFont);
        amount->setToolTip(expense.amount);
    }

    // Rows may have moved or gone, so a delete must not act on a stale highlight. This runs after
    // the refill because shrinking a table makes Qt re-select a row near the current one; clear()
    // drops that current index too, and the selection signals reset the delete actions.
    budgetsTable_->selectionModel()->clear();
    expensesTable_->selectionModel()->clear();
    budgetsEmpty_->setVisible(screen.budgets.isEmpty());
    expensesEmpty_->setVisible(screen.expenses.isEmpty());
    budgetsTable_->setAccessibleDescription(screen.budgets.isEmpty()
        ? QStringLiteral("No budgets yet. Add your first budget above.")
        : QStringLiteral("Double-click a budget or press Return to see its expenses."));
    expensesTable_->setAccessibleDescription(screen.expenses.isEmpty()
        ? QStringLiteral("No expenses yet. Use the entry form to log one.")
        : QStringLiteral("Newest first. Select an expense to delete it."));
}

void BudgetView::showMessage(const QString &text, bool isError) {
    // While the income dialog is open its errors belong in the dialog, next to the fields.
    if (incomeSetupError_ && isError) {
        incomeSetupError_->setText(text);
        incomeSetupError_->show();
        // The sheet grows for the extra lines on its own.
        return;
    }
    feedback_->setProperty("error", isError);
    feedback_->style()->unpolish(feedback_);
    feedback_->style()->polish(feedback_);
    feedback_->setText(text);
    feedback_->setVisible(!text.isEmpty());
}

void BudgetView::askBudgetConflict(const QString &message) {
    // Queued so the controller's createBudget has returned before the box's event loop starts.
    QMetaObject::invokeMethod(this, [this, message] { showBudgetConflict(message); },
                              Qt::QueuedConnection);
}

void BudgetView::showBudgetConflict(const QString &message) {
    GlassSheet sheet(this, QStringLiteral("Budget already exists"), mobileView_);
    sheet.setText(keepDatesTogether(message));
    QPushButton *cancel = sheet.addButton(QStringLiteral("Cancel"));
    QPushButton *another = sheet.addButton(QStringLiteral("Choose another category"));
    QPushButton *update = sheet.addButton(QStringLiteral("Update existing budget"), GlassSheet::Primary);
    sheet.setDefaultButton(update);
    sheet.setEscapeButton(cancel);

    // Closing the sheet without a button counts as Cancel.
    const QAbstractButton *clicked = sheet.exec();
    if (clicked == update) {
        if (controller_.resolveBudgetConflict(ConflictChoice::UpdateExisting))
            budgetAmount_->clear();
    } else if (clicked == another) {
        controller_.resolveBudgetConflict(ConflictChoice::ChooseAnotherCategory);
        category_->setFocus();
    } else {
        controller_.resolveBudgetConflict(ConflictChoice::Cancel);
    }
}

void BudgetView::askDeleteConfirmation(const QString &message) {
    // Queued so the controller's requestDelete has returned before the box's event loop starts.
    QMetaObject::invokeMethod(this, [this, message] { showDeleteConfirmation(message); },
                              Qt::QueuedConnection);
}

void BudgetView::showDeleteConfirmation(const QString &message) {
    GlassSheet sheet(this, QStringLiteral("Confirm delete"), mobileView_);
    sheet.setText(keepDatesTogether(message));
    QPushButton *del = sheet.addButton(QStringLiteral("Delete"), GlassSheet::Destructive);
    QPushButton *cancel = sheet.addButton(QStringLiteral("Cancel"));
    // Cancel is the default so a stray Enter cannot delete; there is no undo.
    sheet.setDefaultButton(cancel);
    sheet.setEscapeButton(cancel);

    // Closing the sheet without a button counts as Cancel.
    controller_.resolveDelete(sheet.exec() == del ? DeleteChoice::Delete : DeleteChoice::Cancel);
}

void BudgetView::askIncomeSetup() {
    // Queued so loadSaved has returned and the window is on screen before the dialog opens.
    QMetaObject::invokeMethod(this, [this] { showIncomeSetup(true); }, Qt::QueuedConnection);
}

void BudgetView::showIncomeSetup(bool firstRun) {
    GlassSheet sheet(this,
                     firstRun ? QStringLiteral("Set up your monthly money")
                              : QStringLiteral("Income & fixed bills"),
                     mobileView_);
    QWidget *dialog = sheet.panel();
    QVBoxLayout *layout = sheet.contentLayout();

    QLabel *intro = makeLabel(
        QStringLiteral("Enter what you earn each month and the bills that cost the same every "
                       "month. Home then shows what’s left for everything else.\n\n"
                       "Only get an allowance now and then? Skip this and track spending with "
                       "budgets. You can add it later from Home."),
        13, false, true);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    const IncomeForm saved = controller_.incomeForm();
    const int height = controlHeight();
    // The field the last error is about, so the next edit can clear its error look.
    auto invalidField = std::make_shared<QPointer<QLineEdit>>();
    const auto markInvalid = [invalidField](QLineEdit *field, const QString &message) {
        if (QLineEdit *old = invalidField->data()) {
            old->setProperty("invalid", false);
            old->setAccessibleDescription(QString());
            old->style()->polish(old);
        }
        *invalidField = field;
        if (!field) return;
        field->setProperty("invalid", true);
        field->setAccessibleDescription(message);
        field->style()->polish(field);
    };
    const auto makeAmountField = [height, dialog, invalidField, markInvalid](
                                     const QString &text, const QString &placeholder) {
        auto *field = new QLineEdit(text);
        field->setProperty("amountField", true);
        field->setPlaceholderText(placeholder);
        field->setFixedHeight(height);
        QObject::connect(field, &QLineEdit::textEdited, dialog, [field, invalidField, markInvalid] {
            if (invalidField->data() == field) markInvalid(nullptr, QString());
        });
        return field;
    };

    layout->addWidget(makeLabel(QStringLiteral("Monthly income"), 13, true));
    QLineEdit *income = makeAmountField(saved.monthlyIncome, QStringLiteral("Optional, e.g. 1200.00"));
    income->setAccessibleName(QStringLiteral("Monthly income"));
    layout->addWidget(income);

    layout->addSpacing(4);
    layout->addWidget(makeLabel(QStringLiteral("Fixed monthly bills"), 13, true));
    QLabel *billsHint = makeLabel(
        QStringLiteral("Rent, utilities, phone, subscriptions. Leave an amount blank to skip a bill."),
        13, false, true);
    billsHint->setWordWrap(true);
    layout->addWidget(billsHint);

    struct BillFields {
        QWidget *row;
        QLineEdit *name;
        QLineEdit *amount;
    };
    auto bills = std::make_shared<QVector<BillFields>>();
    // Names the amount column, so the placeholder is not its only label (review B11).
    auto *captions = new QHBoxLayout;
    captions->setSpacing(8);
    captions->addStretch(1);
    QLabel *perMonth = makeLabel(QStringLiteral("Per month"), 13, false, true);
    perMonth->setFixedWidth(110);
    captions->addWidget(perMonth);
    captions->addSpacing(height);
    layout->addLayout(captions);
    auto *billRows = new QVBoxLayout;
    billRows->setSpacing(8);
    layout->addLayout(billRows);
    // Where focus goes when the last bill row is removed; set once "+ Add a bill" exists.
    auto afterLastRemoved = std::make_shared<QPointer<QWidget>>();
    const auto addBill = [dialog, bills, billRows, makeAmountField, height,
                          afterLastRemoved](const BillEntry &entry) {
        auto *row = new QWidget;
        auto *fields = new QHBoxLayout(row);
        fields->setContentsMargins(0, 0, 0, 0);
        fields->setSpacing(8);
        QLineEdit *name = makeAmountField(entry.name, QStringLiteral("Bill name, e.g. Rent"));
        name->setAccessibleName(QStringLiteral("Bill name"));
        QLineEdit *amount = makeAmountField(entry.amount, QStringLiteral("0.00"));
        amount->setAccessibleName(QStringLiteral("%1 amount per month")
                                      .arg(entry.name.isEmpty() ? QStringLiteral("Bill") : entry.name));
        amount->setFixedWidth(110);
        auto *remove = new QPushButton(QStringLiteral("\u00d7"));
        remove->setObjectName(QStringLiteral("removeBill"));
        remove->setFixedSize(height, height);
        // Each × names its own bill for VoiceOver (review B12).
        const auto nameRemove = [remove](const QString &bill) {
            const QString label = bill.trimmed().isEmpty() ? QStringLiteral("Remove bill")
                                                           : QStringLiteral("Remove %1").arg(bill.trimmed());
            remove->setAccessibleName(label);
            remove->setToolTip(label);
        };
        nameRemove(entry.name);
        QObject::connect(name, &QLineEdit::textChanged, remove, nameRemove);
        fields->addWidget(name, 1);
        fields->addWidget(amount);
        fields->addWidget(remove);
        billRows->addWidget(row);
        bills->append({row, name, amount});
        // The sheet grows for the new row on its own.
        QObject::connect(remove, &QPushButton::clicked, dialog, [bills, row, afterLastRemoved] {
            for (qsizetype i = 0; i < bills->size(); ++i) {
                if (bills->at(i).row != row) continue;
                bills->removeAt(i);
                // Keep focus in the form: the next row, else the one before, else "+ Add a bill".
                QWidget *next = i < bills->size() ? bills->at(i).name
                              : i > 0             ? bills->at(i - 1).name
                                                  : afterLastRemoved->data();
                if (next) next->setFocus();
                break;
            }
            row->deleteLater();
        });
        return amount;
    };

    if (!saved.bills.isEmpty()) {
        for (const BillEntry &entry : saved.bills) addBill(entry);
    } else if (firstRun) {
        // Common fixed costs, named so most students only type amounts.
        for (const QString &name : {QStringLiteral("Rent"), QStringLiteral("Utilities"),
                                    QStringLiteral("Phone")})
            addBill({name, QString()});
    } else {
        addBill({});
    }
    QPushButton *addAnother = makeButton(QStringLiteral("+ Add a bill"));
    connect(addAnother, &QPushButton::clicked, dialog,
            [addBill] { addBill({})->parentWidget()->findChild<QLineEdit *>()->setFocus(); });
    layout->addWidget(addAnother, 0, Qt::AlignLeft);
    *afterLastRemoved = addAnother;

    QLabel *error = makeLabel(QString(), 13);
    error->setProperty("error", true);
    error->setWordWrap(true);
    error->hide();
    layout->addWidget(error);

    QPushButton *skip = sheet.addButton(firstRun ? QStringLiteral("Skip for now")
                                                 : QStringLiteral("Cancel"),
                                        GlassSheet::Normal, false);
    QPushButton *save = sheet.addButton(QStringLiteral("Save"), GlassSheet::Primary, false);
    sheet.setDefaultButton(save);

    sheet.setEscapeButton(skip);
    connect(skip, &QPushButton::clicked, dialog, [&sheet] { sheet.reject(); });
    connect(save, &QPushButton::clicked, dialog,
            [this, &sheet, layout, billRows, income, bills, error, markInvalid] {
        QVector<BillEntry> entries;
        for (const BillFields &bill : *bills)
            entries.append({bill.name->text(), bill.amount->text()});
        IncomeFieldError where;
        if (controller_.saveIncomePlan(income->text(), entries, &where)) {
            sheet.accept();
            return;
        }
        // Brief B9, review A5 and B3: put the error right under the field it is about, mark
        // that field, move focus there, and read the error out.
        QLineEdit *target = income;
        if (where.bill >= 0 && where.bill < bills->size()) {
            const BillFields &bill = bills->at(where.bill);
            target = where.field == IncomeFieldError::BillName ? bill.name : bill.amount;
        }
        error->parentWidget()->layout()->removeWidget(error);
        if (target == income) {
            layout->insertWidget(layout->indexOf(income) + 1, error);
        } else {
            billRows->insertWidget(billRows->indexOf(target->parentWidget()) + 1, error);
        }
        markInvalid(target, error->text());
        target->setFocus();
        QAccessibleAnnouncementEvent announcement(error, error->text());
        announcement.setPoliteness(QAccessible::AnnouncementPoliteness::Polite);
        QAccessible::updateAccessibility(&announcement);
    });

    sheet.setInitialFocus(income);
    // Buttons built here start at the desktop height; give them this view's (brief A1, B2).
    applyControlHeight(sheet.panel());
    incomeSetupError_ = error;
    sheet.exec();
    incomeSetupError_ = nullptr;
    // On the first run, closing the sheet any way but Save counts as skipping, so a student
    // who just wants to look around is not asked again.
    if (sheet.result() == GlassSheet::Rejected && firstRun) controller_.skipIncomeSetup();
}
