// The Set up your month sheet and its bill rows.
#include "MonthSetupSheet.h"

#include "ExpenseSheet.h"
#include "TransactionsPage.h"

#include <QIntValidator>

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
    for (const BillRowFields &row : rows_)
        entries.append({row.name->text(), row.amount->text(), row.dueDay->text()});
    return entries;
}

QList<QWidget *> BillRows::focusChain() const {
    QList<QWidget *> chain{addBill_};
    for (const BillRowFields &row : rows_) chain << row.name << row.amount << row.dueDay << row.remove;
    return chain;
}

void BillRows::addRow(const BillEntry &bill) {
    // Two lines, so the due day fits next to the amount on the narrowest window: the name and
    // remove, then the amount and the day of the month it is due.
    auto *container = new QWidget;
    auto *lines = new QVBoxLayout(container);
    lines->setContentsMargins(0, 0, 0, 0);
    lines->setSpacing(8);
    auto *nameLine = new QHBoxLayout;
    nameLine->setSpacing(8);
    auto *amountLine = new QHBoxLayout;
    amountLine->setSpacing(8);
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
    auto *dueDay = new QLineEdit(bill.dueDay);
    dueDay->setObjectName(QStringLiteral("billDueDay"));
    dueDay->setProperty("formField", true);
    dueDay->setPlaceholderText(QStringLiteral("Due day"));
    dueDay->setValidator(new QIntValidator(1, 31, dueDay));
    dueDay->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    dueDay->setMinimumHeight(44);
    dueDay->setFixedWidth(112);
    auto *remove = new QPushButton(QStringLiteral("✕"));
    remove->setObjectName(QStringLiteral("removeBill"));
    remove->setFixedSize(44, 44);
    remove->setAutoDefault(false);
    remove->setToolTip(QStringLiteral("Remove bill"));
    // The amount, due day and remove buttons say which bill they belong to.
    const auto nameFields = [amount, dueDay, remove](const QString &text) {
        const QString billName = text.trimmed();
        amount->setAccessibleName(billName.isEmpty() ? QStringLiteral("Bill amount ($)")
                                                     : QStringLiteral("%1 amount ($)").arg(billName));
        dueDay->setAccessibleName(billName.isEmpty() ? QStringLiteral("Due day of the month")
                                                     : QStringLiteral("Due day of the month for %1").arg(billName));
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
    nameLine->addWidget(name, 1);
    nameLine->addWidget(remove);
    amountLine->addWidget(amount);
    amountLine->addWidget(makeLabel(QStringLiteral("Due day"), 11, false, true));
    amountLine->addWidget(dueDay);
    amountLine->addStretch(1);
    lines->addLayout(nameLine);
    lines->addLayout(amountLine);
    rowsLayout_->addWidget(container);
    rows_.append({container, name, amount, dueDay, remove});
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
    setObjectName(QStringLiteral("monthSetupSheet"));
    QVBoxLayout *layout = form.layout;
    cancel_ = form.cancel;
    connect(cancel_, &QPushButton::clicked, this, [this] { sheet_->dismiss(); });

    money_ = new QLineEdit;
    money_->setObjectName(QStringLiteral("monthlyMoney"));
    layout->addWidget(makeAmountCard(QStringLiteral("monthlyMoneyCard"),
                                     QStringLiteral("Monthly money"), money_));
    auto *help = makeHint(QStringLiteral("This can be your income, your allowance, or the most you "
                                         "want to spend this month."));
    help->setObjectName(QStringLiteral("monthlyMoneyHelp"));
    layout->addWidget(help);
    connect(money_, &QLineEdit::textChanged, this, &MonthSetupSheet::updatePreview);

    bills_ = new BillRows;
    bills_->setChangeHandler([this] {
        updatePreview();
        updateTabOrder();
    });
    layout->addWidget(bills_);

    leftToBudget_ = makeLabel(QString(), 12, true);
    leftToBudget_->setObjectName(QStringLiteral("monthLeftToBudget"));
    leftToBudget_->setTextFormat(Qt::PlainText);
    leftToBudget_->setWordWrap(true);
    leftToBudget_->hide();
    layout->addWidget(leftToBudget_);
    leftToBudgetDetail_ = makeHint();
    leftToBudgetDetail_->setObjectName(QStringLiteral("monthLeftToBudgetDetail"));
    leftToBudgetDetail_->setTextFormat(Qt::PlainText);
    leftToBudgetDetail_->hide();
    layout->addWidget(leftToBudgetDetail_);

    feedback_ = makeFeedbackLabel(QStringLiteral("monthSetupFeedback"));
    layout->addWidget(feedback_);
    save_ = makeButton(QStringLiteral("Save"), true);
    save_->setObjectName(QStringLiteral("saveMonthSetup"));
    save_->setMinimumHeight(44);
    connect(save_, &QPushButton::clicked, this, &MonthSetupSheet::save);
    connect(money_, &QLineEdit::returnPressed, this, &MonthSetupSheet::save);
    layout->addWidget(save_);
    skip_ = makeButton(QStringLiteral("Skip for now"));
    skip_->setObjectName(QStringLiteral("skipMonthSetup"));
    skip_->setProperty("pageBack", true);
    skip_->setFlat(true);
    skip_->setAutoDefault(false);
    connect(skip_, &QPushButton::clicked, this, &MonthSetupSheet::skip);
    layout->addWidget(skip_, 0, Qt::AlignHCenter);

    sheet_ = new ExpenseSheet(background, this, parent, QStringLiteral("Set up your month"));
    sheet_->setDismissHandler([this] {
        if (firstRun_) skip();
        else sheet_->dismiss();
    });
}

void MonthSetupSheet::open(QWidget *source, bool firstRun, QWidget *afterSave, const QDate &month) {
    if (sheet_->isVisible()) return;
    firstRun_ = firstRun;
    afterSave_ = afterSave;
    month_ = month.isValid() ? month : QDate::currentDate();
    const MonthPlanForm form = controller_.monthPlanForm();
    money_->setText(form.monthlyMoney);
    // Suggested names cost nothing: a bill left without an amount is not saved.
    bills_->setBills(firstRun && form.bills.isEmpty()
                         ? QVector<BillEntry>{{QStringLiteral("Rent"), QString()},
                                              {QStringLiteral("Utilities"), QString()},
                                              {QStringLiteral("Phone"), QString()}}
                         : form.bills);
    cancel_->setVisible(!firstRun);
    skip_->setVisible(firstRun);
    setInlineMessage(feedback_, {}, false);
    updatePreview();
    updateTabOrder();
    sheet_->open(source, money_);
}

bool MonthSetupSheet::showMessage(const QString &text, bool isError) {
    if (!sheet_->acceptsInput()) return false;
    setInlineMessage(feedback_, text, isError);
    sheet_->positionPanel();
    return true;
}

void MonthSetupSheet::updatePreview() {
    // Empty while the amount is empty or does not parse, which hides both lines.
    const LeftToBudgetPreview preview = controller_.previewLeftToBudget(
        money_->text(), bills_->bills(), month_.year(), month_.month());
    leftToBudget_->setText(preview.line);
    leftToBudget_->setProperty("negative", preview.negative);
    leftToBudget_->style()->unpolish(leftToBudget_);
    leftToBudget_->style()->polish(leftToBudget_);
    leftToBudgetDetail_->setText(preview.detail);
    leftToBudget_->setVisible(!preview.line.isEmpty());
    leftToBudgetDetail_->setVisible(!preview.detail.isEmpty());
    // The panel fits its form, so it grows or shrinks with the lines.
    sheet_->positionPanel();
}

void MonthSetupSheet::updateTabOrder() {
    // Tab follows what shows on screen, which changes when a bill is added.
    QList<QWidget *> chain{cancel_, money_};
    chain << bills_->focusChain() << save_ << skip_;
    for (qsizetype i = 1; i < chain.size(); ++i) QWidget::setTabOrder(chain.at(i - 1), chain.at(i));
}

void MonthSetupSheet::save() {
    if (!sheet_->acceptsInput()) return;
    // A decision that keeps the plan returns to the monthly money, the amount it is about.
    view_->expectDecision(money_, [this](DecisionChoice choice) {
        const bool saved = controller_.resolveDecision(choice);
        if (saved) closeAfterSave();
        return saved;
    });
    if (controller_.saveMonthPlan({money_->text(), bills_->bills()})) {
        closeAfterSave();
    } else {
        // Back to the money field, with the error showing below the form.
        money_->setFocus();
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
