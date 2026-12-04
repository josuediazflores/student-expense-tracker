// The Dining page's sheets.
#include "DiningSheets.h"

#include "BudgetView.h"
#include "ExpenseSheet.h"
#include "TransactionsPage.h"

#include <QGridLayout>
#include <QRegularExpression>

namespace {
// Seven plan pills wrap to rows of three, which fits a 390 px window.
constexpr int kPlanColumns = 3;
// A quarter is 10 weeks of classes plus finals; this is only where the end date starts when
// no preset quarter fits today.
constexpr int kDefaultQuarterDays = 80;

QLineEdit *makeField(const QString &name, const QString &placeholder = {}) {
    auto *edit = new QLineEdit;
    edit->setObjectName(name);
    edit->setProperty("formField", true);
    edit->setPlaceholderText(placeholder);
    return edit;
}

// A small muted label over a 44 px field; returns the label.
QLabel *addLabeled(QVBoxLayout *layout, const QString &text, QWidget *field) {
    auto *pair = new QVBoxLayout;
    pair->setSpacing(4);
    auto *label = makeLabel(text, 11, false, true);
    label->setWordWrap(true);
    label->setBuddy(field);
    pair->addWidget(label);
    field->setMinimumHeight(44);
    field->setAccessibleName(text);
    pair->addWidget(field);
    layout->addLayout(pair);
    return label;
}

QLabel *makeHint(const QString &text) {
    auto *hint = makeLabel(text, 11, false, true);
    hint->setWordWrap(true);
    return hint;
}

QPushButton *makeSaveButton(const QString &name, const QString &text) {
    auto *save = makeButton(text, true);
    save->setObjectName(name);
    save->setMinimumHeight(44);
    return save;
}

QDateEdit *makeDateField(const QString &name, const QDate &date) {
    auto *edit = makeDateEdit(date);
    edit->setObjectName(name);
    return edit;
}
}  // namespace

DiningSheets::DiningSheets(BudgetController &controller, QWidget *background, BudgetView *host,
                           std::function<void(const QString &, bool)> pageMessage)
    : QObject(host), controller_(controller), host_(host),
      pageMessage_(std::move(pageMessage)) {
    const auto dock = [&](QWidget *form, const QString &name, const QString &title) {
        auto *sheet = new ExpenseSheet(background, form, host, title);
        sheet->setObjectName(name);
        return sheet;
    };
    setup_.sheet = dock(makeSetupForm(), QStringLiteral("diningSetupSheet"), QStringLiteral("Set up quarter"));
    balance_.sheet = dock(makeBalanceForm(), QStringLiteral("diningBalanceSheet"), QStringLiteral("Update balance"));
    entry_.sheet = dock(makeEntryForm(), QStringLiteral("diningEntrySheet"), QStringLiteral("Edit entry"));
    addMoney_.sheet = dock(makeAddMoneyForm(), QStringLiteral("diningAddMoneySheet"), QStringLiteral("Add money"));
}

QList<ExpenseSheet *> DiningSheets::sheets() const {
    return {setup_.sheet, balance_.sheet, entry_.sheet, addMoney_.sheet};
}

bool DiningSheets::showMessage(const QString &text, bool isError) {
    for (const Sheet *open : {&setup_, &balance_, &entry_, &addMoney_}) {
        if (!open->sheet->acceptsInput()) continue;
        setInlineMessage(open->feedback, text, isError);
        open->sheet->positionPanel();
        return true;
    }
    return false;
}

void DiningSheets::save(const Sheet &sheet, QWidget *field, bool mayAsk,
                        const std::function<bool()> &call) {
    if (!sheet.sheet->acceptsInput()) return;
    if (mayAsk) {
        // A budget the top-up takes over asks first; the answer saves and closes like a plain save.
        host_->expectDecision(field, [this, sheet](DecisionChoice choice) {
            const bool saved = controller_.resolveDecision(choice);
            if (saved) closeSaved(sheet);
            return saved;
        });
    }
    if (call()) closeSaved(sheet);
    else field->setFocus();
}

void DiningSheets::closeSaved(const Sheet &sheet) {
    pageMessage_(sheet.feedback->text(), sheet.feedback->property("error").toBool());
    setInlineMessage(sheet.feedback, {}, false);
    sheet.sheet->dismiss();
}

DiningSheets::WalletPills DiningSheets::makeWalletPills(const QString &prefix) {
    auto *row = new QWidget;
    auto *rows = new QVBoxLayout(row);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(4);
    rows->addWidget(makeLabel(QStringLiteral("Points from"), 11, false, true));
    auto *pills = new QHBoxLayout;
    pills->setSpacing(8);
    auto *resident = makeChoicePill(QStringLiteral("Resident"), prefix + QStringLiteral("Resident"));
    auto *diningPlus = makeChoicePill(QStringLiteral("Dining Plus"), prefix + QStringLiteral("DiningPlus"));
    resident->setChecked(true);
    auto *group = new QButtonGroup(row);
    group->addButton(resident);
    group->addButton(diningPlus);
    pills->addWidget(resident, 1);
    pills->addWidget(diningPlus, 1);
    rows->addLayout(pills);
    return {row, resident, diningPlus};
}

// Set up quarter -------------------------------------------------------------------------

QWidget *DiningSheets::makeSetupForm() {
    auto *form = new QWidget;
    const SheetForm sheet = makeSheetForm(form, QStringLiteral("diningSetupForm"),
                                          QStringLiteral("Set up quarter"));
    setupTitle_ = sheet.title;
    connect(sheet.cancel, &QPushButton::clicked, this, [this] { setup_.sheet->dismiss(); });
    QVBoxLayout *layout = sheet.layout;

    layout->addWidget(makeLabel(QStringLiteral("Meal plan"), 11, false, true));
    plansBox_ = new QWidget;
    plansBox_->setObjectName(QStringLiteral("diningPlans"));
    plansLayout_ = new QGridLayout(plansBox_);
    plansLayout_->setContentsMargins(0, 0, 0, 0);
    plansLayout_->setSpacing(8);
    for (int column = 0; column < kPlanColumns; ++column) plansLayout_->setColumnStretch(column, 1);
    plans_ = new QButtonGroup(plansBox_);
    layout->addWidget(plansBox_);

    name_ = makeField(QStringLiteral("diningSetupName"), QStringLiteral("Winter 2027"));
    addLabeled(layout, QStringLiteral("Quarter"), name_);
    start_ = makeDateField(QStringLiteral("diningSetupStart"), QDate::currentDate());
    addLabeled(layout, QStringLiteral("First day of classes"), start_);
    end_ = makeDateField(QStringLiteral("diningSetupEnd"), QDate::currentDate());
    addLabeled(layout, QStringLiteral("Last day of finals"), end_);
    points_ = makeField(QStringLiteral("diningSetupPoints"), QStringLiteral("0.00"));
    addLabeled(layout, QStringLiteral("Points for the quarter"), points_);
    carried_ = makeField(QStringLiteral("diningSetupCarried"), QStringLiteral("0.00"));
    addLabeled(layout, QStringLiteral("Carried over from last quarter"), carried_);
    layout->addWidget(makeHint(QStringLiteral("Up to 100 points carry from Fall to Winter and Winter to Spring, and from the Law Fall semester to Spring.")));
    setAside_ = makeField(QStringLiteral("diningSetupSetAside"), QStringLiteral("0.00"));
    addLabeled(layout, QStringLiteral("Keep some points for later"), setAside_);
    layout->addWidget(makeHint(QStringLiteral("Optional. The daily pace leaves these out, like points you want for The Cellar Market at the end.")));

    setup_.feedback = makeFeedbackLabel(QStringLiteral("diningSetupFeedback"));
    layout->addWidget(setup_.feedback);
    auto *saveButton = makeSaveButton(QStringLiteral("diningSetupSave"), QStringLiteral("Save quarter"));
    layout->addWidget(saveButton);
    const auto saveSetup = [this] {
        save(setup_, points_, false, [this] {
            return controller_.saveDiningQuarter({setupEditing_, plan_, name_->text(), points_->text(),
                                                  carried_->text(), setAside_->text(), start_->date(),
                                                  end_->date()});
        });
    };
    connect(saveButton, &QPushButton::clicked, this, saveSetup);
    for (QLineEdit *field : {name_, points_, carried_, setAside_}) connect(field, &QLineEdit::returnPressed, this, saveSetup);
    return form;
}

// The pills are rebuilt from the controller's list each time, so a new plan there shows up here.
void DiningSheets::showPlans(const DiningSetupForm &form) {
    clearRows(plansLayout_);
    plan_ = form.plan;
    int index = 0;
    for (const DiningPlanOption &option : form.plans) {
        QString id = option.plan;
        id.remove(QRegularExpression(QStringLiteral("[^A-Za-z]")));
        auto *pill = makeChoicePill(option.plan, QStringLiteral("diningPlan") + id);
        pill->setChecked(option.plan == form.plan);
        plans_->addButton(pill);
        // Picking a plan fills its points and, when it has one, its term; Custom empties the
        // points and leaves the typed name and dates alone. Editing a quarter only ever changes
        // the points, and Custom keeps the ones typed, so a plan change never moves its dates.
        connect(pill, &QPushButton::clicked, this, [this, option] {
            const bool editing = setupEditing_ >= 0;
            plan_ = option.plan;
            if (!(editing && option.points.isEmpty())) points_->setText(option.points);
            if (editing || option.name.isEmpty()) return;
            name_->setText(option.name);
            start_->setDate(option.start);
            end_->setDate(option.end);
        });
        plansLayout_->addWidget(pill, index / kPlanColumns, index % kPlanColumns);
        ++index;
    }
}

void DiningSheets::openSetup(QWidget *source, bool editCurrent) {
    if (setup_.sheet->isVisible()) return;
    const QDate today = QDate::currentDate();
    const DiningSetupForm form = controller_.diningSetupForm(today, editCurrent);
    setupEditing_ = form.editing;
    setupTitle_->setText(form.editing >= 0 ? QStringLiteral("Edit quarter") : QStringLiteral("Set up quarter"));
    showPlans(form);
    name_->setText(form.name);
    start_->setDate(form.start.isValid() ? form.start : today);
    end_->setDate(form.end.isValid() ? form.end : today.addDays(kDefaultQuarterDays));
    points_->setText(form.points);
    carried_->setText(form.carried);
    setAside_->setText(form.setAside);
    setInlineMessage(setup_.feedback, {}, false);
    setup_.sheet->open(source, name_);
}

// Update balance -------------------------------------------------------------------------

QWidget *DiningSheets::makeBalanceForm() {
    auto *form = new QWidget;
    const SheetForm sheet = makeSheetForm(form, QStringLiteral("diningBalanceForm"),
                                          QStringLiteral("Update balance"));
    connect(sheet.cancel, &QPushButton::clicked, this, [this] { balance_.sheet->dismiss(); });
    QVBoxLayout *layout = sheet.layout;

    balanceAmount_ = makeField(QStringLiteral("diningBalanceAmount"), QStringLiteral("0.00"));
    addLabeled(layout, QStringLiteral("What does your wallet say?"), balanceAmount_);
    balanceDate_ = makeDateField(QStringLiteral("diningBalanceDate"), QDate::currentDate());
    addLabeled(layout, QStringLiteral("Date"), balanceDate_);
    balanceLogged_ = makeHint({});
    balanceLogged_->setObjectName(QStringLiteral("diningBalanceLogged"));
    layout->addWidget(balanceLogged_);
    balanceWallet_ = makeWalletPills(QStringLiteral("diningBalance"));
    layout->addWidget(balanceWallet_.row);
    connect(balanceWallet_.resident, &QPushButton::toggled, this, [this] { showLoggedBalance(); });

    balance_.feedback = makeFeedbackLabel(QStringLiteral("diningBalanceFeedback"));
    layout->addWidget(balance_.feedback);
    auto *saveButton = makeSaveButton(QStringLiteral("diningBalanceSave"), QStringLiteral("Save balance"));
    layout->addWidget(saveButton);
    const auto saveBalance = [this] {
        save(balance_, balanceAmount_, false, [this] {
            return controller_.updateDiningBalance(balanceAmount_->text(), balanceDate_->date(),
                                                   balanceWallet_.diningPlus->isChecked());
        });
    };
    connect(saveButton, &QPushButton::clicked, this, saveBalance);
    connect(balanceAmount_, &QLineEdit::returnPressed, this, saveBalance);
    return form;
}

void DiningSheets::showLoggedBalance() {
    balanceLogged_->setText(QStringLiteral("The app has %1")
                                .arg(balanceWallet_.resident->isChecked() ? residentBalance_ : diningPlusBalance_));
}

void DiningSheets::openBalance(QWidget *source) {
    if (balance_.sheet->isVisible()) return;
    const QDate today = QDate::currentDate();
    const DiningScreen screen = controller_.diningScreen(today);
    // After the quarter ended, the wallet reading belongs on its last day.
    balanceDate_->setDate(screen.hasQuarter && today > screen.end ? screen.end : today);
    residentBalance_ = screen.pointsLeft;
    diningPlusBalance_ = screen.diningPlus;
    balanceAmount_->clear();
    balanceWallet_.resident->setChecked(true);
    showLoggedBalance();
    setInlineMessage(balance_.feedback, {}, false);
    balance_.sheet->open(source, balanceAmount_);
}

// Editing an entry ------------------------------------------------------------------------------

QWidget *DiningSheets::makeEntryForm() {
    auto *form = new QWidget;
    const SheetForm sheet = makeSheetForm(form, QStringLiteral("diningEntryForm"),
                                          QStringLiteral("Edit entry"));
    entryTitle_ = sheet.title;
    connect(sheet.cancel, &QPushButton::clicked, this, [this] { entry_.sheet->dismiss(); });
    QVBoxLayout *layout = sheet.layout;

    entryAmount_ = makeField(QStringLiteral("diningEntryAmount"), QStringLiteral("0.00"));
    entryAmountLabel_ = addLabeled(layout, QStringLiteral("Amount"), entryAmount_);
    entryDate_ = makeDateField(QStringLiteral("diningEntryDate"), QDate::currentDate());
    addLabeled(layout, QStringLiteral("Date"), entryDate_);

    entryWallet_ = makeWalletPills(QStringLiteral("diningEntry"));
    layout->addWidget(entryWallet_.row);

    entry_.feedback = makeFeedbackLabel(QStringLiteral("diningEntryFeedback"));
    layout->addWidget(entry_.feedback);
    auto *saveButton = makeSaveButton(QStringLiteral("diningEntrySave"), QStringLiteral("Save"));
    layout->addWidget(saveButton);
    entryDelete_ = makeButton(QStringLiteral("Delete"));
    entryDelete_->setObjectName(QStringLiteral("diningEntryDelete"));
    entryDelete_->setProperty("destructive", true);
    entryDelete_->setMinimumHeight(44);
    entryDelete_->setAutoDefault(false);
    layout->addWidget(entryDelete_);

    const auto saveEntry = [this] {
        const bool topUp = entryType_ == DiningEntryType::DiningPlusTopUp;
        save(entry_, entryAmount_, topUp, [this, topUp] {
            // A top-up's wallet is fixed: it only ever adds to Dining Plus.
            return controller_.updateDiningEntry(entryRow_, entryAmount_->text(), entryDate_->date(),
                                                 entryPlace_, topUp || entryWallet_.diningPlus->isChecked());
        });
    };
    connect(saveButton, &QPushButton::clicked, this, saveEntry);
    connect(entryAmount_, &QLineEdit::returnPressed, this, saveEntry);
    // The question comes after the sheet has slid away; a "no" leaves the entry as it was.
    connect(entryDelete_, &QPushButton::clicked, this, [this] {
        if (!entry_.sheet->acceptsInput()) return;
        const int row = entryRow_;
        entry_.sheet->dismiss();
        controller_.requestDeleteDiningEntry(row);
    });
    return form;
}

void DiningSheets::openEntry(QWidget *source, int row) {
    if (entry_.sheet->isVisible()) return;
    const std::optional<DiningEntryForm> entry = controller_.diningEntryForm(row);
    if (!entry) return;
    entryRow_ = row;
    entryType_ = entry->type;
    entryPlace_ = entry->place;
    const bool topUp = entryType_ == DiningEntryType::DiningPlusTopUp;
    const bool balanceUpdate = entryType_ == DiningEntryType::BalanceUpdate;
    entryTitle_->setText(topUp ? QStringLiteral("Edit Dining Plus top-up")
                               : QStringLiteral("Edit balance update"));
    const QString amountLabel = balanceUpdate ? QStringLiteral("Points") : QStringLiteral("Amount ($)");
    entryAmountLabel_->setText(amountLabel);
    entryAmount_->setAccessibleName(amountLabel);
    entryAmount_->setText(entry->amount);
    entryDate_->setDate(entry->date);
    entryWallet_.row->setVisible(!topUp);
    (entry->diningPlus ? entryWallet_.diningPlus : entryWallet_.resident)->setChecked(true);
    setInlineMessage(entry_.feedback, {}, false);
    entry_.sheet->open(source, entryAmount_);
}

// Add money ----------------------------------------------------------------------------------

QWidget *DiningSheets::makeAddMoneyForm() {
    auto *form = new QWidget;
    const SheetForm sheet = makeSheetForm(form, QStringLiteral("diningAddMoneyForm"),
                                          QStringLiteral("Add Dining Plus money"));
    connect(sheet.cancel, &QPushButton::clicked, this, [this] { addMoney_.sheet->dismiss(); });
    QVBoxLayout *layout = sheet.layout;

    addMoneyAmount_ = makeField(QStringLiteral("diningAddMoneyAmount"), QStringLiteral("0.00"));
    addLabeled(layout, QStringLiteral("Amount ($)"), addMoneyAmount_);
    addMoneyDate_ = makeDateField(QStringLiteral("diningAddMoneyDate"), QDate::currentDate());
    addLabeled(layout, QStringLiteral("Date"), addMoneyDate_);
    layout->addWidget(makeHint(QStringLiteral("This also saves a Dining Plus expense in Dining points, because it is real money.")));

    addMoney_.feedback = makeFeedbackLabel(QStringLiteral("diningAddMoneyFeedback"));
    layout->addWidget(addMoney_.feedback);
    auto *saveButton = makeSaveButton(QStringLiteral("diningAddMoneySave"), QStringLiteral("Add money"));
    layout->addWidget(saveButton);
    const auto saveMoney = [this] {
        save(addMoney_, addMoneyAmount_, true, [this] {
            return controller_.addDiningPlus(addMoneyAmount_->text(), addMoneyDate_->date());
        });
    };
    connect(saveButton, &QPushButton::clicked, this, saveMoney);
    connect(addMoneyAmount_, &QLineEdit::returnPressed, this, saveMoney);
    return form;
}

void DiningSheets::openAddMoney(QWidget *source) {
    if (addMoney_.sheet->isVisible()) return;
    addMoneyAmount_->clear();
    addMoneyDate_->setDate(QDate::currentDate());
    setInlineMessage(addMoney_.feedback, {}, false);
    addMoney_.sheet->open(source, addMoneyAmount_);
}
