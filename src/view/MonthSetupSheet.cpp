// The Set up your month sheet and its bill rows.
#include "MonthSetupSheet.h"

#include "ExpenseSheet.h"
#include "TransactionsPage.h"

#include <QButtonGroup>

namespace {
// A large "$ 0.00" field on a gray card, like the expense sheet's amount.
QWidget *makeAmountCard(const QString &cardName, const QString &title, QLineEdit *field) {
    auto *card = new QWidget;
    card->setObjectName(cardName);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(14, 10, 14, 10);
    layout->setSpacing(3);
    auto *label = makeLabel(title, 11, false, true);
    label->setBuddy(field);
    layout->addWidget(label);
    auto *row = new QHBoxLayout;
    row->setSpacing(4);
    row->addWidget(makeLabel(QStringLiteral("$"), 24, true, true));
    field->setAccessibleName(QStringLiteral("%1 ($)").arg(title));
    field->setPlaceholderText(QStringLiteral("0.00"));
    field->setFixedHeight(44);
    QFont amountFont = field->font();
    amountFont.setPointSize(24);
    amountFont.setBold(true);
    field->setFont(amountFont);
    row->addWidget(field, 1);
    layout->addLayout(row);
    return card;
}

QLabel *makeHint(const QString &text = {}) {
    auto *hint = makeLabel(text, 11, false, true);
    hint->setWordWrap(true);
    return hint;
}
}  // namespace

BillRows::BillRows() {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Fixed bills"), 13, true), 1);
    addBill_ = makeButton(QStringLiteral("Add bill"));
    addBill_->setObjectName(QStringLiteral("addBill"));
    addBill_->setMinimumHeight(44);
    addBill_->setAutoDefault(false);
    connect(addBill_, &QPushButton::clicked, this, [this] {
        addRow({});
        rows_.constLast().name->setFocus();
    });
    heading->addWidget(addBill_);
    layout->addLayout(heading);
    rowsLayout_ = new QVBoxLayout;
    rowsLayout_->setSpacing(8);
    layout->addLayout(rowsLayout_);
    noBills_ = makeHint(QStringLiteral("No fixed bills."));
    layout->addWidget(noBills_);
    layout->addWidget(makeHint(QStringLiteral("Rent, phone and other bills you pay every month. "
                                              "A bill with no amount is left out.")));
}

void BillRows::setBills(const QVector<BillEntry> &bills) {
    while (!rows_.isEmpty()) removeRow(rows_.constFirst().container);
    for (const BillEntry &bill : bills) addRow(bill);
}

QVector<BillEntry> BillRows::bills() const {
    QVector<BillEntry> entries;
    for (const BillRowFields &row : rows_) entries.append({row.name->text(), row.amount->text()});
    return entries;
}

QList<QWidget *> BillRows::focusChain() const {
    QList<QWidget *> chain{addBill_};
    for (const BillRowFields &row : rows_) chain << row.name << row.amount << row.remove;
    return chain;
}

void BillRows::addRow(const BillEntry &bill) {
    auto *container = new QWidget;
    auto *row = new QHBoxLayout(container);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    auto *name = new QLineEdit(bill.name);
    name->setProperty("formField", true);
    name->setPlaceholderText(QStringLiteral("Bill name"));
    name->setAccessibleName(QStringLiteral("Bill name"));
    name->setMinimumHeight(44);
    auto *amount = new QLineEdit(bill.amount);
    amount->setProperty("formField", true);
    amount->setPlaceholderText(QStringLiteral("$0.00"));
    amount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    amount->setMinimumHeight(44);
    amount->setFixedWidth(112);
    auto *remove = new QPushButton(QStringLiteral("✕"));
    remove->setObjectName(QStringLiteral("removeBill"));
    remove->setFixedSize(44, 44);
    remove->setAutoDefault(false);
    remove->setToolTip(QStringLiteral("Remove bill"));
    // The amount and remove buttons say which bill they belong to.
    const auto nameFields = [amount, remove](const QString &text) {
        const QString billName = text.trimmed();
        amount->setAccessibleName(billName.isEmpty() ? QStringLiteral("Bill amount ($)")
                                                     : QStringLiteral("%1 amount ($)").arg(billName));
        remove->setAccessibleName(billName.isEmpty() ? QStringLiteral("Remove bill")
                                                     : QStringLiteral("Remove %1").arg(billName));
    };
    nameFields(bill.name);
    connect(name, &QLineEdit::textChanged, this, [this, nameFields](const QString &text) {
        nameFields(text);
        notifyChanged();
    });
    connect(amount, &QLineEdit::textChanged, this, &BillRows::notifyChanged);
    connect(remove, &QPushButton::clicked, this, [this, container] {
        removeRow(container);
        addBill_->setFocus();
    });
    row->addWidget(name, 1);
    row->addWidget(amount);
    row->addWidget(remove);
    rowsLayout_->addWidget(container);
    rows_.append({container, name, amount, remove});
    noBills_->setVisible(false);
    updateGeometry();
    notifyChanged();
}

void BillRows::removeRow(QWidget *container) {
    for (qsizetype i = 0; i < rows_.size(); ++i) {
        if (rows_.at(i).container != container) continue;
        rows_.removeAt(i);
        break;
    }
    rowsLayout_->removeWidget(container);
    // Hidden now: deleteLater waits for the event loop, and the row must not linger on screen.
    container->hide();
    container->deleteLater();
    noBills_->setVisible(rows_.isEmpty());
    updateGeometry();
    notifyChanged();
}

void BillRows::notifyChanged() {
    if (changed_) changed_();
}

MonthSetupSheet::MonthSetupSheet(BudgetController &controller, QWidget *background,
                                 BudgetView *parent, QLabel *pageFeedback)
    : controller_(controller), view_(parent), pageFeedback_(pageFeedback) {
    const SheetForm form = makeSheetForm(this, QStringLiteral("monthSetupForm"),
                                         QStringLiteral("Set up your month"));
    layout_ = form.layout;
    cancel_ = form.cancel;
    connect(cancel_, &QPushButton::clicked, this, [this] { sheet_->dismiss(); });
    layout_->addWidget(makeHint(QStringLiteral("Choose what you plan to spend each month. Your "
                                               "category budgets share it.")));

    auto *question = makeLabel(QStringLiteral("How do you get money each month?"), 13, true);
    question->setWordWrap(true);
    layout_->addWidget(question);
    auto *choices = new QWidget;
    choices->setObjectName(QStringLiteral("monthSourceChoices"));
    auto *choiceRow = new QHBoxLayout(choices);
    choiceRow->setContentsMargins(3, 3, 3, 3);
    choiceRow->setSpacing(2);
    auto *group = new QButtonGroup(choices);
    const auto makeChoice = [&](const QString &name, const QString &text, const QString &meaning) {
        auto *button = new QPushButton(text);
        button->setObjectName(name);
        button->setProperty("periodSegment", true);
        button->setCheckable(true);
        button->setAutoDefault(false);
        button->setMinimumHeight(40);
        button->setAccessibleName(QStringLiteral("%1: %2").arg(text, meaning));
        group->addButton(button);
        choiceRow->addWidget(button, 1);
        return button;
    };
    sourceIncome_ = makeChoice(QStringLiteral("monthSourceIncome"), QStringLiteral("Income"),
                               QStringLiteral("a job or paycheck"));
    sourceAllowance_ = makeChoice(QStringLiteral("monthSourceAllowance"), QStringLiteral("Allowance"),
                                  QStringLiteral("family, aid or savings"));
    connect(sourceIncome_, &QPushButton::clicked, this, [this] { setSource(MoneySource::Income); });
    connect(sourceAllowance_, &QPushButton::clicked, this,
            [this] { setSource(MoneySource::Allowance); });
    layout_->addWidget(choices);
    sourceHint_ = makeHint();
    layout_->addWidget(sourceHint_);

    income_ = new QLineEdit;
    income_->setObjectName(QStringLiteral("monthlyIncome"));
    incomeSection_ = makeAmountCard(QStringLiteral("incomeAmountCard"),
                                    QStringLiteral("Monthly income"), income_);
    layout_->addWidget(incomeSection_);
    connect(income_, &QLineEdit::textChanged, this, [this] {
        updateBudgetSuggestion();
        updateSavings();
    });

    bills_ = new BillRows;
    bills_->setChangeHandler([this] {
        updateBudgetSuggestion();
        updateSavings();
        updateTabOrder();
        sheet_->positionPanel();
    });
    layout_->addWidget(bills_);

    budgetSection_ = new QWidget;
    auto *budgetLayout = new QVBoxLayout(budgetSection_);
    budgetLayout->setContentsMargins(0, 0, 0, 0);
    budgetLayout->setSpacing(6);
    budget_ = new QLineEdit;
    budget_->setObjectName(QStringLiteral("monthlyBudgetField"));
    budgetLayout->addWidget(makeAmountCard(QStringLiteral("budgetAmountCard"),
                                           QStringLiteral("Monthly budget"), budget_));
    budgetHint_ = makeHint();
    budgetLayout->addWidget(budgetHint_);
    savings_ = makeLabel(QString(), 12, true);
    savings_->setObjectName(QStringLiteral("monthSavingsLine"));
    savings_->setTextFormat(Qt::PlainText);
    savings_->setWordWrap(true);
    budgetLayout->addWidget(savings_);
    layout_->addWidget(budgetSection_);
    connect(budget_, &QLineEdit::textChanged, this, &MonthSetupSheet::updateSavings);
    // Clearing the field hands it back to the suggestion.
    connect(budget_, &QLineEdit::textEdited, this,
            [this](const QString &text) { budgetEdited_ = !text.isEmpty(); });

    feedback_ = makeFeedbackLabel(QStringLiteral("monthSetupFeedback"));
    layout_->addWidget(feedback_);
    save_ = makeButton(QStringLiteral("Save"), true);
    save_->setObjectName(QStringLiteral("saveMonthSetup"));
    save_->setMinimumHeight(44);
    connect(save_, &QPushButton::clicked, this, &MonthSetupSheet::save);
    connect(income_, &QLineEdit::returnPressed, this, &MonthSetupSheet::save);
    connect(budget_, &QLineEdit::returnPressed, this, &MonthSetupSheet::save);
    layout_->addWidget(save_);
    skip_ = makeButton(QStringLiteral("Skip for now"));
    skip_->setObjectName(QStringLiteral("skipMonthSetup"));
    skip_->setProperty("pageBack", true);
    skip_->setFlat(true);
    skip_->setAutoDefault(false);
    connect(skip_, &QPushButton::clicked, this, &MonthSetupSheet::skip);
    layout_->addWidget(skip_, 0, Qt::AlignHCenter);

    sheet_ = new ExpenseSheet(background, this, parent, QStringLiteral("Set up your month"));
    sheet_->setDismissHandler([this] {
        if (firstRun_) skip();
        else sheet_->dismiss();
    });
    setSource(MoneySource::Allowance);
}

void MonthSetupSheet::open(QWidget *source, bool firstRun, std::optional<MoneySource> choose,
                           QWidget *afterSave) {
    if (sheet_->isVisible()) return;
    firstRun_ = firstRun;
    afterSave_ = afterSave;
    const MonthPlanForm form = controller_.monthPlanForm();
    income_->setText(form.monthlyIncome);
    // Suggested names cost nothing: a bill left without an amount is not saved.
    bills_->setBills(firstRun && form.bills.isEmpty()
                         ? QVector<BillEntry>{{QStringLiteral("Rent"), QString()},
                                              {QStringLiteral("Utilities"), QString()},
                                              {QStringLiteral("Phone"), QString()}}
                         : form.bills);
    budget_->setText(form.monthlyBudget);
    budgetEdited_ = !form.monthlyBudget.isEmpty();
    setSource(choose.value_or(form.source));
    cancel_->setVisible(!firstRun);
    skip_->setVisible(firstRun);
    setInlineMessage(feedback_, {}, false);
    QWidget *firstField = this->source() == MoneySource::Income ? static_cast<QWidget *>(income_)
                                                                 : sourceAllowance_;
    sheet_->open(source, firstField);
}

bool MonthSetupSheet::showMessage(const QString &text, bool isError) {
    if (!sheet_->acceptsInput()) return false;
    setInlineMessage(feedback_, text, isError);
    sheet_->positionPanel();
    return true;
}

MoneySource MonthSetupSheet::source() const {
    return sourceIncome_->isChecked() ? MoneySource::Income : MoneySource::Allowance;
}

void MonthSetupSheet::setSource(MoneySource source) {
    const bool income = source == MoneySource::Income;
    (income ? sourceIncome_ : sourceAllowance_)->setChecked(true);
    sourceHint_->setText(income ? QStringLiteral("Money from a job or paycheck.")
                                : QStringLiteral("Money from family, financial aid or savings."));
    incomeSection_->setVisible(income);
    budgetHint_->setText(income ? QStringLiteral("What you plan to spend. It starts at your income "
                                                 "minus bills.")
                                : QStringLiteral("Your allowance: what you can spend each month."));
    // Income: income, bills, then the budget they leave. Allowance: the budget comes first
    // and the bills are optional.
    layout_->removeWidget(budgetSection_);
    layout_->insertWidget(layout_->indexOf(income ? static_cast<QWidget *>(bills_) : incomeSection_) + 1,
                          budgetSection_);
    updateBudgetSuggestion();
    updateSavings();
    updateTabOrder();
    sheet_->positionPanel();
}

void MonthSetupSheet::updateBudgetSuggestion() {
    if (source() != MoneySource::Income || budgetEdited_) return;
    budget_->setText(controller_.suggestedMonthlyBudget(income_->text(), bills_->bills()));
}

void MonthSetupSheet::updateSavings() {
    // An allowance has no income to save from.
    const QString incomeText = source() == MoneySource::Income ? income_->text() : QString();
    savings_->setText(controller_.monthPlanSavings(incomeText, bills_->bills(), budget_->text()));
    if (savings_->isHidden() == savings_->text().isEmpty()) return;
    savings_->setVisible(!savings_->text().isEmpty());
    // The panel fits its form, so it grows or shrinks with the line.
    sheet_->positionPanel();
}

void MonthSetupSheet::updateTabOrder() {
    // Tab follows what shows on screen, which changes when the budget moves or a bill is added.
    QList<QWidget *> chain{cancel_, sourceIncome_, sourceAllowance_, income_};
    if (source() == MoneySource::Income) chain << bills_->focusChain() << budget_;
    else chain << budget_ << bills_->focusChain();
    chain << save_ << skip_;
    for (qsizetype i = 1; i < chain.size(); ++i) QWidget::setTabOrder(chain.at(i - 1), chain.at(i));
}

void MonthSetupSheet::save() {
    if (!sheet_->acceptsInput()) return;
    // A decision that keeps the plan returns to the monthly budget, the amount it is about.
    view_->expectDecision(budget_, [this](DecisionChoice choice) {
        const bool saved = controller_.resolveDecision(choice);
        if (saved) closeAfterSave();
        return saved;
    });
    if (controller_.saveMonthPlan({source(), income_->text(), bills_->bills(), budget_->text()})) {
        closeAfterSave();
    } else {
        // Back to the path's first field, with the error showing below the form.
        (source() == MoneySource::Income ? income_ : budget_)->setFocus();
    }
}

void MonthSetupSheet::closeAfterSave() {
    moveMessage(feedback_, pageFeedback_);
    if (afterSave_) sheet_->setReturnFocus(afterSave_);
    sheet_->dismiss();
}

void MonthSetupSheet::skip() {
    if (!sheet_->acceptsInput()) return;
    // A failed save leaves the sheet open with the error, so the answer is not lost.
    if (controller_.skipIncomeSetup()) {
        moveMessage(feedback_, pageFeedback_);
        sheet_->dismiss();
    }
}
