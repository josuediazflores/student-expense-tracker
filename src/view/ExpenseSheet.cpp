// The expense sheet's form and what happens when it is saved.
#include "BudgetView.h"

#include "BudgetPageStack.h"
#include "BudgetsPage.h"
#include "ExpenseSheet.h"
#include "Theme.h"
#include "TransactionsPage.h"

#include <QButtonGroup>

QWidget *BudgetView::makeExpenseForm() {
    auto *expenseBox = new QWidget;
    expenseBox->setObjectName(QStringLiteral("expenseSheetForm"));
    auto *expenseLayout = new QVBoxLayout(expenseBox);
    expenseLayout->setContentsMargins(18, 14, 18, 18);
    expenseLayout->setSpacing(12);
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Log an expense"), 20, true), 1);
    auto *cancel = makeButton(QStringLiteral("Cancel"));
    cancel->setObjectName(QStringLiteral("cancelExpense"));
    cancel->setFlat(true);
    heading->addWidget(cancel);
    expenseLayout->addLayout(heading);
    connect(cancel, &QPushButton::clicked, this, [this] { expenseSheet_->dismiss(); });

    // Optional, so an expense can still be logged with just an amount.
    expenseName_ = makeExpenseNameEdit();
    expenseName_->setObjectName(QStringLiteral("quickExpenseName"));
    auto *nameField = makeForm();
    addField(nameField, QStringLiteral("Name"), expenseName_);
    expenseLayout->addLayout(nameField);

    auto *amountCard = new QWidget;
    amountCard->setObjectName(QStringLiteral("quickExpenseAmountCard"));
    auto *amountLayout = new QVBoxLayout(amountCard);
    amountLayout->setContentsMargins(14, 12, 14, 12);
    amountLayout->setSpacing(3);
    auto *amountLabel = makeLabel(QStringLiteral("Amount"), 11, false, true);
    amountLayout->addWidget(amountLabel);
    auto *amountRow = new QHBoxLayout;
    amountRow->setSpacing(4);
    amountRow->addWidget(makeLabel(QStringLiteral("$"), 29, true, true));
    expenseAmount_ = new QLineEdit;
    expenseAmount_->setObjectName(QStringLiteral("quickExpenseAmount"));
    expenseAmount_->setAccessibleName(QStringLiteral("Amount ($)"));
    expenseAmount_->setPlaceholderText(QStringLiteral("0.00"));
    expenseAmount_->setFixedHeight(44);
    QFont amountFont = expenseAmount_->font();
    amountFont.setPointSize(29);
    amountFont.setBold(true);
    expenseAmount_->setFont(amountFont);
    amountLabel->setBuddy(expenseAmount_);
    amountRow->addWidget(expenseAmount_, 1);
    amountLayout->addLayout(amountRow);
    expenseLayout->addWidget(amountCard);

    expenseCategory_ = makeExpenseCategoryPicker();
    expenseCategory_->setObjectName(QStringLiteral("quickExpenseCategory"));
    expenseDate_ = makeDateEdit(QDate::currentDate());
    auto *fields = makeForm();
    addField(fields, QStringLiteral("Category"), expenseCategory_);
    addField(fields, QStringLiteral("Date"), expenseDate_);
    expenseLayout->addLayout(fields);
    // Points · Dining Plus: where a Dining points expense is paid from.
    expenseWallet_ = new QWidget;
    expenseWallet_->setObjectName(QStringLiteral("diningWallet"));
    auto *walletRow = new QHBoxLayout(expenseWallet_);
    walletRow->setContentsMargins(3, 3, 3, 3);
    walletRow->setSpacing(2);
    auto *walletGroup = new QButtonGroup(expenseWallet_);
    const auto addWallet = [&](const QString &text, const QString &name) {
        auto *button = new QPushButton(text);
        button->setObjectName(name);
        button->setProperty("periodSegment", true);
        button->setCheckable(true);
        button->setAccessibleName(QStringLiteral("Pay with %1").arg(text.toLower()));
        walletGroup->addButton(button);
        walletRow->addWidget(button, 1);
        return button;
    };
    expenseWalletPoints_ = addWallet(QStringLiteral("Points"), QStringLiteral("diningWalletPoints"));
    expenseWalletPlus_ = addWallet(QStringLiteral("Dining Plus"), QStringLiteral("diningWalletPlus"));
    expenseWalletPoints_->setChecked(true);
    expenseWallet_->hide();
    expenseLayout->addWidget(expenseWallet_);
    connect(expenseCategory_, &QComboBox::currentIndexChanged, this, &BudgetView::updateExpenseWallet);
    expenseRepeats_ = makeChoicePill(QStringLiteral("Repeats every month"),
                                     QStringLiteral("expenseRepeatsMonthly"));
    expenseLayout->addWidget(expenseRepeats_);
    expenseRepeatsHint_ = makeLabel(QString(), 11, false, true);
    expenseRepeatsHint_->setObjectName(QStringLiteral("expenseRepeatsHint"));
    expenseRepeatsHint_->setWordWrap(true);
    expenseRepeatsHint_->hide();
    expenseLayout->addWidget(expenseRepeatsHint_);
    // Turning it on picks Subscriptions, but never over a category the student chose by hand.
    connect(expenseRepeats_, &QPushButton::toggled, this, [this](bool on) {
        const int subscriptions = expenseCategory_->findData(QStringLiteral("Subscriptions"));
        if (on && !expenseAutofill_.pickedByHand() && subscriptions >= 0) {
            expenseCategory_->setCurrentIndex(subscriptions);
            expenseAutofill_.reset(QStringLiteral("Subscriptions"));
        }
        updateExpenseRepeats();
    });
    connect(expenseDate_, &QDateEdit::dateChanged, this, &BudgetView::updateExpenseRepeats);
    auto *tagsHeading = new QHBoxLayout;
    tagsHeading->addWidget(makeLabel(QStringLiteral("Tags"), 12, true), 1);
    auto *addTag = makeButton(QStringLiteral("Add tag"));
    addTag->setObjectName(QStringLiteral("addExpenseTag"));
    connect(addTag, &QPushButton::clicked, this, &BudgetView::addExpenseTag);
    tagsHeading->addWidget(addTag);
    expenseLayout->addLayout(tagsHeading);
    auto *tagScroll = new QScrollArea;
    tagScroll->setObjectName(QStringLiteral("expenseTagsScroll"));
    tagScroll->setFrameShape(QFrame::NoFrame);
    tagScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    tagScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tagScroll->setWidgetResizable(true);
    tagScroll->setFixedHeight(44);
    expenseTags_ = new QWidget;
    expenseTags_->setObjectName(QStringLiteral("expenseTags"));
    expenseTags_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    expenseTagsLayout_ = new QHBoxLayout(expenseTags_);
    expenseTagsLayout_->setContentsMargins(2, 3, 2, 3);
    expenseTagsLayout_->setSpacing(6);
    tagScroll->setWidget(expenseTags_);
    expenseLayout->addWidget(tagScroll);
    refreshExpenseTags();
    expenseFeedback_ = makeLabel(QString(), 11);
    expenseFeedback_->setObjectName(QStringLiteral("expenseFeedback"));
    expenseFeedback_->setAccessibleDescription(QStringLiteral("Expense status"));
    expenseFeedback_->setWordWrap(true);
    expenseFeedback_->hide();
    expenseLayout->addWidget(expenseFeedback_);

    auto *saveExpenseButton = makeButton(QStringLiteral("Save expense"), true);
    saveExpenseButton->setObjectName(QStringLiteral("saveExpense"));
    saveExpenseButton->setMinimumHeight(44);
    connect(saveExpenseButton, &QPushButton::clicked, this, &BudgetView::saveExpense);
    connect(expenseAmount_, &QLineEdit::returnPressed, this, &BudgetView::saveExpense);
    connect(expenseName_, &QLineEdit::returnPressed, this, &BudgetView::saveExpense);
    // CategoryAutofill keeps a category the student picked by hand: activated fires only for
    // a pick, and textEdited only for typing, never for the sheet's own changes.
    connect(expenseCategory_, &QComboBox::activated, this, [this] {
        expenseAutofill_.pick(expenseCategory_->currentData().toString());
    });
    connect(expenseName_, &QLineEdit::textEdited, this, &BudgetView::suggestExpenseCategory);
    expenseLayout->addWidget(saveExpenseButton);
    QWidget::setTabOrder(expenseName_, expenseAmount_);
    QWidget::setTabOrder(expenseAmount_, expenseCategory_);
    QWidget::setTabOrder(expenseCategory_, expenseDate_);
    QWidget::setTabOrder(expenseDate_, expenseRepeats_);
    QWidget::setTabOrder(expenseRepeats_, addTag);
    QWidget::setTabOrder(addTag, saveExpenseButton);
    return expenseBox;
}

void BudgetView::openExpenseSheet(QWidget *source, const QString &category) {
    setInlineMessage(expenseFeedback_, {}, false);
    expenseRepeats_->setChecked(false);
    // An empty category is the Uncategorized entry.
    const int start = expenseCategory_->findData(category, Qt::UserRole);
    if (start >= 0) expenseCategory_->setCurrentIndex(start);
    expenseAutofill_.reset(expenseCategory_->currentData().toString());
    // A category the caller chose is kept, like one picked by hand.
    if (!category.isEmpty()) expenseAutofill_.pick(category);
    expenseWalletPoints_->setChecked(true);
    updateExpenseWallet();
    // A name left from a cancelled sheet still gets its rule's category.
    if (!expenseName_->text().isEmpty()) suggestExpenseCategory();
    expenseSheet_->open(source, expenseAmount_);
}

void BudgetView::updateExpenseWallet() {
    const bool dining = expenseCategory_->currentData().toString() == kDiningPointsCategory;
    expenseWallet_->setVisible(dining && controller_.hasDiningPlus());
    // Dining points expenses can't repeat, so the choice goes away and stays off.
    if (dining) expenseRepeats_->setChecked(false);
    expenseRepeats_->setVisible(!dining);
    expenseSheet_->positionPanel();
}

void BudgetView::updateExpenseRepeats() {
    const bool repeats = expenseRepeats_->isChecked();
    expenseRepeatsHint_->setText(
        QStringLiteral("Adds this again on day %1 of every month until you cancel it.")
            .arg(expenseDate_->date().day()));
    expenseRepeatsHint_->setVisible(repeats);
    expenseSheet_->positionPanel();
}

void BudgetView::suggestExpenseCategory() {
    const QString suggestion = controller_.suggestCategory(expenseName_->text());
    const QString category = expenseAutofill_.nameChanged(
        suggestion.isEmpty() ? std::nullopt : std::optional<QString>(suggestion));
    // An empty category is the Uncategorized entry.
    const int index = expenseCategory_->findData(category);
    if (index >= 0) expenseCategory_->setCurrentIndex(index);
}

void BudgetView::saveExpense() {
    if (!expenseSheet_->acceptsInput()) return;
    expectDecision(expenseAmount_, [this](DecisionChoice choice) {
        const bool saved = controller_.resolveDecision(choice);
        if (saved) closeSavedExpense();
        return saved;
    });
    const QString category = expenseCategory_->currentData().toString();
    const bool saved = expenseRepeats_->isChecked()
        ? controller_.addRepeatingExpense(expenseAmount_->text(), expenseDate_->date(), category,
                                          pendingExpenseTags_, expenseName_->text(),
                                          QDate::currentDate())
        : controller_.addExpense(expenseAmount_->text(), expenseDate_->date(), category,
                                 pendingExpenseTags_, expenseName_->text(),
                                 expenseWalletPlus_->isChecked());
    if (saved)
        closeSavedExpense();
    else
        expenseAmount_->setFocus();
}

void BudgetView::closeSavedExpense() {
    pendingExpenseTags_.clear();
    refreshExpenseTags();
    expenseName_->clear();
    expenseAmount_->clear();
    // The sheet closes, so its message moves to the Transactions list when that is
    // showing, else under the header.
    const QString message = expenseFeedback_->text();
    const bool isError = expenseFeedback_->property("error").toBool();
    expenseSheet_->dismiss();
    if (!transactionsPage_->showMessage(message, isError))
        setInlineMessage(feedback_, message, isError);
}

void BudgetView::addExpenseTag() {
    const auto tag = promptForExpenseTag(this, pendingExpenseTags_);
    if (!tag) return;
    pendingExpenseTags_.append(*tag);
    setInlineMessage(expenseFeedback_, {}, false);
    refreshExpenseTags();
}

void BudgetView::refreshExpenseTags() {
    while (QLayoutItem *item = expenseTagsLayout_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    if (pendingExpenseTags_.isEmpty()) {
        auto *empty = makeLabel(QStringLiteral("No tags added"), 11, false, true);
        expenseTagsLayout_->addWidget(empty);
    } else {
        for (const QString &tag : pendingExpenseTags_) {
            auto *bubble = makeLabel(tag, 11);
            bubble->setTextFormat(Qt::PlainText);
            bubble->setFixedHeight(22);
            bubble->setObjectName(QStringLiteral("expenseTagBubble"));
            bubble->setAccessibleName(QStringLiteral("Tag: %1").arg(tag));
            bubble->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            expenseTagsLayout_->addWidget(bubble);
        }
    }
    expenseTagsLayout_->addStretch();
    expenseTags_->adjustSize();
    expenseTags_->setFixedHeight(44);
}
