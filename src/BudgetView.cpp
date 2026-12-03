#include "BudgetView.h"

#include "BudgetPageStack.h"
#include "BudgetsPage.h"
#include "ExpenseSheet.h"
#include "SpendingPage.h"
#include "TransactionsPage.h"
#include "Theme.h"

BudgetView::BudgetView(BudgetController &controller, QWidget *parent)
    : QWidget(parent), controller_(controller) {
    setWindowTitle(QStringLiteral("SCU Student Budget"));
    QFont bodyFont = font();
    bodyFont.setPointSize(12);
    setFont(bodyFont);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 10, 14, 12);
    layout->setSpacing(12);

    pages_ = new BudgetPageStack;
    mainPage_ = new QWidget;
    auto *mainLayout = new QVBoxLayout(mainPage_);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(6);
    pages_->addWidget(mainPage_);
    budgetOverviewPage_ = makeBudgetOverviewPage();
    pages_->addWidget(budgetOverviewPage_);
    budgetEditorPage_ = makeBudgetEditor();
    pages_->addWidget(budgetEditorPage_);
    expenseHistoryPage_ = makeExpenseHistoryPage();
    pages_->addWidget(expenseHistoryPage_);
    recurringPage_ = makeRecurringPage();
    pages_->addWidget(recurringPage_);
    layout->addWidget(pages_, 1);

    auto *navigation = new NavigationTabs;
    tabs_ = navigation;
    tabs_->setObjectName(QStringLiteral("navigationTabs"));
    tabs_->setAccessibleName(QStringLiteral("Main navigation"));
    tabs_->tabBar()->setObjectName(QStringLiteral("mainNavigation"));
    tabs_->setIconSize(QSize(16, 16));
    const int homeTab = tabs_->addTab(makeHomePage(), QIcon::fromTheme(QStringLiteral("house")),
                                      QStringLiteral("Home"));
    spendingTab_ = tabs_->addTab(makeSpendingPage(), QIcon::fromTheme(QStringLiteral("chart.pie")),
                                 QStringLiteral("Spending"));
    // Reserve the middle slot for the action so two tabs sit on each side of the +.
    const int expenseSlot = tabs_->addTab(new QWidget, QString());
    tabs_->setTabEnabled(expenseSlot, false);
    connect(recentExpensesAction_, &QPushButton::clicked, this, [this] {
        if (expensesTable_->rowCount() == 0) {
            openExpenseSheet(recentExpensesAction_);
            return;
        }
        setInlineMessage(historyFeedback_, {}, false);
        pages_->showPage(expenseHistoryPage_);
        expensesTable_->setFocus();
    });
    const int budgetsTab = tabs_->addTab(makeBudgetsPage(), QIcon::fromTheme(QStringLiteral("wallet.bifold")),
                                         QStringLiteral("Budgets"));
    tabs_->addTab(makeTransactionsPage(), QIcon::fromTheme(QStringLiteral("list.bullet.rectangle")),
                  QStringLiteral("Transactions"));
    auto *expenseButton = navigation->addExpenseButton(expenseSlot);
    connect(expenseButton, &QToolButton::clicked, this, [this, expenseButton] {
        openExpenseSheet(expenseButton);
    });
    connect(addBudgetAction_, &QPushButton::clicked, this, [this, budgetsTab] {
        tabs_->setCurrentIndex(budgetsTab);
        openBudgetEditor(-1);
    });
    connect(tabs_, &QTabWidget::currentChanged, this, [this, homeTab](int tab) {
        if (tab == homeTab) showHome(controller_.screen());
    });
    feedback_ = new QLabel;
    feedback_->setAccessibleDescription(QStringLiteral("Status"));
    feedback_->setWordWrap(true);
    feedback_->hide();
    auto *header = new QHBoxLayout;
    header->setContentsMargins(8, 0, 8, 0);
    auto *pageTitle = makeLabel(tabs_->tabText(homeTab), 28, true);
    connect(tabs_, &QTabWidget::currentChanged, pageTitle, [pageTitle, navigation](int index) {
        pageTitle->setText(navigation->tabText(index));
    });
    header->addWidget(pageTitle);
    header->addStretch();
    newBudgetAction_ = makeButton(QStringLiteral("Add budget"));
    newBudgetAction_->setObjectName(QStringLiteral("newBudgetAction"));
    newBudgetAction_->hide();
    connect(newBudgetAction_, &QPushButton::clicked, this, [this] { openBudgetEditor(-1); });
    connect(tabs_, &QTabWidget::currentChanged, this, [this, budgetsTab](int tab) {
        newBudgetAction_->setVisible(tab == budgetsTab);
    });
    header->addWidget(newBudgetAction_);
    header->addWidget(navigation->makeSettingsButton(controller_), 0, Qt::AlignTop);
    mainLayout->addLayout(header);
    mainLayout->addWidget(feedback_);
    mainLayout->addWidget(tabs_, 1);
    expenseSheet_ = new ExpenseSheet(pages_, makeExpenseForm(), this);
    incomeSetupSheet_ = new ExpenseSheet(pages_, makeIncomeSetupForm(), this,
                                         QStringLiteral("Set up your month"));
    incomeSetupSheet_->setDismissHandler([this] { skipIncomeSetup(); });
    const QSize startupSize(500, 700);
    updateResponsiveLayout(startupSize.width());
    applyAppearance();
#if defined(Q_OS_MACOS) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    if (isWindow()) {
        setWindowFlags(windowFlags() | Qt::ExpandedClientAreaHint | Qt::NoTitleBarBackgroundHint);
        // Initialize the native title bar before setting the full window size.
        create();
    }
#endif
    resize(startupSize);
}

void BudgetView::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if ((event->type() == QEvent::PaletteChange ||
         event->type() == QEvent::ApplicationPaletteChange) &&
        appearancePalette_ != QApplication::palette())
        applyAppearance();
}

void BudgetView::mousePressEvent(QMouseEvent *event) {
#if defined(Q_OS_MACOS) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    auto *handle = windowHandle();
    // With the title bar blended into the window, the empty header sends its clicks to Qt.
    if (event->button() == Qt::LeftButton && handle && !isFullScreen()
        && handle->flags().testFlag(Qt::ExpandedClientAreaHint)
        && event->position().y() < pages_->y() && handle->startSystemMove()) {
        event->accept();
        return;
    }
#endif
    QWidget::mousePressEvent(event);
}

void BudgetView::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    updateResponsiveLayout(event->size().width());
    for (ExpenseSheet *sheet : {expenseSheet_, incomeSetupSheet_}) {
        if (!sheet || !sheet->isVisible()) continue;
        QRect bounds = rect();
        bounds.setTop(pages_->y());
        sheet->setGeometry(bounds);
    }
}

void BudgetView::updateResponsiveLayout(int width) {
    if (!homeColumns_) return;

    const bool compact = width < 660;
    const auto direction = compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
    if (homeColumns_->direction() == direction) return;
    homeColumns_->setDirection(direction);
    homeColumns_->setStretch(0, compact ? 0 : 6);
    homeColumns_->setStretch(1, compact ? 0 : 5);
}

void BudgetView::showScreen(const BudgetScreen &screen) {
    // A refreshed history can put a different expense at the row being edited.
    if (expenseEditorPage_) closeExpenseEditor();
    // Edits and deletes can change which budget a row index refers to.
    if (pages_->currentWidget() == budgetOverviewPage_ || pages_->currentWidget() == budgetEditorPage_) {
        pages_->showPage(mainPage_);
        if (newBudgetAction_->isVisible()) newBudgetAction_->setFocus();
    }
    overviewRow_ = -1;
    editingRow_ = -1;
    budgetOverviewSource_.clear();
    showHome(screen);
    refreshSpending();
    while (auto *item = budgetCards_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    QHash<QString, int> categoryCounts;
    for (const auto &budget : screen.budgets) ++categoryCounts[budget.category.toCaseFolded()];
    for (int row = 0; row < screen.budgets.size(); ++row) {
        const auto &budget = screen.budgets.at(row);
        const bool repeatedCategory = categoryCounts.value(budget.category.toCaseFolded()) > 1;
        budgetCards_->addWidget(makeBudgetCard(budget, row, repeatedCategory));
    }
    expensesTable_->setRowCount(screen.expenses.size());
    QFont amountFont = expensesTable_->font();
    amountFont.setBold(true);
    for (int row = 0; row < screen.expenses.size(); ++row) {
        const ExpenseRow &expense = screen.expenses.at(row);
        // A named expense shows its name; one without a name shows its category, as before
        // names existed. Screen readers hear both.
        const bool named = !expense.name.isEmpty();
        fillRow(expensesTable_, row, {named ? expense.name : expense.category, expense.amount, QString()});
        auto *category = expensesTable_->item(row, 0);
        category->setData(Qt::UserRole, expense.date);
        const QString description = named
            ? QStringLiteral("%1, %2, %3").arg(expense.name, expense.category, expense.date)
            : QStringLiteral("%1, %2").arg(expense.category, expense.date);
        category->setData(Qt::AccessibleTextRole, description);
        category->setToolTip(description);
        auto *amount = expensesTable_->item(row, 1);
        amount->setFont(amountFont);
        amount->setToolTip(expense.amount);
        setExpenseTags(expensesTable_, row, expense);
    }
    historyExpenses_ = screen.expenses;
    rebuildExpenseHistoryDates(screen.expenses);
    rebuildExpenseHistoryFilters(screen.activeBudgetCategories);

    // Rows may have moved or gone, so a delete must not act on a stale highlight. This runs after
    // the refill because shrinking a table makes Qt re-select a row near the current one; clear()
    // drops that current index too, and the selection signals reset the delete actions.
    expensesTable_->selectionModel()->clear();
    budgetsEmpty_->setVisible(screen.budgets.isEmpty());
}

void BudgetView::showMessage(const QString &text, bool isError) {
    if (expenseEditorPage_) {
        setInlineMessage(expenseEditFeedback_, text, isError);
    } else if (pages_->currentWidget() == budgetEditorPage_) {
        setInlineMessage(editorFeedback_, text, isError);
    } else if (pages_->currentWidget() == budgetOverviewPage_) {
        setInlineMessage(overviewFeedback_, text, isError);
    } else if (expenseSheet_->acceptsInput()) {
        setInlineMessage(expenseFeedback_, text, isError);
        expenseSheet_->positionPanel();
    } else if (incomeSetupSheet_->acceptsInput()) {
        setInlineMessage(incomeSetupFeedback_, text, isError);
        incomeSetupSheet_->positionPanel();
    } else if (pages_->currentWidget() == recurringPage_) {
        setInlineMessage(recurringFeedback_, text, isError);
    } else {
        setInlineMessage(pages_->currentWidget() == expenseHistoryPage_ ? historyFeedback_ : feedback_,
                         text, isError);
    }
}

void BudgetView::askDeleteConfirmation(const QString &message) {
    // Queued so the controller's requestDelete has returned before the box's event loop starts.
    QMetaObject::invokeMethod(this, [this, message] { showDeleteConfirmation(message); },
                              Qt::QueuedConnection);
}

void BudgetView::showDeleteConfirmation(const QString &message) {
    const bool remove = confirmDeletion(this, QStringLiteral("Confirm delete"), message,
                                        QStringLiteral("Delete"));
    controller_.resolveDelete(remove ? DeleteChoice::Delete : DeleteChoice::Cancel);
}
