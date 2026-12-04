// The Add and Edit subscription sheet.
#include "SubscriptionSheet.h"

#include "BudgetView.h"
#include "ExpenseSheet.h"
#include "TransactionsPage.h"

#include <QIntValidator>

namespace {
constexpr int kLongestMonth = 31;

QLineEdit *makeField(const QString &name, const QString &placeholder) {
    auto *edit = new QLineEdit;
    edit->setObjectName(name);
    edit->setProperty("formField", true);
    edit->setPlaceholderText(placeholder);
    return edit;
}
}  // namespace

SubscriptionSheet::SubscriptionSheet(BudgetController &controller, QWidget *background,
                                     BudgetView *host,
                                     std::function<void(const QString &, bool)> pageMessage)
    : QObject(host), controller_(controller), host_(host), pageMessage_(std::move(pageMessage)) {
    sheet_ = new ExpenseSheet(background, buildForm(), host, QStringLiteral("Subscription"));
    sheet_->setObjectName(QStringLiteral("subscriptionSheet"));
}

QList<ExpenseSheet *> SubscriptionSheet::sheets() const { return {sheet_}; }

int SubscriptionSheet::rowNamed(const BudgetController &controller, const QString &name) {
    const QVector<SubscriptionRow> rows = controller.subscriptionsScreen(QDate::currentDate()).rows;
    for (int i = 0; i < rows.size(); ++i)
        if (rows.at(i).name.compare(name, Qt::CaseInsensitive) == 0) return i;
    return -1;
}

QWidget *SubscriptionSheet::buildForm() {
    auto *form = new QWidget;
    const SheetForm sheet = makeSheetForm(form, QStringLiteral("subscriptionForm"),
                                          QStringLiteral("Add subscription"));
    title_ = sheet.title;
    title_->setObjectName(QStringLiteral("subscriptionSheetTitle"));
    // "Cancel" would read as cancelling the subscription, which has its own button below.
    sheet.cancel->setText(QStringLiteral("Close"));
    sheet.cancel->setObjectName(QStringLiteral("closeSubscriptionSheet"));
    connect(sheet.cancel, &QPushButton::clicked, this, [this] { sheet_->dismiss(); });
    QVBoxLayout *layout = sheet.layout;

    name_ = makeField(QStringLiteral("subscriptionName"), QStringLiteral("Netflix"));
    name_->setMaxLength(kExpenseNameMaxLength);
    amount_ = makeField(QStringLiteral("subscriptionAmount"), QStringLiteral("0.00"));
    day_ = makeField(QStringLiteral("subscriptionDay"), QStringLiteral("1–31"));
    day_->setValidator(new QIntValidator(1, kLongestMonth, day_));
    category_ = makeExpenseCategoryPicker();
    category_->setObjectName(QStringLiteral("subscriptionCategory"));

    auto *fields = makeForm();
    addField(fields, QStringLiteral("Name"), name_);
    addField(fields, QStringLiteral("Amount ($)"), amount_);
    addField(fields, QStringLiteral("Day of month"), day_);
    auto *hint = makeLabel(QStringLiteral("A shorter month charges on its last day."), 11, false, true);
    hint->setWordWrap(true);
    fields->addRow(hint);
    addField(fields, QStringLiteral("Category"), category_);
    layout->addLayout(fields);

    feedback_ = makeFeedbackLabel(QStringLiteral("subscriptionFeedback"));
    layout->addWidget(feedback_);
    auto *saveButton = makeButton(QStringLiteral("Save"), true);
    saveButton->setObjectName(QStringLiteral("saveSubscription"));
    saveButton->setMinimumHeight(44);
    layout->addWidget(saveButton);
    cancelSubscription_ = makeButton(QStringLiteral("Cancel subscription"));
    cancelSubscription_->setObjectName(QStringLiteral("cancelSubscription"));
    cancelSubscription_->setProperty("destructive", true);
    cancelSubscription_->setMinimumHeight(44);
    cancelSubscription_->setAutoDefault(false);
    layout->addWidget(cancelSubscription_);

    connect(saveButton, &QPushButton::clicked, this, &SubscriptionSheet::save);
    for (QLineEdit *field : {name_, amount_, day_})
        connect(field, &QLineEdit::returnPressed, this, &SubscriptionSheet::save);
    connect(cancelSubscription_, &QPushButton::clicked, this, &SubscriptionSheet::askCancel);
    return form;
}

void SubscriptionSheet::openAdd(QWidget *source) { open(source, -1); }

void SubscriptionSheet::openEdit(QWidget *source, int row) { open(source, row); }

void SubscriptionSheet::open(QWidget *source, int row) {
    if (sheet_->isVisible()) return;
    QString category = QStringLiteral("Subscriptions");
    if (row >= 0) {
        const std::optional<SubscriptionForm> form = controller_.subscriptionForm(row);
        if (!form) return;
        name_->setText(form->name);
        amount_->setText(form->amount);
        day_->setText(form->billingDay);
        category = form->category;
    } else {
        name_->clear();
        amount_->clear();
        day_->clear();
    }
    editing_ = row;
    editingName_ = name_->text();
    const int index = category_->findData(category);
    if (index >= 0) category_->setCurrentIndex(index);
    title_->setText(row >= 0 ? QStringLiteral("Edit subscription") : QStringLiteral("Add subscription"));
    cancelSubscription_->setVisible(row >= 0);
    setInlineMessage(feedback_, {}, false);
    sheet_->open(source, name_);
}

bool SubscriptionSheet::showMessage(const QString &text, bool isError) {
    if (!sheet_->acceptsInput()) return false;
    setInlineMessage(feedback_, text, isError);
    sheet_->positionPanel();
    return true;
}

void SubscriptionSheet::save() {
    if (!sheet_->acceptsInput()) return;
    // The row is looked up by the name the sheet opened with, not the number it opened with:
    // a charge posting since then can reorder the card's rows.
    const int row = editing_ >= 0 ? rowNamed(controller_, editingName_) : -1;
    if (editing_ >= 0 && row < 0) return showChanged();
    closeIfDone(controller_.saveSubscription(
        {row, name_->text(), amount_->text(), category_->currentData().toString(), day_->text()},
        QDate::currentDate()));
}

void SubscriptionSheet::showChanged() {
    setInlineMessage(feedback_, QStringLiteral("This subscription changed. Close the sheet and open it again."),
                     true);
    sheet_->positionPanel();
}

void SubscriptionSheet::askCancel() {
    if (!sheet_->acceptsInput()) return;
    if (!confirmCancelSubscription(host_, editingName_)) return;
    // Looked up after the question, which runs an event loop in which charges can post.
    const int row = rowNamed(controller_, editingName_);
    if (row < 0) return showChanged();
    closeIfDone(controller_.cancelSubscription(row));
}

void SubscriptionSheet::closeIfDone(bool done) {
    if (!done) return;
    pageMessage_(feedback_->text(), feedback_->property("error").toBool());
    setInlineMessage(feedback_, {}, false);
    sheet_->dismiss();
}
