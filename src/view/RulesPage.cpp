// The Rules page and the Create rule sheet.
#include "RulesPage.h"

#include "BudgetPageStack.h"
#include "CategoryRules.h"
#include "ExpenseSheet.h"
#include "SpendingWidgets.h"
#include "TransactionsPage.h"

namespace {
// The Create rule sheet lists this many matches; the count covers the rest.
constexpr int kShownMatches = 5;
}  // namespace

std::optional<bool> askToChangeExisting(QWidget *parent, int count, const QString &category) {
    QMessageBox box(parent);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(QStringLiteral("Change existing transactions?"));
    box.setText(count == 1 ? QStringLiteral("Also change this one to %1?").arg(category)
                           : QStringLiteral("Also change these %1 to %2?").arg(count).arg(category));
    box.setInformativeText(QStringLiteral("Only new ones leaves saved transactions as they are."));
    auto *change = box.addButton(QStringLiteral("Change them"), QMessageBox::AcceptRole);
    auto *onlyNew = box.addButton(QStringLiteral("Only new ones"), QMessageBox::NoRole);
    auto *cancel = box.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(change);
    box.setEscapeButton(cancel);
    box.exec();
    if (box.clickedButton() == change) return true;
    if (box.clickedButton() == onlyNew) return false;
    return std::nullopt;
}

RulesPage::RulesPage(BudgetController &controller, BudgetPageStack *pages, QWidget *mainPage,
                     QWidget *sheetHost)
    : controller_(controller), pages_(pages), mainPage_(mainPage) {
    setObjectName(QStringLiteral("rulesPage"));
    auto *layout = makePageLayout(this);
    back_ = makeButton(QStringLiteral("← Transactions"));
    back_->setObjectName(QStringLiteral("rulesBack"));
    back_->setProperty("pageBack", true);
    back_->setAccessibleName(QStringLiteral("Back to Transactions"));
    back_->setFlat(true);
    layout->addWidget(back_, 0, Qt::AlignLeft);
    connect(back_, &QPushButton::clicked, this, &RulesPage::goBack);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &RulesPage::goBack);

    auto *content = new QWidget;
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(14);
    auto *heading = new QVBoxLayout;
    heading->setSpacing(4);
    heading->addWidget(makeLabel(QStringLiteral("Rules"), 23, true));
    auto *explain = makeLabel(QStringLiteral("Your rules are checked first. Built-in rules can be "
                                             "turned off."),
                              12, false, true);
    explain->setWordWrap(true);
    heading->addWidget(explain);
    contentLayout->addLayout(heading);
    feedback_ = makeFeedbackLabel(QStringLiteral("rulesFeedback"));
    contentLayout->addWidget(feedback_);

    auto *userCard = new QWidget;
    userCard->setObjectName(QStringLiteral("userRulesCard"));
    userCard->setProperty("pageCard", true);
    auto *user = new QVBoxLayout(userCard);
    user->setContentsMargins(16, 12, 16, 12);
    user->setSpacing(6);
    auto *userHeading = new QHBoxLayout;
    userHeading->addWidget(makeLabel(QStringLiteral("Your rules"), 17, true), 1);
    auto *addRule = makeButton(QStringLiteral("Add rule"));
    addRule->setObjectName(QStringLiteral("addRuleButton"));
    addRule->setMinimumHeight(44);
    addRule->setProperty("focusKey", QStringLiteral("addRule"));
    userHeading->addWidget(addRule);
    user->addLayout(userHeading);
    userRows_ = new QVBoxLayout;
    userRows_->setSpacing(0);
    user->addLayout(userRows_);
    userEmpty_ = makeLabel(QStringLiteral("No rules yet. Add one here, or change a named "
                                          "transaction's category and choose Always."),
                           12, false, true);
    userEmpty_->setObjectName(QStringLiteral("userRulesEmpty"));
    userEmpty_->setWordWrap(true);
    user->addWidget(userEmpty_);
    contentLayout->addWidget(userCard);
    connect(addRule, &QPushButton::clicked, this, [this, addRule] {
        openCreateRule(QString(), QString(), addRule, feedback_, [this](const QString &matchText,
                                                             const QString &category,
                                                             bool changeExisting) {
            return controller_.addRule(matchText, category, changeExisting);
        });
    });

    auto *builtInCard = new QWidget;
    builtInCard->setObjectName(QStringLiteral("builtInRulesCard"));
    builtInCard->setProperty("pageCard", true);
    auto *builtIn = new QVBoxLayout(builtInCard);
    builtIn->setContentsMargins(16, 12, 16, 12);
    builtIn->setSpacing(6);
    builtIn->addWidget(makeLabel(QStringLiteral("Built-in rules"), 17, true));
    builtInRows_ = new QVBoxLayout;
    builtInRows_->setSpacing(0);
    builtIn->addLayout(builtInRows_);
    contentLayout->addWidget(builtInCard);
    contentLayout->addStretch(1);
    auto *scroll = makeClearScroll(content);
    scroll->setObjectName(QStringLiteral("rulesScroll"));
    layout->addWidget(scroll, 1);

    ruleSheet_ = new ExpenseSheet(pages, makeRuleForm(), sheetHost, QStringLiteral("Create rule"));
    ruleSheet_->setObjectName(QStringLiteral("createRuleSheet"));
}

void RulesPage::open(QWidget *source) {
    source_ = source;
    setInlineMessage(feedback_, {}, false);
    pages_->showPage(this);
    back_->setFocus();
}

void RulesPage::goBack() {
    pages_->showPage(mainPage_);
    if (source_) source_->setFocus();
    source_.clear();
}

void RulesPage::refresh() {
    const RulesScreen screen = controller_.rulesScreen();
    for (QVBoxLayout *rows : {userRows_, builtInRows_}) {
        while (QLayoutItem *item = rows->takeAt(0)) {
            // A row's own button may be sending the click that caused this refresh.
            if (QWidget *widget = item->widget()) {
                widget->hide();
                widget->deleteLater();
            }
            delete item;
        }
    }
    // Shown at once rather than when the layout gets to it, so the focus can move to them.
    const auto addRow = [](QVBoxLayout *rows, QWidget *row) {
        rows->addWidget(row);
        row->show();
    };
    const int count = int(screen.userRules.size());
    for (int row = 0; row < count; ++row)
        addRow(userRows_, makeUserRuleRow(row, screen.userRules.at(row), count));
    userEmpty_->setVisible(screen.userRules.isEmpty());
    for (const RuleRow &rule : screen.builtInRules) addRow(builtInRows_, makeBuiltInRuleRow(rule));

    if (pendingFocus_.isEmpty()) return;
    if (QWidget *widget = focusKeyWidget(pendingFocus_)) widget->setFocus();
    pendingFocus_.clear();
}

QWidget *RulesPage::focusKeyWidget(const QString &key) const {
    for (QWidget *widget : findChildren<QWidget *>())
        if (widget->isVisibleTo(this) && widget->property("focusKey").toString() == key) return widget;
    return nullptr;
}

QPushButton *RulesPage::makeRowButton(const QString &text, const QString &name,
                                      const QString &accessibleName, const QString &focusKey) {
    auto *button = makeButton(text);
    button->setObjectName(name);
    button->setAccessibleName(accessibleName);
    button->setToolTip(accessibleName);
    button->setProperty("focusKey", focusKey);
    button->setMinimumSize(44, 44);
    return button;
}

QWidget *RulesPage::makeUserRuleRow(int row, const RuleRow &rule, int count) {
    auto *container = new QWidget;
    container->setObjectName(QStringLiteral("userRuleRow"));
    container->setProperty("recentExpenseRow", true);
    container->setAccessibleName(QStringLiteral("%1 to %2").arg(rule.matchText, rule.category));
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(0, 8, 0, 8);
    layout->setSpacing(6);
    auto *text = new QHBoxLayout;
    text->setSpacing(8);
    auto *match = new ElidedLabel(rule.matchText);
    QFont bold = match->font();
    bold.setPointSize(13);
    bold.setBold(true);
    match->setFont(bold);
    match->setToolTip(rule.matchText);
    text->addWidget(match, 1);
    auto *category = makeLabel(QStringLiteral("→ %1").arg(rule.category), 12, false, true);
    category->setTextFormat(Qt::PlainText);
    text->addWidget(category);
    layout->addLayout(text);

    auto *actions = new QHBoxLayout;
    actions->setSpacing(8);
    const QString key = QString::number(row);
    auto *up = makeRowButton(QStringLiteral("↑"), QStringLiteral("moveRuleUp"),
                             QStringLiteral("Move %1 up").arg(rule.matchText),
                             QStringLiteral("up:") + key);
    auto *down = makeRowButton(QStringLiteral("↓"), QStringLiteral("moveRuleDown"),
                               QStringLiteral("Move %1 down").arg(rule.matchText),
                               QStringLiteral("down:") + key);
    up->setEnabled(row > 0);
    down->setEnabled(row + 1 < count);
    auto *edit = makeRowButton(QStringLiteral("Edit"), QStringLiteral("editRule"),
                               QStringLiteral("Edit %1 rule").arg(rule.matchText),
                               QStringLiteral("edit:") + key);
    auto *remove = makeRowButton(QStringLiteral("Delete"), QStringLiteral("deleteRule"),
                                 QStringLiteral("Delete %1 rule").arg(rule.matchText),
                                 QStringLiteral("delete:") + key);
    remove->setProperty("destructive", true);
    actions->addWidget(up);
    actions->addWidget(down);
    actions->addStretch(1);
    actions->addWidget(edit);
    actions->addWidget(remove);
    layout->addLayout(actions);

    // After a move the focus follows the rule to its new place, on the same arrow unless
    // that arrow is now disabled.
    connect(up, &QPushButton::clicked, this, [this, row] {
        const int to = row - 1;
        pendingFocus_ = (to == 0 ? QStringLiteral("down:") : QStringLiteral("up:")) + QString::number(to);
        if (!controller_.moveRule(row, to)) pendingFocus_.clear();
    });
    connect(down, &QPushButton::clicked, this, [this, row, count] {
        const int to = row + 1;
        pendingFocus_ = (to == count - 1 ? QStringLiteral("up:") : QStringLiteral("down:")) + QString::number(to);
        if (!controller_.moveRule(row, to)) pendingFocus_.clear();
    });
    connect(edit, &QPushButton::clicked, this, [this, row, rule, edit] {
        editingRow_ = row;
        editingMatch_ = rule.matchText;
        returnFeedback_ = feedback_;
        openRuleSheet(QStringLiteral("Edit rule"), rule.matchText, rule.category, edit);
    });
    connect(remove, &QPushButton::clicked, this, [this, row, count, rule] {
        if (!confirmDeletion(this, QStringLiteral("Delete rule?"),
                             QStringLiteral("Delete the rule %1 → %2? Transactions keep the "
                                            "categories they have.")
                                 .arg(rule.matchText, rule.category),
                             QStringLiteral("Delete")))
            return;
        // The next rule moves up into this place; without one, Add rule is next.
        pendingFocus_ = row + 1 < count ? QStringLiteral("edit:") + QString::number(row)
                                        : QStringLiteral("addRule");
        if (!controller_.removeRule(row)) pendingFocus_.clear();
    });
    return container;
}

QWidget *RulesPage::makeBuiltInRuleRow(const RuleRow &rule) {
    const QString text = QStringLiteral("%1 → %2").arg(rule.matchText, rule.category);
    auto *toggle = new QCheckBox(QString(text).replace(QLatin1Char('&'), QStringLiteral("&&")));
    toggle->setObjectName(QStringLiteral("builtInRuleSwitch"));
    toggle->setAccessibleName(QStringLiteral("Built-in rule: %1 to %2").arg(rule.matchText, rule.category));
    toggle->setProperty("focusKey", QStringLiteral("builtIn:") + rule.matchText);
    toggle->setChecked(rule.enabled);
    toggle->setMinimumHeight(44);
    connect(toggle, &QCheckBox::toggled, this, [this, match = rule.matchText](bool enabled) {
        pendingFocus_ = QStringLiteral("builtIn:") + match;
        if (!controller_.setBuiltInRuleEnabled(match, enabled)) pendingFocus_.clear();
    });
    return toggle;
}

bool RulesPage::showMessage(const QString &text, bool isError) {
    if (ruleSheet_->acceptsInput()) {
        setInlineMessage(ruleMessage_, text, isError);
        ruleSheet_->positionPanel();
        return true;
    }
    if (pages_->currentWidget() != this) return false;
    setInlineMessage(feedback_, text, isError);
    return true;
}

QList<ExpenseSheet *> RulesPage::sheets() const { return {ruleSheet_}; }

QWidget *RulesPage::makeRuleForm() {
    auto *form = new QWidget;
    const SheetForm sheet = makeSheetForm(form, QStringLiteral("createRuleForm"),
                                          QStringLiteral("Create rule"));
    ruleTitle_ = sheet.title;
    QVBoxLayout *layout = sheet.layout;
    connect(sheet.cancel, &QPushButton::clicked, this, [this] { ruleSheet_->dismiss(); });

    auto *fields = makeForm();
    matchText_ = new QLineEdit;
    matchText_->setObjectName(QStringLiteral("ruleMatchText"));
    matchText_->setProperty("formField", true);
    matchText_->setPlaceholderText(QStringLiteral("Like Walmart"));
    matchText_->setMaxLength(int(maxRuleMatchLength));
    ruleCategory_ = new QComboBox;
    ruleCategory_->setObjectName(QStringLiteral("ruleCategory"));
    addField(fields, QStringLiteral("Name contains"), matchText_);
    addField(fields, QStringLiteral("Category"), ruleCategory_);
    matchText_->setMinimumHeight(44);
    ruleCategory_->setMinimumHeight(44);
    layout->addLayout(fields);

    matchCount_ = makeLabel(QString(), 13, true);
    matchCount_->setObjectName(QStringLiteral("ruleMatchCount"));
    matchCount_->setWordWrap(true);
    layout->addWidget(matchCount_);
    auto *matchList = new QWidget;
    matchList->setObjectName(QStringLiteral("ruleMatches"));
    matches_ = new QVBoxLayout(matchList);
    matches_->setContentsMargins(0, 0, 0, 0);
    matches_->setSpacing(4);
    layout->addWidget(matchList);
    ruleMessage_ = makeLabel(QString(), 11);
    ruleMessage_->setObjectName(QStringLiteral("ruleFeedback"));
    ruleMessage_->setAccessibleDescription(QStringLiteral("Rule message"));
    ruleMessage_->setTextFormat(Qt::PlainText);
    ruleMessage_->setWordWrap(true);
    ruleMessage_->hide();
    layout->addWidget(ruleMessage_);

    saveRule_ = makeButton(QStringLiteral("Save rule"), true);
    saveRule_->setObjectName(QStringLiteral("saveRule"));
    saveRule_->setMinimumHeight(44);
    layout->addWidget(saveRule_);
    connect(saveRule_, &QPushButton::clicked, this, &RulesPage::saveRule);
    connect(matchText_, &QLineEdit::returnPressed, saveRule_, &QPushButton::click);
    connect(matchText_, &QLineEdit::textChanged, this, &RulesPage::updatePreview);
    connect(ruleCategory_, &QComboBox::currentIndexChanged, this, &RulesPage::updatePreview);
    return form;
}

void RulesPage::openCreateRule(const QString &matchText, const QString &category,
                               QWidget *source, QLabel *feedback, SaveRule save) {
    editingRow_ = -1;
    editingMatch_.clear();
    save_ = std::move(save);
    returnFeedback_ = feedback;
    openRuleSheet(QStringLiteral("Create rule"), matchText, category, source);
}

void RulesPage::openRuleSheet(const QString &title, const QString &matchText,
                              const QString &category, QWidget *source) {
    ruleTitle_->setText(title);
    ruleSheet_->setAccessibleName(title);
    {
        const QSignalBlocker blocker(ruleCategory_);
        ruleCategory_->clear();
        ruleCategory_->addItems(controller_.rulesScreen().categories);
        ruleCategory_->setCurrentIndex(qMax(0, ruleCategory_->findText(category)));
    }
    {
        const QSignalBlocker blocker(matchText_);
        matchText_->setText(matchText);
    }
    setInlineMessage(ruleMessage_, {}, false);
    updatePreview();
    ruleSheet_->open(source, matchText_);
    matchText_->selectAll();
}

void RulesPage::updatePreview() {
    while (QLayoutItem *item = matches_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const QString matchText = matchText_->text();
    if (matchText.trimmed().isEmpty()) {
        matchCount_->setText(QStringLiteral("Type part of a name to see what it matches."));
        matchCount_->show();
        setInlineMessage(ruleMessage_, {}, false);
        ruleSheet_->positionPanel();
        return;
    }
    QString error;
    int count = 0;
    QVector<TransactionRow> matches;
    if (editingRow_ >= 0 && normalizedRuleText(matchText) == normalizedRuleText(editingMatch_)) {
        // The preview turns a rule's own text away as already taken, so an edit that keeps it
        // counts the names containing it with the Transactions search, which differs only for
        // a name with doubled spaces.
        TransactionFilter filter;
        filter.query = matchText.simplified();
        const TransactionsScreen screen = controller_.transactionsScreen(filter);
        for (const TransactionMonth &month : screen.months) matches += month.rows;
        count = screen.matchCount;
    } else {
        const RulePreview preview = controller_.previewRule(matchText, ruleCategory_->currentText());
        error = preview.error;
        count = preview.matchCount;
        matches = preview.matches;
    }
    setInlineMessage(ruleMessage_, error, true);
    matchCount_->setVisible(error.isEmpty());
    matchCount_->setText(count == 1 ? QStringLiteral("1 transaction matches")
                                    : QStringLiteral("%1 transactions match").arg(count));
    for (int i = 0; i < qMin(kShownMatches, int(matches.size())); ++i) {
        const TransactionRow &match = matches.at(i);
        auto *line = new QWidget;
        line->setObjectName(QStringLiteral("ruleMatch"));
        auto *lineLayout = new QHBoxLayout(line);
        lineLayout->setContentsMargins(0, 0, 0, 0);
        lineLayout->setSpacing(8);
        auto *title = new ElidedLabel(match.title);
        lineLayout->addWidget(title, 1);
        auto *details = makeLabel(QStringLiteral("%1 · %2").arg(match.date, match.amount), 11,
                                  false, true);
        details->setTextFormat(Qt::PlainText);
        lineLayout->addWidget(details);
        line->setAccessibleName(QStringLiteral("%1, %2, %3").arg(match.title, match.date, match.amount));
        matches_->addWidget(line);
    }
    if (count > kShownMatches) {
        auto *more = makeLabel(QStringLiteral("and %1 more").arg(count - kShownMatches),
                               11, false, true);
        matches_->addWidget(more);
    }
    ruleSheet_->positionPanel();
}

void RulesPage::saveRule() {
    if (!ruleSheet_->acceptsInput()) return;
    const QString matchText = matchText_->text();
    const QString category = ruleCategory_->currentText();
    bool saved = false;
    if (editingRow_ >= 0) {
        saved = controller_.updateRule(editingRow_, matchText, category);
    } else {
        const RulePreview preview = controller_.previewRule(matchText, category);
        if (!preview.error.isEmpty()) {
            setInlineMessage(ruleMessage_, preview.error, true);
            ruleSheet_->positionPanel();
            matchText_->setFocus();
            return;
        }
        bool changeExisting = false;
        if (preview.changeCount > 0) {
            const auto answer = askToChangeExisting(this, preview.changeCount, category);
            if (!answer) return;
            changeExisting = *answer;
        }
        saved = save_(matchText, category, changeExisting);
    }
    if (!saved) {
        matchText_->setFocus();
        return;
    }
    // The save rebuilt the list, so an edited rule's old Edit button is gone.
    if (editingRow_ >= 0)
        ruleSheet_->setReturnFocus(focusKeyWidget(QStringLiteral("edit:") + QString::number(editingRow_)));
    ruleSheet_->dismiss();
    if (returnFeedback_) moveMessage(ruleMessage_, returnFeedback_);
}
