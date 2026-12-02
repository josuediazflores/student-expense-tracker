// Budgets: the list, a budget's overview and editor, and the monthly plan.
#include "BudgetView.h"

#include "BudgetPageStack.h"
#include "BudgetsPage.h"
#include "ExpenseSheet.h"
#include "HomePage.h"
#include "Theme.h"

QWidget *BudgetView::makeBudgetOverviewPage() {
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("budgetOverviewPage"));
    auto *layout = makePageLayout(page);

    budgetOverviewBack_ = makeButton(QStringLiteral("← Home"));
    budgetOverviewBack_->setObjectName(QStringLiteral("budgetOverviewBack"));
    budgetOverviewBack_->setAccessibleName(QStringLiteral("Back to Home"));
    budgetOverviewBack_->setFlat(true);
    layout->addWidget(budgetOverviewBack_, 0, Qt::AlignLeft);
    connect(budgetOverviewBack_, &QPushButton::clicked, this, &BudgetView::closeBudgetOverview);
    auto *backShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), page);
    backShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(backShortcut, &QShortcut::activated, this, &BudgetView::closeBudgetOverview);

    auto *heading = new QVBoxLayout;
    heading->setSpacing(4);
    budgetOverviewTitle_ = makeLabel(QString(), 23, true);
    budgetOverviewTitle_->setObjectName(QStringLiteral("budgetOverviewTitle"));
    budgetOverviewTitle_->setTextFormat(Qt::PlainText);
    budgetOverviewTitle_->setWordWrap(true);
    heading->addWidget(budgetOverviewTitle_);
    budgetOverviewPeriod_ = makeLabel(QString(), 11, false, true);
    budgetOverviewPeriod_->setWordWrap(true);
    heading->addWidget(budgetOverviewPeriod_);
    layout->addLayout(heading);

    auto *summary = new QWidget;
    summary->setObjectName(QStringLiteral("budgetOverviewSummary"));
    auto *amounts = new QVBoxLayout(summary);
    amounts->setContentsMargins(18, 14, 18, 14);
    amounts->setSpacing(8);
    amounts->addWidget(makeLabel(QStringLiteral("Budget amount"), 12, true));
    budgetOverviewAmount_ = makeLabel(QString(), 30, true);
    budgetOverviewAmount_->setObjectName(QStringLiteral("budgetOverviewAmount"));
    budgetOverviewAmount_->setWordWrap(true);
    amounts->addWidget(budgetOverviewAmount_);

    auto *totals = new QHBoxLayout;
    budgetOverviewSpent_ = makeLabel(QString(), 12, true);
    budgetOverviewSpent_->setObjectName(QStringLiteral("budgetOverviewSpent"));
    budgetOverviewSpent_->setWordWrap(true);
    totals->addWidget(budgetOverviewSpent_);
    budgetOverviewBalance_ = makeLabel(QString(), 12, true);
    budgetOverviewBalance_->setWordWrap(true);
    budgetOverviewBalance_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    totals->addWidget(budgetOverviewBalance_);
    amounts->addLayout(totals);
    layout->addWidget(summary);

    budgetManagement_ = new QWidget;
    auto *actions = new QHBoxLayout(budgetManagement_);
    actions->setContentsMargins(0, 0, 0, 0);
    editBudgetAction_ = makeButton(QStringLiteral("Edit budget"));
    auto *remove = makeButton(QStringLiteral("Delete budget"));
    remove->setProperty("destructive", true);
    actions->addWidget(editBudgetAction_);
    actions->addWidget(remove);
    connect(editBudgetAction_, &QPushButton::clicked, this, [this] { openBudgetEditor(overviewRow_); });
    connect(remove, &QPushButton::clicked, this, [this] { controller_.requestDeleteBudget(overviewRow_); });
    layout->addWidget(budgetManagement_);
    overviewFeedback_ = makeLabel(QString(), 12);
    overviewFeedback_->setWordWrap(true);
    overviewFeedback_->hide();
    layout->addWidget(overviewFeedback_);

    layout->addWidget(makeLabel(QStringLiteral("Transactions"), 17, true));
    budgetOverviewTransactions_ = makeTable(
        {QStringLiteral("Date"), QStringLiteral("Amount"), QStringLiteral("Tags")});
    budgetOverviewTransactions_->setObjectName(QStringLiteral("budgetOverviewTransactions"));
    budgetOverviewTransactions_->setAccessibleName(QStringLiteral("Budget transactions"));
    budgetOverviewTransactions_->setAccessibleDescription(QStringLiteral("Newest first."));
    budgetOverviewTransactions_->setSelectionMode(QAbstractItemView::NoSelection);
    alignColumns(budgetOverviewTransactions_, {1});
    auto *columns = budgetOverviewTransactions_->horizontalHeader();
    columns->setMinimumSectionSize(0);
    columns->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    columns->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    columns->moveSection(2, 1);
    budgetOverviewEmpty_ = makeEmptyState(budgetOverviewTransactions_,
        QStringLiteral("No transactions yet"),
        QStringLiteral("Expenses must match the category and dates."));
    layout->addWidget(budgetOverviewTransactions_, 1);
    return page;
}

void BudgetView::openBudgetOverview(int row, QPushButton *source, bool fromBudgets) {
    const auto budget = controller_.budgetDetails(row);
    if (!budget) return;

    overviewRow_ = row;
    budgetManagement_->setVisible(fromBudgets);
    budgetOverviewBack_->setText(fromBudgets ? QStringLiteral("← Budgets") : QStringLiteral("← Home"));
    budgetOverviewBack_->setAccessibleName(fromBudgets ? QStringLiteral("Back to Budgets")
                                                 : QStringLiteral("Back to Home"));
    setInlineMessage(overviewFeedback_, {}, false);
    budgetOverviewSource_ = source;
    budgetOverviewTitle_->setText(budget->category);
    budgetOverviewPeriod_->setText(fromBudgets ? QStringLiteral("%1 · %2 planned per day")
                                               .arg(budget->period, budget->plannedPerDay)
                                         : budget->period);
    budgetOverviewAmount_->setText(budget->totalBudget);
    budgetOverviewSpent_->setText(QStringLiteral("%1 spent").arg(budget->totalSpent));
    budgetOverviewBalance_->setText(budget->balance);
    budgetOverviewBalance_->setProperty("negative", budget->overBudget);
    budgetOverviewBalance_->style()->unpolish(budgetOverviewBalance_);
    budgetOverviewBalance_->style()->polish(budgetOverviewBalance_);
    fillDatedExpenses(budgetOverviewTransactions_, budget->expenses);
    budgetOverviewEmpty_->setVisible(budget->expenses.isEmpty());
    pages_->showPage(budgetOverviewPage_, fromBudgets ? kBudgetEntranceDuration : kNavigationFadeDuration);
    budgetOverviewTransactions_->scrollToTop();
    budgetOverviewBack_->setFocus();
}

void BudgetView::closeBudgetOverview() {
    pages_->showPage(mainPage_);
    if (budgetOverviewSource_) budgetOverviewSource_->setFocus();
    budgetOverviewSource_.clear();
    overviewRow_ = -1;
}

QWidget *BudgetView::makeBudgetsPage() {
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("budgetsScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    // Fade only the visible list. Cards stay clickable and keep their scroll position.
    auto *opacity = new QGraphicsOpacityEffect(scroll);
    opacity->setEnabled(false);
    scroll->viewport()->setGraphicsEffect(opacity);
    auto *entrance = new QPropertyAnimation(opacity, "opacity", scroll);
    entrance->setDuration(kBudgetEntranceDuration);
    entrance->setStartValue(0.15);
    entrance->setEndValue(1.0);
    entrance->setEasingCurve(QEasingCurve::OutQuad);
    connect(entrance, &QAbstractAnimation::stateChanged, opacity,
            [opacity](QAbstractAnimation::State state) {
                opacity->setEnabled(state == QAbstractAnimation::Running);
            });
    connect(tabs_, &QTabWidget::currentChanged, scroll, [this, scroll, entrance](int tab) {
        entrance->stop();
        if (tabs_->widget(tab) == scroll && scroll->isVisible() &&
            navigationSettings().value(kAnimateTabChanges, true).toBool() &&
            allowsNavigationAnimation(*scroll))
            entrance->start();
    });
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("budgetsPage"));
    auto *layout = makePageLayout(page);
    layout->setSizeConstraint(QLayout::SetMinimumSize);
    layout->setSpacing(12);
    layout->addWidget(makeMonthlyMoneyCard());
    budgetCards_ = new QVBoxLayout;
    budgetCards_->setSpacing(12);
    layout->addLayout(budgetCards_);
    budgetsEmpty_ = new QWidget;
    budgetsEmpty_->setProperty("pageCard", true);
    auto *empty = new QVBoxLayout(budgetsEmpty_);
    empty->setContentsMargins(20, 20, 20, 20);
    empty->addWidget(makeLabel(QStringLiteral("No budgets yet"), 17, true));
    auto *hint = makeLabel(QStringLiteral("Choose Add budget to set a spending limit."), 12, false, true);
    hint->setWordWrap(true);
    empty->addWidget(hint);
    layout->addWidget(budgetsEmpty_);
    layout->addStretch();
    scroll->setWidget(page);
    return scroll;
}

QPushButton *BudgetView::makeBudgetCard(const BudgetRow &budget, int row, bool showPeriod) {
    auto *card = new BudgetCard;
    card->setObjectName(QStringLiteral("budgetCard"));
    card->setFocusPolicy(Qt::StrongFocus);
    card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    card->setCursor(Qt::PointingHandCursor);
    card->setAccessibleName(budget.category);
    const QString spending = QStringLiteral("%1 of %2 spent").arg(budget.spent, budget.total);
    card->setAccessibleDescription(QStringLiteral("%1. %2. %3. Open budget details.")
                                       .arg(budget.balance, spending, budget.period));
    auto *content = new QVBoxLayout(card);
    content->setContentsMargins(17, 13, 17, 14);
    content->setSpacing(7);
    auto *heading = new QHBoxLayout;
    heading->setSpacing(9);
    auto *glyph = new CategoryGlyph;
    glyph->setIcon(category_->itemIcon(category_->findText(budget.category)));
    heading->addWidget(glyph);
    auto *title = makeLabel(budget.category, 15, true);
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);
    heading->addWidget(title, 1);
    heading->addWidget(makeLabel(QStringLiteral("›"), 20, false, true));
    content->addLayout(heading);
    if (showPeriod) content->addWidget(makeLabel(budget.period, 11, false, true));
    auto *balance = makeLabel(budget.balance, 24, true);
    balance->setWordWrap(true);
    balance->setProperty("negative", budget.overBudget);
    balance->setProperty("warning", budget.nearLimit);
    content->addWidget(balance);
    auto *progress = makeSpendingProgress(QStringLiteral("%1 budget used").arg(budget.category), 7);
    progress->setValue(budget.spendingPercent);
    progress->setProperty("negative", budget.overBudget);
    progress->setProperty("warning", budget.nearLimit);
    content->addWidget(progress);
    auto *caption = makeLabel(spending, 12, false, true);
    caption->setWordWrap(true);
    content->addWidget(caption);
    for (auto *child : card->findChildren<QWidget *>())
        child->setAttribute(Qt::WA_TransparentForMouseEvents);
    connect(card, &QPushButton::clicked, this, [this, card, row] { openBudgetOverview(row, card, true); });
    return card;
}

QWidget *BudgetView::makeBudgetEditor() {
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("budgetEditor"));
    auto *layout = makePageLayout(page);
    auto *cancel = makeButton(QStringLiteral("Cancel"));
    cancel->setProperty("pageBack", true);
    layout->addWidget(cancel, 0, Qt::AlignLeft);
    connect(cancel, &QPushButton::clicked, this, &BudgetView::cancelBudgetEditor);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), page);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &BudgetView::cancelBudgetEditor);
    editorTitle_ = makeLabel(QString(), 23, true);
    layout->addWidget(editorTitle_);
    auto *box = new QWidget;
    box->setProperty("pageCard", true);
    auto *fields = new QVBoxLayout(box);
    fields->setContentsMargins(16, 16, 16, 16);
    fields->setSpacing(12);
    auto *form = makeForm();
    category_ = makeCategoryPicker();
    budgetAmount_ = new QLineEdit;
    budgetAmount_->setProperty("amountField", true);
    budgetAmount_->setPlaceholderText(QStringLiteral("250.00"));
    startDate_ = makeDateEdit(QDate::currentDate());
    endDate_ = makeDateEdit(QDate::currentDate().addMonths(1));
    addField(form, QStringLiteral("Category"), category_);
    addField(form, QStringLiteral("Amount ($)"), budgetAmount_);
    addField(form, QStringLiteral("Start date"), startDate_);
    addField(form, QStringLiteral("End date"), endDate_);
    fields->addLayout(form);
    editorFeedback_ = makeLabel(QString(), 12);
    editorFeedback_->setWordWrap(true);
    fields->addWidget(editorFeedback_);
    saveBudgetAction_ = makeButton(QString(), true);
    fields->addWidget(saveBudgetAction_);
    connect(saveBudgetAction_, &QPushButton::clicked, this, &BudgetView::saveBudget);
    layout->addWidget(box);
    layout->addStretch();
    return page;
}

void BudgetView::openBudgetEditor(int row) {
    const auto form = controller_.budgetForm(row);
    if (row >= 0 && !form) return;
    editingRow_ = row;
    // Some older files have a category outside the current picker.
    const int previous = category_->findData(true);
    if (previous >= 0) category_->removeItem(previous);
    if (form && category_->findText(form->category) < 0)
        category_->addItem(form->category, true);
    category_->setCurrentIndex(form ? category_->findText(form->category) : 0);
    budgetAmount_->setText(form ? form->amount : QString());
    const QDate today = QDate::currentDate();
    startDate_->setDate(form ? form->startDate : today);
    endDate_->setDate(form ? form->endDate : today.addMonths(1));
    editorTitle_->setText(form ? QStringLiteral("Edit budget") : QStringLiteral("Add budget"));
    saveBudgetAction_->setText(form ? QStringLiteral("Save changes") : QStringLiteral("Add budget"));
    setInlineMessage(editorFeedback_, {}, false);
    pages_->showPage(budgetEditorPage_);
    budgetAmount_->setFocus();
    budgetAmount_->selectAll();
}

void BudgetView::cancelBudgetEditor() {
    if (editingRow_ >= 0) {
        pages_->showPage(budgetOverviewPage_);
        editBudgetAction_->setFocus();
    } else {
        pages_->showPage(mainPage_);
        newBudgetAction_->setFocus();
    }
    editingRow_ = -1;
}

void BudgetView::saveBudget() {
    if (editingRow_ < 0)
        controller_.createBudget(category_->currentText(), budgetAmount_->text(),
                                 startDate_->date(), endDate_->date());
    else
        controller_.updateBudget(editingRow_, category_->currentText(), budgetAmount_->text(),
                                 startDate_->date(), endDate_->date());
}

QWidget *BudgetView::makeMonthlyMoneyCard() {
    auto *card = new QWidget;
    card->setObjectName(QStringLiteral("monthlyMoney"));
    card->setProperty("pageCard", true);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 12, 16, 14);
    layout->setSpacing(4);
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Monthly plan"), 17, true), 1);
    monthlyMoneyAction_ = new QPushButton;
    monthlyMoneyAction_->setObjectName(QStringLiteral("monthlyMoneyAction"));
    monthlyMoneyAction_->setFlat(true);
    connect(monthlyMoneyAction_, &QPushButton::clicked, this, &BudgetView::openRecurringPage);
    heading->addWidget(monthlyMoneyAction_);
    layout->addLayout(heading);
    monthlyTotals_ = makeLabel(QString(), 12);
    monthlyTotals_->setTextFormat(Qt::PlainText);
    monthlyTotals_->setWordWrap(true);
    layout->addWidget(monthlyTotals_);
    leftAfterBills_ = makeLabel(QString(), 20, true);
    leftAfterBills_->setObjectName(QStringLiteral("leftAfterBills"));
    leftAfterBills_->setWordWrap(true);
    layout->addWidget(leftAfterBills_);
    leftThisMonth_ = makeLabel(QString(), 11, false, true);
    leftThisMonth_->setObjectName(QStringLiteral("leftThisMonth"));
    leftThisMonth_->setWordWrap(true);
    layout->addWidget(leftThisMonth_);
    monthlyMoneyHint_ = makeLabel(QStringLiteral("Add your income and fixed bills to see what "
                                                 "is left each month. On an allowance? Add just "
                                                 "your bills."), 12, false, true);
    monthlyMoneyHint_->setWordWrap(true);
    layout->addWidget(monthlyMoneyHint_);
    return card;
}

QWidget *BudgetView::makeIncomeSetupForm() {
    auto *box = new QWidget;
    box->setObjectName(QStringLiteral("incomeSetupForm"));
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(18, 14, 18, 18);
    layout->setSpacing(12);
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Set up your month"), 20, true), 1);
    auto *skip = makeButton(QStringLiteral("Skip for now"));
    skip->setObjectName(QStringLiteral("skipIncomeSetup"));
    skip->setFlat(true);
    skip->setAutoDefault(false);
    connect(skip, &QPushButton::clicked, this, &BudgetView::skipIncomeSetup);
    heading->addWidget(skip);
    layout->addLayout(heading);
    auto *intro = makeLabel(QStringLiteral("Add what comes in and the bills that go out every "
                                           "month, and Budgets will show what is left. Both "
                                           "are optional."), 12, false, true);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    incomeSetupForm_ = new IncomePlanForm;
    layout->addWidget(incomeSetupForm_);
    incomeSetupFeedback_ = makeLabel(QString(), 11);
    incomeSetupFeedback_->setAccessibleDescription(QStringLiteral("Setup status"));
    incomeSetupFeedback_->setWordWrap(true);
    incomeSetupFeedback_->hide();
    layout->addWidget(incomeSetupFeedback_);
    auto *save = makeButton(QStringLiteral("Save"), true);
    save->setObjectName(QStringLiteral("saveIncomeSetup"));
    save->setMinimumHeight(44);
    connect(save, &QPushButton::clicked, this, &BudgetView::saveIncomeSetup);
    connect(incomeSetupForm_->incomeField(), &QLineEdit::returnPressed, this,
            &BudgetView::saveIncomeSetup);
    layout->addWidget(save);
    return box;
}

void BudgetView::askIncomeSetup() {
    // Queued: loadSaved runs before the window is shown, and the sheet needs its size.
    QMetaObject::invokeMethod(this, [this] { openIncomeSetup(); }, Qt::QueuedConnection);
}

void BudgetView::openIncomeSetup() {
    // Suggested names cost nothing: a bill left without an amount is not saved.
    incomeSetupForm_->setForm({QString(),
                               {{QStringLiteral("Rent"), QString()},
                                {QStringLiteral("Utilities"), QString()},
                                {QStringLiteral("Phone"), QString()}}});
    setInlineMessage(incomeSetupFeedback_, {}, false);
    QRect bounds = rect();
    bounds.setTop(pages_->y());
    incomeSetupSheet_->setGeometry(bounds);
    incomeSetupSheet_->open(this, incomeSetupForm_->incomeField());
}

void BudgetView::saveIncomeSetup() {
    if (!incomeSetupSheet_->acceptsInput()) return;
    if (controller_.saveIncomePlan(incomeSetupForm_->incomeText(), incomeSetupForm_->bills())) {
        setInlineMessage(feedback_, incomeSetupFeedback_->text(), false);
        incomeSetupSheet_->dismiss();
    } else {
        incomeSetupForm_->incomeField()->setFocus();
    }
}

void BudgetView::skipIncomeSetup() {
    if (!incomeSetupSheet_->acceptsInput()) return;
    // A failed save leaves the sheet open with the error, so the answer is not lost.
    if (controller_.skipIncomeSetup()) {
        setInlineMessage(feedback_, incomeSetupFeedback_->text(), false);
        incomeSetupSheet_->dismiss();
    }
}

QWidget *BudgetView::makeRecurringPage() {
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("recurringScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("recurringPage"));
    auto *layout = makePageLayout(page);

    auto *back = makeButton(QStringLiteral("← Budgets"));
    back->setProperty("pageBack", true);
    back->setAccessibleName(QStringLiteral("Back to Budgets"));
    back->setFlat(true);
    layout->addWidget(back, 0, Qt::AlignLeft);
    connect(back, &QPushButton::clicked, this, &BudgetView::closeRecurringPage);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), scroll);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &BudgetView::closeRecurringPage);

    auto *heading = new QVBoxLayout;
    heading->setSpacing(4);
    heading->addWidget(makeLabel(QStringLiteral("Income & bills"), 23, true));
    auto *subtitle = makeLabel(QStringLiteral("Amounts per month. Budgets subtracts the "
                                              "bills from your income."), 11, false, true);
    subtitle->setWordWrap(true);
    heading->addWidget(subtitle);
    layout->addLayout(heading);

    auto *box = new QWidget;
    box->setProperty("pageCard", true);
    auto *fields = new QVBoxLayout(box);
    fields->setContentsMargins(16, 16, 16, 16);
    fields->setSpacing(12);
    recurringForm_ = new IncomePlanForm;
    fields->addWidget(recurringForm_);
    recurringFeedback_ = makeLabel(QString(), 12);
    recurringFeedback_->setAccessibleDescription(QStringLiteral("Status"));
    recurringFeedback_->setWordWrap(true);
    recurringFeedback_->hide();
    fields->addWidget(recurringFeedback_);
    auto *save = makeButton(QStringLiteral("Save changes"), true);
    save->setObjectName(QStringLiteral("saveRecurring"));
    save->setMinimumHeight(44);
    connect(save, &QPushButton::clicked, this, &BudgetView::saveRecurring);
    connect(recurringForm_->incomeField(), &QLineEdit::returnPressed, this,
            &BudgetView::saveRecurring);
    fields->addWidget(save);
    layout->addWidget(box);
    layout->addStretch();
    scroll->setWidget(page);
    return scroll;
}

void BudgetView::openRecurringPage() {
    recurringForm_->setForm(controller_.incomeForm());
    setInlineMessage(recurringFeedback_, {}, false);
    pages_->showPage(recurringPage_);
    recurringForm_->incomeField()->setFocus();
    recurringForm_->incomeField()->selectAll();
}

void BudgetView::closeRecurringPage() {
    pages_->showPage(mainPage_);
    monthlyMoneyAction_->setFocus();
}

void BudgetView::saveRecurring() {
    if (controller_.saveIncomePlan(recurringForm_->incomeText(), recurringForm_->bills())) {
        setInlineMessage(feedback_, recurringFeedback_->text(), false);
        closeRecurringPage();
    }
}

void BudgetView::askBudgetConflict(const QString &message) {
    // Queued so the controller's createBudget has returned before the box's event loop starts.
    QMetaObject::invokeMethod(this, [this, message] { showBudgetConflict(message); },
                              Qt::QueuedConnection);
}

void BudgetView::showBudgetConflict(const QString &message) {
    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(QStringLiteral("Budget already exists"));
    box.setText(message);
    QPushButton *update = box.addButton(QStringLiteral("Update existing budget"), QMessageBox::AcceptRole);
    QPushButton *another = box.addButton(QStringLiteral("Choose another category"), QMessageBox::ActionRole);
    QPushButton *cancel = box.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(update);
    box.setEscapeButton(cancel);
    box.exec();

    // Closing the box without a button counts as Cancel.
    const QAbstractButton *clicked = box.clickedButton();
    if (clicked == update) {
        controller_.resolveBudgetConflict(ConflictChoice::UpdateExisting);
    } else if (clicked == another) {
        controller_.resolveBudgetConflict(ConflictChoice::ChooseAnotherCategory);
        category_->setFocus();
    } else {
        controller_.resolveBudgetConflict(ConflictChoice::Cancel);
    }
}
