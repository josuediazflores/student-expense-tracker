// The transaction detail page, with its Edit sheet and the "Use X for all Y?" sheet.
#include "TransactionDetailPage.h"

#include "BudgetPageStack.h"
#include "ExpenseSheet.h"
#include "RulesPage.h"
#include "SubscriptionSheet.h"
#include "TransactionsPage.h"

#include <QButtonGroup>

namespace {
// BudgetModel.h's maxExpenseNoteLength. The layering check keeps BudgetModel.h out of the
// view and BudgetDisplay.h has no copy, so the limit is repeated here; the controller still
// rejects a longer note if the two ever differ.
constexpr int kNoteMaxLength = 500;
}  // namespace

TransactionDetailPage::TransactionDetailPage(BudgetController &controller, BudgetPageStack *pages,
                                             QWidget *mainPage, BudgetView *sheetHost,
                                             RulesPage *rules,
                                             std::function<QWidget *(int shownRow)> listFocus)
    : controller_(controller), view_(sheetHost), pages_(pages),
      mainPage_(mainPage), returnPage_(mainPage), rules_(rules),
      listFocus_(std::move(listFocus)) {
    setObjectName(QStringLiteral("transactionDetailPage"));
    auto *layout = makePageLayout(this);
    back_ = makeButton(QStringLiteral("← Transactions"));
    back_->setObjectName(QStringLiteral("transactionDetailBack"));
    back_->setProperty("pageBack", true);
    back_->setAccessibleName(QStringLiteral("Back to Transactions"));
    back_->setFlat(true);
    layout->addWidget(back_, 0, Qt::AlignLeft);
    connect(back_, &QPushButton::clicked, this, &TransactionDetailPage::goBack);
    // Escape leaves a rename first, then the page.
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, [this] {
        if (renameRow_->isVisible()) finishRename(false);
        else goBack();
    });

    auto *content = new QWidget;
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(14);

    auto *heading = new QVBoxLayout;
    heading->setSpacing(4);
    title_ = makeLabel(QString(), 23, true);
    title_->setObjectName(QStringLiteral("transactionDetailTitle"));
    title_->setTextFormat(Qt::PlainText);
    title_->setWordWrap(true);
    // A long name with no spaces must not widen the page past the window.
    title_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    heading->addWidget(title_);
    renameRow_ = new QWidget;
    renameRow_->setObjectName(QStringLiteral("transactionRenameRow"));
    auto *rename = new QHBoxLayout(renameRow_);
    rename->setContentsMargins(0, 0, 0, 0);
    rename->setSpacing(8);
    renameEdit_ = makeExpenseNameEdit();
    renameEdit_->setObjectName(QStringLiteral("transactionRenameEdit"));
    renameEdit_->setAccessibleName(QStringLiteral("Name"));
    renameEdit_->setMinimumHeight(44);
    auto *renameSave = makeButton(QStringLiteral("Save"), true);
    renameSave->setObjectName(QStringLiteral("transactionRenameSave"));
    renameSave->setAccessibleName(QStringLiteral("Save name"));
    renameSave->setMinimumHeight(44);
    auto *renameCancel = makeButton(QStringLiteral("Cancel"));
    renameCancel->setObjectName(QStringLiteral("transactionRenameCancel"));
    renameCancel->setAccessibleName(QStringLiteral("Cancel rename"));
    renameCancel->setMinimumHeight(44);
    rename->addWidget(renameEdit_, 1);
    rename->addWidget(renameSave);
    rename->addWidget(renameCancel);
    renameRow_->hide();
    heading->addWidget(renameRow_);
    connect(renameSave, &QPushButton::clicked, this, [this] { finishRename(true); });
    connect(renameEdit_, &QLineEdit::returnPressed, this, [this] { finishRename(true); });
    connect(renameCancel, &QPushButton::clicked, this, [this] { finishRename(false); });
    amount_ = makeLabel(QString(), 30, true);
    amount_->setObjectName(QStringLiteral("transactionDetailAmount"));
    amount_->setTextFormat(Qt::PlainText);
    heading->addWidget(amount_);
    date_ = makeLabel(QString(), 12, false, true);
    date_->setObjectName(QStringLiteral("transactionDetailDate"));
    date_->setTextFormat(Qt::PlainText);
    heading->addWidget(date_);
    contentLayout->addLayout(heading);
    feedback_ = makeFeedbackLabel(QStringLiteral("transactionDetailFeedback"));
    contentLayout->addWidget(feedback_);

    // Category, tags and note save as soon as they change.
    auto *card = new QWidget;
    card->setObjectName(QStringLiteral("transactionDetailCard"));
    card->setProperty("pageCard", true);
    auto *details = new QVBoxLayout(card);
    details->setContentsMargins(16, 14, 16, 16);
    details->setSpacing(10);
    auto *categoryForm = makeForm();
    category_ = makeExpenseCategoryPicker();
    category_->setObjectName(QStringLiteral("transactionCategory"));
    category_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    pickerSize_ = category_->count();
    addField(categoryForm, QStringLiteral("Category"), category_);
    category_->setMinimumHeight(44);
    details->addLayout(categoryForm);
    connect(category_, &QComboBox::activated, this, &TransactionDetailPage::changeCategory);

    auto *tagsHeading = new QHBoxLayout;
    tagsHeading->addWidget(makeLabel(QStringLiteral("Tags"), 13, true), 1);
    auto *addTag = makeButton(QStringLiteral("Add tag"));
    addTag->setObjectName(QStringLiteral("transactionAddTag"));
    addTag->setMinimumHeight(44);
    tagsHeading->addWidget(addTag);
    details->addLayout(tagsHeading);
    connect(addTag, &QPushButton::clicked, this, [this] {
        const auto tag = promptForExpenseTag(this, form_.tags);
        if (!tag) return;
        saveFields(form_.category, form_.tags + QStringList{*tag}, form_.name, savedNote_);
    });
    auto *tagScroll = new QScrollArea;
    tagScroll->setObjectName(QStringLiteral("transactionTagsScroll"));
    tagScroll->setFrameShape(QFrame::NoFrame);
    tagScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    tagScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tagScroll->setWidgetResizable(true);
    tagScroll->setFixedHeight(44);
    tagScroll->viewport()->setAutoFillBackground(false);
    tagContents_ = new QWidget;
    tagLayout_ = new QHBoxLayout(tagContents_);
    tagLayout_->setContentsMargins(2, 3, 2, 3);
    tagLayout_->setSpacing(6);
    tagScroll->setWidget(tagContents_);
    tagContents_->setAutoFillBackground(false);
    details->addWidget(tagScroll);

    auto *noteHeading = new QHBoxLayout;
    auto *noteLabel = makeLabel(QStringLiteral("Note"), 13, true);
    noteHeading->addWidget(noteLabel, 1);
    noteCount_ = makeLabel(QString(), 11, false, true);
    noteCount_->setObjectName(QStringLiteral("transactionNoteCount"));
    noteHeading->addWidget(noteCount_);
    details->addLayout(noteHeading);
    note_ = new QPlainTextEdit;
    note_->setObjectName(QStringLiteral("transactionNote"));
    note_->setAccessibleName(QStringLiteral("Note"));
    note_->setPlaceholderText(QStringLiteral("Add a note"));
    note_->setTabChangesFocus(true);
    note_->setFixedHeight(96);
    noteLabel->setBuddy(note_);
    details->addWidget(note_);
    saveNote_ = makeButton(QStringLiteral("Save note"));
    saveNote_->setObjectName(QStringLiteral("saveTransactionNote"));
    saveNote_->setMinimumHeight(44);
    details->addWidget(saveNote_, 0, Qt::AlignRight);
    connect(note_, &QPlainTextEdit::textChanged, this, [this] {
        QString text = note_->toPlainText();
        if (text.size() > kNoteMaxLength) {
            text.truncate(kNoteMaxLength);
            const QSignalBlocker blocker(note_);
            note_->setPlainText(text);
            note_->moveCursor(QTextCursor::End);
        }
        noteCount_->setText(QStringLiteral("%1/%2").arg(text.size()).arg(kNoteMaxLength));
        // The saved note is trimmed, so spaces around it are not a change.
        saveNote_->setEnabled(text.trimmed() != savedNote_.trimmed());
    });
    connect(saveNote_, &QPushButton::clicked, this, [this] {
        saveFields(form_.category, form_.tags, form_.name, note_->toPlainText());
    });
    contentLayout->addWidget(card);

    subscriptionBox_ = new QWidget;
    subscriptionBox_->setObjectName(QStringLiteral("transactionSubscriptionCard"));
    subscriptionBox_->setProperty("pageCard", true);
    auto *repeats = new QVBoxLayout(subscriptionBox_);
    repeats->setContentsMargins(16, 14, 16, 14);
    repeats->setSpacing(10);
    auto *repeatsLine = makeLabel(QStringLiteral("Repeats every month"), 12, false, true);
    repeatsLine->setObjectName(QStringLiteral("expenseRepeatsLine"));
    repeats->addWidget(repeatsLine);
    auto *cancelSubscription = makeButton(QStringLiteral("Cancel subscription"));
    cancelSubscription->setObjectName(QStringLiteral("cancelSubscriptionFromExpense"));
    cancelSubscription->setProperty("destructive", true);
    cancelSubscription->setMinimumHeight(44);
    repeats->addWidget(cancelSubscription);
    subscriptionBox_->hide();
    contentLayout->addWidget(subscriptionBox_);
    // The charge stays in Expenses, so the page stays on it and shows it without the line.
    connect(cancelSubscription, &QPushButton::clicked, this, [this] {
        if (!confirmCancelSubscription(view_, form_.subscriptionName)) return;
        // Found by name after the question: a charge posting meanwhile can reorder the rows.
        const int subscriptionRow = SubscriptionSheet::rowNamed(controller_, form_.subscriptionName);
        if (subscriptionRow < 0) {
            showMessage(QStringLiteral("This subscription changed. Go back and open the expense again."), true);
            return;
        }
        saveOwn([&] { return controller_.cancelSubscription(subscriptionRow); });
    });

    auto *actionsCard = new QWidget;
    actionsCard->setObjectName(QStringLiteral("transactionActionsCard"));
    actionsCard->setProperty("pageCard", true);
    auto *actions = new QGridLayout(actionsCard);
    actions->setContentsMargins(16, 14, 16, 14);
    actions->setHorizontalSpacing(10);
    actions->setVerticalSpacing(10);
    const auto action = [actions](const QString &text, const QString &name, int row, int column) {
        auto *button = makeButton(text);
        button->setObjectName(name);
        button->setMinimumHeight(44);
        actions->addWidget(button, row, column);
        return button;
    };
    rename_ = action(QStringLiteral("Rename"), QStringLiteral("transactionRename"), 0, 0);
    auto *edit = action(QStringLiteral("Edit"), QStringLiteral("transactionEdit"), 0, 1);
    edit->setAccessibleName(QStringLiteral("Edit amount and date"));
    auto *createRule = action(QStringLiteral("Create rule"), QStringLiteral("transactionCreateRule"), 1, 0);
    auto *remove = action(QStringLiteral("Delete"), QStringLiteral("transactionDelete"), 1, 1);
    remove->setProperty("destructive", true);
    remove->setAccessibleName(QStringLiteral("Delete transaction"));
    contentLayout->addWidget(actionsCard);
    contentLayout->addStretch(1);
    connect(rename_, &QPushButton::clicked, this, &TransactionDetailPage::startRename);
    connect(edit, &QPushButton::clicked, this, [this, edit] { openEditSheet(edit); });
    connect(createRule, &QPushButton::clicked, this, [this, createRule] {
        // The expense's own category when a rule may use it, else what the rules suggest
        // for its name; the sheet falls back to its first category.
        const QString category = controller_.rulesScreen().categories.contains(form_.category)
                                     ? form_.category
                                     : controller_.suggestCategory(form_.name);
        rules_->openCreateRule(form_.name, category, createRule, feedback_,
                               [this](const QString &matchText, const QString &category,
                                      bool changeExisting) {
                                   return saveOwn([&] {
                                       return controller_.addRule(matchText, category, changeExisting);
                                   });
                               });
    });
    // The controller asks to confirm; a delete refreshes the screen, which closes this page.
    connect(remove, &QPushButton::clicked, this, [this] { controller_.requestDeleteExpense(row_); });

    scroll_ = makeClearScroll(content);
    scroll_->setObjectName(QStringLiteral("transactionDetailScroll"));
    layout->addWidget(scroll_, 1);

    editSheet_ = new ExpenseSheet(pages, makeEditForm(), sheetHost,
                                  QStringLiteral("Edit amount and date"));
    editSheet_->setObjectName(QStringLiteral("editTransactionSheet"));
    offerSheet_ = new ExpenseSheet(pages, makeOfferForm(), sheetHost, QStringLiteral("Make a rule?"));
    // Closing the question without an answer means Just this one: a plain dismiss.
    offerSheet_->setObjectName(QStringLiteral("ruleOfferSheet"));
}

void TransactionDetailPage::open(const TransactionRow &row, QWidget *returnTo) {
    if (!load(row, true)) return;
    returnPage_ = returnTo ? returnTo : mainPage_;
    back_->setText(returnTo ? QStringLiteral("← Dining") : QStringLiteral("← Transactions"));
    back_->setAccessibleName(returnTo ? QStringLiteral("Back to Dining") : QStringLiteral("Back to Transactions"));
    setInlineMessage(feedback_, {}, false);
    renameRow_->hide();
    title_->show();
    pages_->showPage(this);
    scroll_->verticalScrollBar()->setValue(0);
    back_->setFocus();
}

void TransactionDetailPage::goBack() {
    // The list was rebuilt if the screen refreshed, so the row is looked up again. A row
    // that moved or went leaves its place to the next one.
    QWidget *target = listFocus_(row_);
    for (ExpenseSheet *sheet : sheets()) {
        // An open sheet keeps the page disabled until it has closed, then focuses this.
        if (sheet->acceptsInput()) sheet->setReturnFocus(target);
        sheet->dismiss();
    }
    row_ = -1;
    pages_->showPage(returnPage_);
    target->setFocus();
}

void TransactionDetailPage::screenChanged() {
    if (savingOwn_ || pages_->currentWidget() != this) return;
    goBack();
}

bool TransactionDetailPage::showMessage(const QString &text, bool isError) {
    if (editSheet_->acceptsInput()) {
        setInlineMessage(editFeedback_, text, isError);
        editSheet_->positionPanel();
        return true;
    }
    if (pages_->currentWidget() != this) return false;
    setInlineMessage(feedback_, text, isError);
    return true;
}

QList<ExpenseSheet *> TransactionDetailPage::sheets() const { return {editSheet_, offerSheet_}; }

bool TransactionDetailPage::load(const TransactionRow &row, bool freshNote) {
    const auto form = controller_.expenseForm(row.shownRow);
    if (!form) return false;
    row_ = row.shownRow;
    form_ = *form;
    title_->setText(row.title);
    amount_->setText(row.amount);
    date_->setText(row.date);
    fillCategoryPicker();
    rebuildTags();
    subscriptionBox_->setVisible(!form_.subscriptionName.isEmpty());
    // A note being typed survives a save of another field.
    if (freshNote || note_->toPlainText().trimmed() == savedNote_.trimmed()) {
        savedNote_ = form_.note;
        note_->setPlainText(form_.note);
    } else {
        savedNote_ = form_.note;
    }
    saveNote_->setEnabled(note_->toPlainText().trimmed() != savedNote_.trimmed());
    return true;
}

bool TransactionDetailPage::saveOwn(const std::function<bool()> &change) {
    savingOwn_ = true;
    const bool saved = change();
    savingOwn_ = false;
    if (!saved) return false;
    // These saves never move the row: rows are ordered by date, which they leave alone.
    const TransactionsScreen screen = controller_.transactionsScreen();
    for (const TransactionMonth &month : screen.months) {
        for (const TransactionRow &row : month.rows) {
            if (row.shownRow == row_) {
                load(row, false);
                return true;
            }
        }
    }
    goBack();
    return true;
}

bool TransactionDetailPage::saveFields(QString category, QStringList tags, QString name, QString note,
                                       std::function<void()> afterDecision) {
    // A saved decision is one of the page's own saves too, so the page stays on the expense.
    // Only a new category asks one: a category change, or a rename a rule fills in.
    view_->expectDecision(QApplication::focusWidget(),
                          [this, afterDecision = std::move(afterDecision)](DecisionChoice choice) {
        if (!saveOwn([&] { return controller_.resolveDecision(choice); })) return false;
        if (afterDecision) afterDecision();
        else category_->setFocus();
        return true;
    });
    return saveOwn([&] {
        return controller_.updateExpense(row_, form_.amount, form_.date, category, tags, name, note);
    });
}

void TransactionDetailPage::fillCategoryPicker() {
    const QSignalBlocker blocker(category_);
    // Drop a stored category the last expense added, and the "No category" wording.
    while (category_->count() > pickerSize_) category_->removeItem(category_->count() - 2);
    category_->setItemText(category_->count() - 1, QStringLiteral("Uncategorized"));
    // Keep a stored category outside the picker, as the old editor did, including one
    // literally named Uncategorized.
    if (!form_.category.isEmpty() && category_->findData(form_.category) < 0)
        category_->insertItem(category_->count() - 1, form_.category, form_.category);
    if (form_.category == QStringLiteral("Uncategorized"))
        category_->setItemText(category_->count() - 1, QStringLiteral("No category"));
    category_->setCurrentIndex(category_->findData(form_.category));
}

void TransactionDetailPage::changeCategory() {
    const QString category = category_->currentData().toString();
    if (category == form_.category) return;
    // Asked before the change: the answer depends on the rules, not on the new category.
    const bool offer = controller_.offersRuleFor(row_);
    const QString name = form_.name;
    if (!saveFields(category, form_.tags, form_.name, savedNote_)) {
        fillCategoryPicker();
        return;
    }
    if (!offer || !controller_.rulesScreen().categories.contains(category)) return;
    offerName_ = name;
    offerCategory_ = category;
    offerQuestion_->setText(QStringLiteral("Use %1 for all %2?").arg(category, name));
    offerSheet_->open(category_, offerAlways_);
}

void TransactionDetailPage::addRuleFromOffer() {
    offerSheet_->dismiss();
    const RulePreview preview = controller_.previewRule(offerName_, offerCategory_);
    if (!preview.error.isEmpty()) {
        setInlineMessage(feedback_, preview.error, true);
        return;
    }
    bool changeExisting = false;
    if (preview.changeCount > 0) {
        const auto answer = askToChangeExisting(this, preview.changeCount, offerCategory_);
        if (!answer) return;
        changeExisting = *answer;
    }
    saveOwn([&] { return controller_.addRule(offerName_, offerCategory_, changeExisting); });
}

void TransactionDetailPage::rebuildTags() {
    while (QLayoutItem *item = tagLayout_->takeAt(0)) {
        // A pill's own button may be sending the click that caused this rebuild.
        if (QWidget *widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    if (form_.tags.isEmpty())
        tagLayout_->addWidget(makeLabel(QStringLiteral("No tags added"), 11, false, true));
    for (const QString &tag : form_.tags) tagLayout_->addWidget(makeTagPill(tag));
    tagLayout_->addStretch();
    tagContents_->adjustSize();
}

QWidget *TransactionDetailPage::makeTagPill(const QString &tag) {
    auto *pill = new QWidget;
    pill->setObjectName(QStringLiteral("expenseEditTagContainer"));
    auto *pillLayout = new QHBoxLayout(pill);
    pillLayout->setContentsMargins(5, 0, 2, 0);
    pillLayout->setSpacing(0);
    auto *edit = new QPushButton(tag);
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
    connect(edit, &QPushButton::clicked, this, [this, tag] {
        const auto updated = promptForExpenseTag(this, form_.tags, tag);
        if (!updated || *updated == tag) return;
        QStringList tags = form_.tags;
        tags.replace(tags.indexOf(tag), *updated);
        saveFields(form_.category, tags, form_.name, savedNote_);
    });
    connect(remove, &QPushButton::clicked, this, [this, tag] {
        QStringList tags = form_.tags;
        tags.removeOne(tag);
        saveFields(form_.category, tags, form_.name, savedNote_);
    });
    return pill;
}

void TransactionDetailPage::startRename() {
    renameEdit_->setText(form_.name);
    title_->hide();
    renameRow_->show();
    renameEdit_->setFocus();
    renameEdit_->selectAll();
}

void TransactionDetailPage::finishRename(bool save) {
    if (save) {
        // Rules suggest a category when an expense is renamed, as when it is created. They
        // fill only an empty category: one the student set stays, with the suggestion as a
        // hint they can act on.
        const QString name = renameEdit_->text();
        const QString suggested = name.trimmed() == form_.name.trimmed()
                                      ? QString()
                                      : controller_.suggestCategory(name);
        const bool uncategorized =
            form_.category.isEmpty() ||
            form_.category.compare(QStringLiteral("Uncategorized"), Qt::CaseInsensitive) == 0;
        const bool differs = !suggested.isEmpty() &&
                             suggested.compare(form_.category, Qt::CaseInsensitive) != 0;
        const bool fill = differs && uncategorized;
        // After the save, here or once a decision has saved it.
        const auto noteRule = [this, differs, fill, suggested] {
            // A save warning stays as the controller said it.
            if (differs && !feedback_->property("error").toBool())
                setInlineMessage(feedback_,
                                 fill ? QStringLiteral("Renamed. Category set to %1 by a rule.").arg(suggested)
                                      : QStringLiteral("Rules suggest %1 for this name.").arg(suggested),
                                 false);
        };
        if (!saveFields(fill ? suggested : form_.category, form_.tags, name, savedNote_,
                        [this, noteRule] {
                            noteRule();
                            finishRename(false);
                        })) {
            renameEdit_->setFocus();
            return;
        }
        noteRule();
    }
    renameRow_->hide();
    title_->show();
    rename_->setFocus();
}

QWidget *TransactionDetailPage::makeEditForm() {
    auto *form = new QWidget;
    const SheetForm sheet = makeSheetForm(form, QStringLiteral("editTransactionForm"),
                                          QStringLiteral("Edit amount and date"));
    connect(sheet.cancel, &QPushButton::clicked, this, [this] { editSheet_->dismiss(); });
    auto *fields = makeForm();
    editAmount_ = new QLineEdit;
    editAmount_->setObjectName(QStringLiteral("transactionEditAmount"));
    editAmount_->setProperty("amountField", true);
    editDate_ = makeDateEdit(QDate::currentDate());
    editDate_->setObjectName(QStringLiteral("transactionEditDate"));
    addField(fields, QStringLiteral("Amount ($)"), editAmount_);
    addField(fields, QStringLiteral("Date"), editDate_);
    editAmount_->setMinimumHeight(44);
    editDate_->setMinimumHeight(44);
    sheet.layout->addLayout(fields);
    // Same switch as the + sheet: where a Dining points expense is paid from.
    editWallet_ = new QWidget;
    editWallet_->setObjectName(QStringLiteral("editDiningWallet"));
    auto *walletRow = new QHBoxLayout(editWallet_);
    walletRow->setContentsMargins(3, 3, 3, 3);
    walletRow->setSpacing(2);
    auto *walletGroup = new QButtonGroup(editWallet_);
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
    editWalletPoints_ = addWallet(QStringLiteral("Points"), QStringLiteral("editDiningWalletPoints"));
    editWalletPlus_ = addWallet(QStringLiteral("Dining Plus"), QStringLiteral("editDiningWalletPlus"));
    editWallet_->hide();
    sheet.layout->addWidget(editWallet_);
    auto *hint = makeLabel(QStringLiteral("Saving takes you back to the list, since a new date "
                                          "can move the transaction."),
                           11, false, true);
    hint->setWordWrap(true);
    sheet.layout->addWidget(hint);
    editFeedback_ = makeLabel(QString(), 11);
    editFeedback_->setObjectName(QStringLiteral("transactionEditFeedback"));
    editFeedback_->setAccessibleDescription(QStringLiteral("Edit status"));
    editFeedback_->setTextFormat(Qt::PlainText);
    editFeedback_->setWordWrap(true);
    editFeedback_->hide();
    sheet.layout->addWidget(editFeedback_);
    auto *save = makeButton(QStringLiteral("Save changes"), true);
    save->setObjectName(QStringLiteral("transactionEditSave"));
    save->setMinimumHeight(44);
    sheet.layout->addWidget(save);
    connect(save, &QPushButton::clicked, this, &TransactionDetailPage::saveEdit);
    connect(editAmount_, &QLineEdit::returnPressed, this, &TransactionDetailPage::saveEdit);
    return form;
}

void TransactionDetailPage::openEditSheet(QWidget *source) {
    editAmount_->setText(form_.amount);
    editDate_->setDateRange(qMin(editDate_->minimumDate(), form_.date),
                            qMax(editDate_->maximumDate(), form_.date));
    editDate_->setDate(form_.date);
    setInlineMessage(editFeedback_, {}, false);
    const bool paidWithDiningPlus = form_.paidWith == PaidWith::DiningPlus;
    editWallet_->setVisible(form_.category.trimmed() == kDiningPointsCategory &&
                            (controller_.hasDiningPlus() || paidWithDiningPlus));
    (paidWithDiningPlus ? editWalletPlus_ : editWalletPoints_)->setChecked(true);
    editSheet_->open(source, editAmount_);
    editAmount_->selectAll();
}

void TransactionDetailPage::saveEdit() {
    if (!editSheet_->acceptsInput()) return;
    // Not one of the page's own saves: its refresh closes the page and this sheet, and the
    // list shows the message. A saved decision refreshes the same way.
    view_->expectDecision(editAmount_);
    if (!controller_.updateExpense(row_, editAmount_->text(), editDate_->date(), form_.category,
                                   form_.tags, form_.name, savedNote_,
                                   editWalletPlus_->isChecked()))
        editAmount_->setFocus();
}

QWidget *TransactionDetailPage::makeOfferForm() {
    auto *form = new QWidget;
    form->setObjectName(QStringLiteral("ruleOfferForm"));
    form->setProperty("pageCard", true);
    auto *layout = new QVBoxLayout(form);
    layout->setContentsMargins(18, 18, 18, 18);
    layout->setSpacing(12);
    offerQuestion_ = makeLabel(QString(), 17, true);
    offerQuestion_->setObjectName(QStringLiteral("ruleOfferQuestion"));
    offerQuestion_->setTextFormat(Qt::PlainText);
    offerQuestion_->setWordWrap(true);
    // A long name with no spaces wraps inside the sheet instead of widening it.
    offerQuestion_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(offerQuestion_);
    auto *hint = makeLabel(QStringLiteral("Always makes a rule, so new expenses with this name get "
                                          "this category."),
                           11, false, true);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    auto *justThis = makeButton(QStringLiteral("Just this one"));
    justThis->setObjectName(QStringLiteral("ruleOfferJustThis"));
    justThis->setMinimumHeight(44);
    offerAlways_ = makeButton(QStringLiteral("Always"), true);
    offerAlways_->setObjectName(QStringLiteral("ruleOfferAlways"));
    offerAlways_->setMinimumHeight(44);
    buttons->addWidget(justThis, 1);
    buttons->addWidget(offerAlways_, 1);
    layout->addLayout(buttons);
    connect(justThis, &QPushButton::clicked, this, [this] { offerSheet_->dismiss(); });
    connect(offerAlways_, &QPushButton::clicked, this, &TransactionDetailPage::addRuleFromOffer);
    return form;
}
