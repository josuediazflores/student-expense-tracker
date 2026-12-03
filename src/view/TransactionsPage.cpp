// Expense history: the list, its filters, and the expense editor.
#include "BudgetView.h"
#include "TransactionsPage.h"

#include "BudgetPageStack.h"
#include "BudgetsPage.h"
#include "ExpenseSheet.h"
#include "Theme.h"

QWidget *BudgetView::makeExpenseHistoryPage() {
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("expenseHistoryPage"));
    auto *layout = makePageLayout(page);

    auto *back = makeButton(QStringLiteral("← Home"));
    back->setProperty("pageBack", true);
    back->setAccessibleName(QStringLiteral("Back to Home"));
    back->setFlat(true);
    layout->addWidget(back, 0, Qt::AlignLeft);
    connect(back, &QPushButton::clicked, this, &BudgetView::closeExpenseHistory);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), page);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &BudgetView::closeExpenseHistory);

    auto *historyBox = new QWidget;
    historyBox->setProperty("pageCard", true);
    auto *history = new QVBoxLayout(historyBox);
    history->setContentsMargins(15, 12, 15, 12);
    history->setSpacing(6);
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Expense history"), 20, true), 1);
    historyFiltersButton_ = makeButton(QStringLiteral("Filters"));
    historyFiltersButton_->setObjectName(QStringLiteral("historyFiltersButton"));
    heading->addWidget(historyFiltersButton_);
    history->addLayout(heading);
    auto *filters = makeHistoryFiltersDialog(page);
    connect(historyFiltersButton_, &QPushButton::clicked, filters, &QDialog::open);
    auto *hint = makeLabel(QStringLiteral("Select an expense to edit or delete it."), 11, false, true);
    hint->setWordWrap(true);
    history->addWidget(hint);
    auto *editExpense = makeButton(QStringLiteral("Edit expense"));
    editExpense->setObjectName(QStringLiteral("editExpenseAction"));
    editExpense->setEnabled(false);
    auto *deleteExpense = makeButton(QStringLiteral("Delete expense"));
    deleteExpense->setObjectName(QStringLiteral("deleteExpenseAction"));
    deleteExpense->setProperty("destructive", true);
    deleteExpense->setEnabled(false);
    auto *actions = new QHBoxLayout;
    actions->addWidget(editExpense);
    actions->addWidget(deleteExpense);
    history->addLayout(actions);
    connect(editExpense, &QPushButton::clicked, this, &BudgetView::editSelectedExpense);
    connect(deleteExpense, &QPushButton::clicked, this, [this] {
        controller_.requestDeleteExpense(selectedRow(expensesTable_));
    });

    expensesTable_ = makeTable(
        {QStringLiteral("Category and date"), QStringLiteral("Amount"), QStringLiteral("Tags")});
    expensesTable_->setObjectName(QStringLiteral("expenseHistory"));
    expensesTable_->setAccessibleName(QStringLiteral("Expense history"));
    expensesTable_->horizontalHeader()->hide();
    expensesTable_->horizontalHeader()->setMinimumSectionSize(0);
    expensesTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    expensesTable_->verticalHeader()->setDefaultSectionSize(kExpenseHistoryRowHeight);
    alignColumns(expensesTable_, {1});
    expensesTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    expensesTable_->horizontalHeader()->moveSection(2, 1);
    expensesTable_->setItemDelegateForColumn(0, new ExpenseHistoryDelegate(expensesTable_));
    expensesEmpty_ = makeEmptyState(expensesTable_, QStringLiteral("No expenses yet"),
                                    QStringLiteral("Save an expense to see it here."));
    history->addWidget(expensesTable_, 1);
    connect(expensesTable_, &QTableWidget::itemSelectionChanged, this,
            [this, editExpense, deleteExpense] {
                const bool selected = selectedRow(expensesTable_) >= 0;
                editExpense->setEnabled(selected);
                deleteExpense->setEnabled(selected);
            });
    connect(expensesTable_, &QTableWidget::cellDoubleClicked, this, &BudgetView::editSelectedExpense);
    layout->addWidget(historyBox, 1);
    historyFeedback_ = new QLabel;
    historyFeedback_->setAccessibleDescription(QStringLiteral("Status"));
    historyFeedback_->setWordWrap(true);
    historyFeedback_->hide();
    layout->addWidget(historyFeedback_);
    QWidget::setTabOrder(back, expensesTable_);
    QWidget::setTabOrder(expensesTable_, editExpense);
    QWidget::setTabOrder(editExpense, deleteExpense);
    return page;
}

QDialog *BudgetView::makeHistoryFiltersDialog(QWidget *parent) {
    auto *dialog = new QDialog(parent);
    dialog->setWindowTitle(QStringLiteral("Filters"));
    dialog->setWindowModality(Qt::WindowModal);
    auto *layout = new QVBoxLayout(dialog);
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *body = new QWidget;
    auto *fields = new QVBoxLayout(body);
    fields->setContentsMargins(12, 8, 12, 8);
    fields->setSpacing(10);
    fields->addWidget(makeLabel(QStringLiteral("Tags"), 12, true));
    historyTagSearch_ = new QLineEdit;
    historyTagSearch_->setObjectName(QStringLiteral("expenseHistoryTagSearch"));
    historyTagSearch_->setAccessibleName(QStringLiteral("Search expense tags"));
    historyTagSearch_->setAccessibleDescription(
        QStringLiteral("Search expenses by tag. Matching is case-insensitive."));
    historyTagSearch_->setPlaceholderText(QStringLiteral("Search tags"));
    historyTagSearch_->setClearButtonEnabled(true);
    fields->addWidget(historyTagSearch_);
    auto *amountFilters = new QHBoxLayout;
    const auto addAmountFilter = [amountFilters](const QString &labelText, const QString &name,
                                                 const QString &accessibleName,
                                                 const QString &placeholder) {
        auto *field = new QWidget;
        auto *fieldLayout = new QVBoxLayout(field);
        fieldLayout->setContentsMargins(0, 0, 0, 0);
        fieldLayout->setSpacing(2);
        fieldLayout->addWidget(makeLabel(labelText, 10, false, true));
        auto *input = new QLineEdit;
        input->setObjectName(name);
        input->setAccessibleName(accessibleName);
        input->setPlaceholderText(placeholder);
        fieldLayout->addWidget(input);
        amountFilters->addWidget(field);
        return input;
    };
    historyMinAmount_ = addAmountFilter(QStringLiteral("Min amount"), QStringLiteral("expenseMinAmount"),
                                        QStringLiteral("Minimum expense amount"), QStringLiteral("No minimum"));
    historyMaxAmount_ = addAmountFilter(QStringLiteral("Max amount"), QStringLiteral("expenseMaxAmount"),
                                        QStringLiteral("Maximum expense amount"), QStringLiteral("No maximum"));
    historyAmountFeedback_ = makeLabel(QString(), 11);
    historyAmountFeedback_->setAccessibleDescription(QStringLiteral("Amount filter validation message"));
    historyAmountFeedback_->setWordWrap(true);
    historyAmountFeedback_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    historyAmountFeedback_->setToolTip(QStringLiteral("Amount filter validation message"));
    fields->addLayout(amountFilters);
    fields->addWidget(historyAmountFeedback_);
    auto *dateHeading = new QHBoxLayout;
    dateHeading->addWidget(makeLabel(QStringLiteral("Date"), 12, true), 1);
    auto *resetDates = makeButton(QStringLiteral("Reset dates"));
    resetDates->setObjectName(QStringLiteral("resetExpenseHistoryDates"));
    resetDates->setAccessibleName(QStringLiteral("Reset date filters"));
    dateHeading->addWidget(resetDates);
    fields->addLayout(dateHeading);
    auto *dateFilters = new QFormLayout;
    dateFilters->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    const auto addDateFilter = [dateFilters](const QString &labelText, const QString &name,
                                             const QString &accessibleName) {
        auto *combo = new QComboBox;
        combo->setObjectName(name);
        combo->setAccessibleName(accessibleName);
        combo->setMinimumHeight(34);
        dateFilters->addRow(labelText, combo);
        return combo;
    };
    historyYearFilter_ =
        addDateFilter(QStringLiteral("Year"), QStringLiteral("expenseHistoryYear"),
                      QStringLiteral("Filter by year"));
    historyMonthFilter_ =
        addDateFilter(QStringLiteral("Month"), QStringLiteral("expenseHistoryMonth"),
                      QStringLiteral("Filter by month"));
    historyDayFilter_ =
        addDateFilter(QStringLiteral("Day"), QStringLiteral("expenseHistoryDay"),
                      QStringLiteral("Filter by day"));
    historyYearFilter_->addItem(QStringLiteral("Any year"), 0);
    historyMonthFilter_->addItem(QStringLiteral("Any month"), 0);
    historyDayFilter_->addItem(QStringLiteral("Any day"), 0);
    for (int month = 1; month <= 12; ++month)
        historyMonthFilter_->addItem(QLocale().monthName(month, QLocale::LongFormat), month);
    for (int day = 1; day <= 31; ++day)
        historyDayFilter_->addItem(QString::number(day), day);
    fields->addLayout(dateFilters);
    auto *filterHeading = new QHBoxLayout;
    filterHeading->addWidget(makeLabel(QStringLiteral("Categories"), 12, true), 1);
    historyToggleAllCategories_ = makeButton(QStringLiteral("Deselect all"));
    historyToggleAllCategories_->setObjectName(QStringLiteral("toggleAllExpenseCategories"));
    filterHeading->addWidget(historyToggleAllCategories_);
    fields->addLayout(filterHeading);
    historyCategoryFilters_ = new QGridLayout;
    historyCategoryFilters_->setContentsMargins(0, 0, 0, 0);
    historyCategoryFilters_->setHorizontalSpacing(12);
    historyCategoryFilters_->setVerticalSpacing(4);
    fields->addLayout(historyCategoryFilters_);
    connect(historyTagSearch_, &QLineEdit::textChanged, this,
            [this] { refreshExpenseHistoryFilters(); });
    connect(historyMinAmount_, &QLineEdit::textChanged, this,
            [this] { refreshExpenseHistoryFilters(); });
    connect(historyMaxAmount_, &QLineEdit::textChanged, this,
            [this] { refreshExpenseHistoryFilters(); });
    connect(historyYearFilter_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this] { refreshExpenseHistoryFilters(); });
    connect(historyMonthFilter_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this] { refreshExpenseHistoryFilters(); });
    connect(historyDayFilter_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this] { refreshExpenseHistoryFilters(); });
    connect(resetDates, &QPushButton::clicked, this, [this] {
        const QSignalBlocker yearBlocker(historyYearFilter_);
        const QSignalBlocker monthBlocker(historyMonthFilter_);
        const QSignalBlocker dayBlocker(historyDayFilter_);
        historyYearFilter_->setCurrentIndex(0);
        historyMonthFilter_->setCurrentIndex(0);
        historyDayFilter_->setCurrentIndex(0);
        refreshExpenseHistoryFilters();
    });
    connect(historyToggleAllCategories_, &QPushButton::clicked, this, [this] {
        const bool anyUnchecked = std::any_of(
            historyCategoryChecks_.cbegin(), historyCategoryChecks_.cend(),
            [](QCheckBox *check) { return !check->isChecked(); });
        for (QCheckBox *check : historyCategoryChecks_) {
            const QSignalBlocker blocker(check);
            check->setChecked(anyUnchecked);
        }
        updateExpenseHistoryFilterButton();
        refreshExpenseHistoryFilters();
    });
    fields->addStretch();
    scroll->setWidget(body);
    layout->addWidget(scroll, 1);
    showHistoryResults_ = makeButton(QStringLiteral("Show transactions"), true);
    showHistoryResults_->setObjectName(QStringLiteral("showHistoryResults"));
    showHistoryResults_->setMinimumHeight(40);
    layout->addWidget(showHistoryResults_);
    connect(showHistoryResults_, &QPushButton::clicked, dialog, &QDialog::accept);
    dialog->resize(370, 560);
    return dialog;
}

void BudgetView::closeExpenseHistory() {
    pages_->showPage(mainPage_);
    recentExpensesAction_->setFocus();
}

void BudgetView::rebuildExpenseHistoryFilters(const QStringList &activeCategories) {
    QHash<QString, bool> selectedCategories;
    for (auto it = historyCategoryChecks_.cbegin(); it != historyCategoryChecks_.cend(); ++it)
        selectedCategories.insert(it.key(), it.value()->isChecked());
    const bool showUncategorized = !historyUncategorizedCheck_ ||
                                   historyUncategorizedCheck_->isChecked();
    const bool showNoActiveBudget = !historyNoActiveBudgetCheck_ ||
                                    historyNoActiveBudgetCheck_->isChecked();

    while (QLayoutItem *item = historyCategoryFilters_->takeAt(0)) {
        if (QWidget *widget = item->widget()) delete widget;
        delete item;
    }
    historyCategoryChecks_.clear();
    historyActiveCategories_.clear();
    for (const QString &category : activeCategories)
        if (!historyActiveCategories_.contains(category, Qt::CaseInsensitive))
            historyActiveCategories_.append(category);

    auto addFilter = [this](const QString &label, const QString &key, int index, bool checked) {
        auto *check = new QCheckBox(QString(label).replace(QLatin1Char('&'), QStringLiteral("&&")));
        check->setObjectName(QStringLiteral("expenseCategoryFilter"));
        check->setAccessibleName(label);
        check->setChecked(checked);
        historyCategoryFilters_->addWidget(check, index / 2, index % 2);
        connect(check, &QCheckBox::toggled, this,
                [this] {
                    updateExpenseHistoryFilterButton();
                    refreshExpenseHistoryFilters();
                });
        historyCategoryChecks_.insert(key, check);
    };

    int index = 0;
    for (const QString &category : historyActiveCategories_) {
        const QString key = QStringLiteral("category:") + category.toCaseFolded();
        addFilter(category, key, index++, selectedCategories.value(key, true));
    }
    addFilter(QStringLiteral("Uncategorized"), QStringLiteral("special:uncategorized"), index++,
              showUncategorized);
    historyUncategorizedCheck_ = historyCategoryChecks_.value(QStringLiteral("special:uncategorized"));
    addFilter(QStringLiteral("No active budget"), QStringLiteral("special:no-active-budget"), index,
              showNoActiveBudget);
    historyNoActiveBudgetCheck_ =
        historyCategoryChecks_.value(QStringLiteral("special:no-active-budget"));
    updateExpenseHistoryFilterButton();
    refreshExpenseHistoryFilters();
}

void BudgetView::rebuildExpenseHistoryDates(const QVector<ExpenseRow> &expenses) {
    const int previousYear = historyYearFilter_->currentData().toInt();
    QSet<int> years;
    for (const ExpenseRow &expense : expenses)
        if (expense.dateValue.isValid()) years.insert(expense.dateValue.year());
    QList<int> sortedYears = years.values();
    std::sort(sortedYears.begin(), sortedYears.end(), std::greater<int>());

    {
        const QSignalBlocker blocker(historyYearFilter_);
        historyYearFilter_->clear();
        historyYearFilter_->addItem(QStringLiteral("Any year"), 0);
        for (int year : sortedYears)
            historyYearFilter_->addItem(QString::number(year), year);
        const int index = historyYearFilter_->findData(previousYear);
        historyYearFilter_->setCurrentIndex(index >= 0 ? index : 0);
    }
}

void BudgetView::updateExpenseHistoryFilterButton() {
    if (!historyToggleAllCategories_) return;
    const bool allChecked = std::all_of(
        historyCategoryChecks_.cbegin(), historyCategoryChecks_.cend(),
        [](QCheckBox *check) { return check->isChecked(); });
    historyToggleAllCategories_->setText(
        allChecked ? QStringLiteral("Deselect all") : QStringLiteral("Select all"));
    historyToggleAllCategories_->setAccessibleName(historyToggleAllCategories_->text());
}

void BudgetView::refreshExpenseHistoryFilters() {
    if (!expensesTable_ || !historyUncategorizedCheck_ || !historyNoActiveBudgetCheck_) return;
    expensesTable_->clearSelection();
    int visibleRows = 0;
    const QString query = historyTagSearch_->text().trimmed();
    const QString minimumText = historyMinAmount_->text().trimmed();
    const QString maximumText = historyMaxAmount_->text().trimmed();
    const auto minimum = minimumText.isEmpty()
        ? std::optional<QString>{} : ExpenseAmountFilter::normalize(minimumText);
    const auto maximum = maximumText.isEmpty()
        ? std::optional<QString>{} : ExpenseAmountFilter::normalize(maximumText);
    QString amountError;
    if (!minimumText.isEmpty() && !minimum)
        amountError = QStringLiteral("Enter a valid minimum amount.");
    else if (!maximumText.isEmpty() && !maximum)
        amountError = QStringLiteral("Enter a valid maximum amount.");
    else if (minimum && maximum && ExpenseAmountFilter::compare(*minimum, *maximum) > 0)
        amountError = QStringLiteral("Minimum must not exceed maximum.");
    historyAmountFeedback_->setProperty("error", !amountError.isEmpty());
    historyAmountFeedback_->style()->unpolish(historyAmountFeedback_);
    historyAmountFeedback_->style()->polish(historyAmountFeedback_);
    historyAmountFeedback_->setVisible(!amountError.isEmpty());
    historyAmountFeedback_->setText(amountError);
    historyAmountFeedback_->setToolTip(amountError);

    const int selectedYear = historyYearFilter_->currentData().toInt();
    const int selectedMonth = historyMonthFilter_->currentData().toInt();
    const int selectedDay = historyDayFilter_->currentData().toInt();
    for (int row = 0; row < historyExpenses_.size(); ++row) {
        const ExpenseRow &expense = historyExpenses_.at(row);
        const bool uncategorized =
            expense.category.compare(QStringLiteral("Uncategorized"), Qt::CaseInsensitive) == 0;
        const QCheckBox *activeBudgetCheck = historyCategoryChecks_.value(
            QStringLiteral("category:") + expense.category.toCaseFolded(), nullptr);
        const bool activeBudget = !uncategorized && activeBudgetCheck;
        const bool categorySelected = uncategorized
            ? historyUncategorizedCheck_->isChecked()
            : activeBudget
                ? activeBudgetCheck->isChecked()
                : historyNoActiveBudgetCheck_->isChecked();
        const bool tagMatches = query.isEmpty() ||
            std::any_of(expense.tags.cbegin(), expense.tags.cend(),
                        [&query](const QString &tag) { return tag.contains(query, Qt::CaseInsensitive); });
        const bool dateMatches = (selectedYear == 0 || expense.dateValue.year() == selectedYear) &&
                                 (selectedMonth == 0 || expense.dateValue.month() == selectedMonth) &&
                                 (selectedDay == 0 || expense.dateValue.day() == selectedDay);
        const bool amountMatches = amountError.isEmpty() &&
            (!minimum || ExpenseAmountFilter::compare(expense.amountValue, *minimum) >= 0) &&
            (!maximum || ExpenseAmountFilter::compare(expense.amountValue, *maximum) <= 0);
        const bool visible = categorySelected && tagMatches && dateMatches && amountMatches;
        expensesTable_->setRowHidden(row, !visible);
        if (visible) ++visibleRows;
    }

    const bool categoryRestricted = std::any_of(historyCategoryChecks_.cbegin(), historyCategoryChecks_.cend(),
                                                [](QCheckBox *box) { return !box->isChecked(); });
    const int active = int(!query.isEmpty()) + int(!minimumText.isEmpty() || !maximumText.isEmpty())
                     + int(selectedYear || selectedMonth || selectedDay) + int(categoryRestricted);
    historyFiltersButton_->setText(active ? QStringLiteral("Filters (%1)").arg(active) : QStringLiteral("Filters"));
    showHistoryResults_->setText(visibleRows == 1 ? QStringLiteral("Show 1 transaction")
                                                   : QStringLiteral("Show %1 transactions").arg(visibleRows));

    if (historyExpenses_.isEmpty()) {
        expensesEmpty_->findChild<QLabel *>(QStringLiteral("emptyStateTitle"))
            ->setText(QStringLiteral("No expenses yet"));
        expensesEmpty_->findChild<QLabel *>(QStringLiteral("emptyStateHint"))
            ->setText(QStringLiteral("Save an expense to see it here."));
    } else {
        expensesEmpty_->findChild<QLabel *>(QStringLiteral("emptyStateTitle"))
            ->setText(QStringLiteral("No matching expenses"));
        expensesEmpty_->findChild<QLabel *>(QStringLiteral("emptyStateHint"))
            ->setText(amountError.isEmpty() ? QStringLiteral("Try changing the search or filters.") : amountError);
    }
    expensesEmpty_->setVisible(visibleRows == 0);
    expensesTable_->setAccessibleDescription(visibleRows == 0
        ? (amountError.isEmpty()
               ? QStringLiteral("No expenses match the current search and filters.")
               : amountError)
        : QStringLiteral("%1 matching expenses. Newest first. Select an expense to edit or delete it.")
              .arg(visibleRows));
}

void BudgetView::editSelectedExpense() {
    const int row = selectedRow(expensesTable_);
    const auto form = controller_.expenseForm(row);
    if (!form || expenseEditorPage_) return;

    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("expenseEditor"));
    auto *layout = makePageLayout(page);
    auto *cancel = makeButton(QStringLiteral("Cancel"));
    cancel->setProperty("pageBack", true);
    layout->addWidget(cancel, 0, Qt::AlignLeft);
    connect(cancel, &QPushButton::clicked, this, &BudgetView::closeExpenseEditor);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), page);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &BudgetView::closeExpenseEditor);
    layout->addWidget(makeLabel(QStringLiteral("Edit expense"), 23, true));

    auto *card = new QWidget;
    card->setProperty("pageCard", true);
    auto *content = new QVBoxLayout(card);
    content->setContentsMargins(16, 16, 16, 16);
    content->setSpacing(12);
    auto *fields = makeForm();
    auto *name = makeExpenseNameEdit();
    name->setObjectName(QStringLiteral("expenseEditName"));
    name->setText(form->name);
    auto *amount = new QLineEdit;
    amount->setProperty("amountField", true);
    amount->setMaxLength(std::numeric_limits<int>::max());
    amount->setText(form->amount);
    auto *category = makeCategoryPicker();
    category->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    for (int i = 0; i < category->count(); ++i) category->setItemData(i, category->itemText(i));
    // Preserve stored categories outside the picker, including the empty legacy value.
    if (!form->category.isEmpty() && category->findData(form->category) < 0)
        category->addItem(form->category, form->category);
    category->addItem(form->category == QStringLiteral("Uncategorized") ? QStringLiteral("No category")
                                                                        : QStringLiteral("Uncategorized"),
                      QStringLiteral(""));
    category->setCurrentIndex(category->findData(form->category));
    auto *date = makeDateEdit(form->date);
    date->setDateRange(qMin(date->minimumDate(), form->date), qMax(date->maximumDate(), form->date));
    date->setDate(form->date);
    addField(fields, QStringLiteral("Name"), name);
    addField(fields, QStringLiteral("Amount ($)"), amount);
    addField(fields, QStringLiteral("Category"), category);
    addField(fields, QStringLiteral("Date"), date);
    content->addLayout(fields);
    auto editedTags = std::make_shared<QStringList>(form->tags);
    auto *tagsHeading = new QHBoxLayout;
    tagsHeading->addWidget(makeLabel(QStringLiteral("Tags"), 12, true), 1);
    auto *addTag = makeButton(QStringLiteral("Add tag"));
    addTag->setObjectName(QStringLiteral("addExpenseEditTag"));
    tagsHeading->addWidget(addTag);
    content->addLayout(tagsHeading);
    auto *tagScroll = new QScrollArea;
    tagScroll->setObjectName(QStringLiteral("expenseEditTagsScroll"));
    tagScroll->setFrameShape(QFrame::NoFrame);
    tagScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    tagScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tagScroll->setWidgetResizable(true);
    tagScroll->setFixedHeight(44);
    auto *tagContents = new QWidget;
    auto *tagLayout = new QHBoxLayout(tagContents);
    tagLayout->setContentsMargins(2, 3, 2, 3);
    tagLayout->setSpacing(6);
    tagScroll->setWidget(tagContents);
    content->addWidget(tagScroll);
    auto *emptyTags = makeLabel(QStringLiteral("No tags added"), 11, false, true);
    tagLayout->addWidget(emptyTags);
    tagLayout->addStretch();
    const auto addEditorTagPill = [editedTags, tagLayout, tagContents, emptyTags, page](const QString &tag) {
        emptyTags->hide();
        auto currentTag = std::make_shared<QString>(tag);
        auto *pill = new QWidget(tagContents);
        auto *pillLayout = new QHBoxLayout(pill);
        pillLayout->setContentsMargins(5, 0, 2, 0);
        pillLayout->setSpacing(0);
        auto *edit = new QPushButton(tag);
        pill->setObjectName(QStringLiteral("expenseEditTagContainer"));
        edit->setObjectName(QStringLiteral("expenseEditTagPill"));
        edit->setAccessibleName(QStringLiteral("Edit tag: %1").arg(tag));
        edit->setToolTip(QStringLiteral("Edit tag %1").arg(tag));
        edit->setCursor(Qt::PointingHandCursor);
        edit->setFixedHeight(22);
        edit->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        auto *remove = new QPushButton(QStringLiteral("×"));
        remove->setObjectName(QStringLiteral("removeExpenseEditTag"));
        remove->setAccessibleName(QStringLiteral("Remove tag: %1").arg(tag));
        remove->setToolTip(QStringLiteral("Remove tag %1").arg(tag));
        remove->setCursor(Qt::PointingHandCursor);
        remove->setFixedSize(22, 22);
        pill->setFixedHeight(24);
        pillLayout->addWidget(edit);
        pillLayout->addWidget(remove);
        new ExpenseTagHoverFilter(pill, edit, remove);
        QObject::connect(edit, &QPushButton::clicked, page,
                         [editedTags, edit, page, currentTag] {
            const auto updatedTag = promptForExpenseTag(page, *editedTags, *currentTag);
            if (!updatedTag) return;
            const qsizetype index = editedTags->indexOf(*currentTag);
            if (index < 0) return;
            editedTags->replace(index, *updatedTag);
            *currentTag = *updatedTag;
            edit->setText(*updatedTag);
            edit->setAccessibleName(QStringLiteral("Edit tag: %1").arg(*updatedTag));
            edit->setToolTip(QStringLiteral("Edit tag %1").arg(*updatedTag));
        });
        QObject::connect(remove, &QPushButton::clicked, pill,
                         [editedTags, tagLayout, tagContents, emptyTags, currentTag, pill] {
            editedTags->removeOne(*currentTag);
            tagLayout->removeWidget(pill);
            pill->deleteLater();
            emptyTags->setVisible(editedTags->isEmpty());
            tagContents->adjustSize();
        });
        tagLayout->insertWidget(tagLayout->count() - 1, pill);
        tagContents->adjustSize();
    };
    for (const QString &tag : *editedTags) addEditorTagPill(tag);
    connect(addTag, &QPushButton::clicked, page, [editedTags, addEditorTagPill, page] {
        const auto tag = promptForExpenseTag(page, *editedTags);
        if (!tag) return;
        editedTags->append(*tag);
        addEditorTagPill(*tag);
    });
    expenseEditFeedback_ = makeLabel(QString(), 12);
    expenseEditFeedback_->setWordWrap(true);
    expenseEditFeedback_->hide();
    content->addWidget(expenseEditFeedback_);
    auto *save = makeButton(QStringLiteral("Save changes"), true);
    content->addWidget(save);
    connect(save, &QPushButton::clicked, page, [this, row, name, amount, date, category, editedTags] {
        controller_.updateExpense(row, amount->text(), date->date(),
                                  category->currentData().toString(), *editedTags, name->text());
    });
    connect(amount, &QLineEdit::returnPressed, save, &QPushButton::click);
    connect(name, &QLineEdit::returnPressed, save, &QPushButton::click);
    layout->addWidget(card);
    layout->addStretch();
    expenseEditorPage_ = page;
    pages_->addWidget(page);
    pages_->showPage(page);
    amount->setFocus();
    amount->selectAll();
}

void BudgetView::closeExpenseEditor() {
    pages_->showPage(expenseHistoryPage_);
    pages_->removeWidget(expenseEditorPage_);
    expenseEditorPage_->deleteLater();
    expenseEditorPage_ = nullptr;
    expenseEditFeedback_ = nullptr;
    expensesTable_->setFocus();
}

QWidget *makeTransactionsPage() {
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("transactionsPage"));
    auto *layout = makePageLayout(page);
    auto *note = makeLabel(QStringLiteral("Every expense, with search and filters, will show here."),
                           15, false, true);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addStretch();
    return page;
}
