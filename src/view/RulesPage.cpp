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

// A built-in rule's on/off control: the rule's text on the left, a rounded switch on the
// right, and the whole row is the click target. It stays a QCheckBox so the page, the
// keyboard and screen readers treat it as one.
class RuleSwitch : public QCheckBox {
public:
    explicit RuleSwitch(const QString &text) : QCheckBox(text) {
        // The default Minimum policy makes the layout use sizeHint (the full text width) as the
        // minimum, so one long rule would widen the whole page. The row elides instead.
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    }

    QSize sizeHint() const override {
        return {fontMetrics().horizontalAdvance(plainText()) + kTextInset + kGap + kTrackWidth + kEnd,
                kRowHeight};
    }
    QSize minimumSizeHint() const override {
        return {kMinimumTextWidth + kTextInset + kGap + kTrackWidth + kEnd, kRowHeight};
    }

protected:
    bool hitButton(const QPoint &pos) const override { return rect().contains(pos); }

    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const bool dark = Theme::isDark(palette());
        const QColor accent = Theme::accentColor(palette());
        painter.setPen(Qt::NoPen);
        if (isDown()) {
            painter.setBrush(Theme::fillColor(dark));
            painter.drawRoundedRect(rect(), kRowRadius, kRowRadius);
        }
        if (hasFocus()) {
            painter.setPen(QPen(accent, 2));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(rect().adjusted(1, 1, -1, -1), kRowRadius, kRowRadius);
            painter.setPen(Qt::NoPen);
        }

        const QRect track(width() - kEnd - kTrackWidth, (height() - kTrackHeight) / 2,
                          kTrackWidth, kTrackHeight);
        painter.setBrush(isChecked() ? accent : Theme::scrollThumbColor(dark));
        painter.drawRoundedRect(track, kTrackHeight / 2.0, kTrackHeight / 2.0);
        const int knobY = track.top() + (kTrackHeight - kKnobSize) / 2;
        const int knobX = isChecked() ? track.right() + 1 - kKnobInset - kKnobSize
                                      : track.left() + kKnobInset;
        painter.setBrush(isChecked() ? QColor(Theme::textOnAccent(accent)) : QColor(Qt::white));
        painter.drawEllipse(QRect(knobX, knobY, kKnobSize, kKnobSize));

        const QRect textRect(kTextInset, 0, track.left() - kGap - kTextInset, height());
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
                         fontMetrics().elidedText(plainText(), Qt::ElideRight, textRect.width()));
    }

private:
    static constexpr int kRowHeight = 44;
    static constexpr int kRowRadius = 12;
    static constexpr int kTextInset = 8;
    static constexpr int kGap = 12;
    static constexpr int kEnd = 8;
    static constexpr int kMinimumTextWidth = 80;
    static constexpr int kTrackWidth = 44;
    static constexpr int kTrackHeight = 26;
    static constexpr int kKnobSize = 20;
    static constexpr int kKnobInset = 3;

    // The page doubles an ampersand so the text is not read as a shortcut; it is drawn
    // here as typed.
    QString plainText() const { return QString(text()).replace(QStringLiteral("&&"), QStringLiteral("&")); }
};
}  // namespace

std::optional<bool> askToChangeExisting(QWidget *parent, int count, const QString &category) {
    AskSheet sheet(parent, QStringLiteral("Change existing transactions?"),
                   count == 1 ? QStringLiteral("Also change this one to %1?").arg(category)
                              : QStringLiteral("Also change these %1 to %2?").arg(count).arg(category),
                   QStringLiteral("Only new ones leaves saved transactions as they are."));
    sheet.setAnimated(sheetsAnimate(*parent));
    auto *change = sheet.addChoice(QStringLiteral("Change them"), AskSheet::Role::Primary);
    auto *onlyNew = sheet.addChoice(QStringLiteral("Only new ones"), AskSheet::Role::Plain);
    sheet.addChoice(QStringLiteral("Cancel"), AskSheet::Role::Cancel);
    sheet.setDefaultChoice(change);
    const QPushButton *clicked = sheet.ask();
    if (clicked == change) return true;
    if (clicked == onlyNew) return false;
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
    // A first Escape in a search with text clears it; the next one goes back.
    connect(escape, &QShortcut::activated, this, [this] {
        if (search_->hasFocus() && !search_->text().isEmpty())
            search_->clear();
        else
            goBack();
    });

    auto *content = new QWidget;
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(14);
    auto *heading = new QVBoxLayout;
    heading->setSpacing(4);
    heading->addWidget(makeLabel(QStringLiteral("Category Rules"), 23, true));
    auto *explain = makeLabel(QStringLiteral("Your rules are checked first. Built-in rules can be "
                                             "turned off."),
                              12, false, true);
    explain->setWordWrap(true);
    heading->addWidget(explain);
    contentLayout->addLayout(heading);
    feedback_ = makeFeedbackLabel(QStringLiteral("rulesFeedback"));
    contentLayout->addWidget(feedback_);

    search_ = new QLineEdit;
    search_->setObjectName(QStringLiteral("rulesSearch"));
    search_->setPlaceholderText(QStringLiteral("Search rules"));
    search_->setAccessibleName(QStringLiteral("Search rules by name or category"));
    search_->setClearButtonEnabled(true);
    search_->setMinimumHeight(44);
    // A pill, like the other rounded controls; the app sheet supplies the colors.
    search_->setStyleSheet(
        QStringLiteral("QLineEdit#rulesSearch { border-radius: 22px; padding: 0 16px; }"));
    contentLayout->addWidget(search_);
    clearSearch_ = makeButton(QStringLiteral("Clear search"));
    clearSearch_->setObjectName(QStringLiteral("rulesClearSearch"));
    clearSearch_->setMinimumHeight(44);
    clearSearch_->hide();
    contentLayout->addWidget(clearSearch_, 0, Qt::AlignLeft);
    connect(search_, &QLineEdit::textChanged, this, [this] { refresh(); });
    connect(clearSearch_, &QPushButton::clicked, this, [this] {
        search_->clear();
        search_->setFocus();
    });

    auto *addRule = makeButton(QStringLiteral("Add rule"));
    addRule->setObjectName(QStringLiteral("addRuleButton"));
    addRule->setMinimumHeight(44);
    addRule->setProperty("focusKey", QStringLiteral("addRule"));
    userEmpty_ = makeLabel(QStringLiteral("No rules yet. Add one here, or change a named "
                                          "transaction's category and choose Always."),
                           12, false, true);
    userEmpty_->setObjectName(QStringLiteral("userRulesEmpty"));
    userEmpty_->setWordWrap(true);
    contentLayout->addWidget(makeSection(yours_, RulesSection::Yours, QStringLiteral("Your rules"),
                                         QStringLiteral("userRules"), addRule, userEmpty_));
    connect(addRule, &QPushButton::clicked, this, [this, addRule] {
        openCreateRule(QString(), QString(), addRule, feedback_, [this](const QString &matchText,
                                                             const QString &category,
                                                             bool changeExisting) {
            return controller_.addRule(matchText, category, changeExisting);
        });
    });

    contentLayout->addWidget(makeSection(builtIn_, RulesSection::BuiltIn,
                                         QStringLiteral("Built-in rules"),
                                         QStringLiteral("builtInRules"), nullptr, nullptr));
    contentLayout->addStretch(1);
    auto *scroll = makeClearScroll(content);
    scroll->setObjectName(QStringLiteral("rulesScroll"));
    layout->addWidget(scroll, 1);

    ruleSheet_ = new ExpenseSheet(pages, makeRuleForm(), sheetHost, QStringLiteral("Create rule"));
    ruleSheet_->setObjectName(QStringLiteral("createRuleSheet"));
}

QWidget *RulesPage::makeSection(Section &section, RulesSection which, const QString &title,
                                const QString &name, QPushButton *addRule, QLabel *empty) {
    auto *card = new QWidget;
    card->setObjectName(name + QStringLiteral("Card"));
    card->setProperty("pageCard", true);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(8, 8, 8, 12);
    layout->setSpacing(6);

    // The header is one button holding three labels, so a tap anywhere on it folds the
    // section and a screen reader reads the button's name instead of the pieces.
    section.header = new QPushButton;
    section.header->setObjectName(name + QStringLiteral("Header"));
    section.header->setAutoDefault(true);  // so Return toggles it, as Space does
    section.header->setMinimumHeight(48);
    section.header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    section.header->setStyleSheet(QStringLiteral("QPushButton { border-radius: 14px; }"));
    auto *inside = new QHBoxLayout(section.header);
    inside->setContentsMargins(14, 0, 14, 0);
    inside->setSpacing(8);
    auto *titleLabel = makeLabel(title, 15, true);
    section.count = makeLabel(QString(), 12, false, true);
    section.count->setObjectName(name + QStringLiteral("Count"));
    section.chevron = makeLabel(QString(), 16, false, true);
    section.chevron->setFixedWidth(18);
    section.chevron->setAlignment(Qt::AlignCenter);
    for (QLabel *label : {titleLabel, section.count, section.chevron})
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
    inside->addWidget(titleLabel, 1);
    inside->addWidget(section.count);
    inside->addWidget(section.chevron);
    connect(section.header, &QPushButton::clicked, this, [this, which] { toggleSection(which); });

    auto *top = new QHBoxLayout;
    top->setSpacing(8);
    top->addWidget(section.header, 1);
    if (addRule) top->addWidget(addRule);
    layout->addLayout(top);

    section.list = new QWidget;
    section.list->setObjectName(name + QStringLiteral("List"));
    auto *list = new QVBoxLayout(section.list);
    list->setContentsMargins(8, 0, 8, 0);
    list->setSpacing(6);
    section.rows = new QVBoxLayout;
    section.rows->setSpacing(0);
    list->addLayout(section.rows);
    section.noMatch = makeLabel(QString(), 12, false, true);
    section.noMatch->setObjectName(name + QStringLiteral("NoMatch"));
    section.noMatch->setTextFormat(Qt::PlainText);
    section.noMatch->setWordWrap(true);
    list->addWidget(section.noMatch);
    if (empty) list->addWidget(empty);
    layout->addWidget(section.list);
    return card;
}

void RulesPage::toggleSection(RulesSection which) {
    Section &section = which == RulesSection::Yours ? yours_ : builtIn_;
    const bool fold = section.open;
    // Folded during a search, it stays closed for the rest of that search even though the
    // search finds rows in it.
    section.closedThisSearch = fold && !search_->text().simplified().isEmpty();
    // An unchanged fold saves nothing and so shows nothing; the page still has to follow.
    if (!controller_.setRulesSectionCollapsed(which, fold)) refresh();
}

void RulesPage::showSection(Section &section, const QString &title, int shown, int total,
                            bool savedCollapsed, const QString &search) {
    const bool searching = !search.isEmpty();
    section.open = rulesSectionOpen(savedCollapsed, searching, shown, section.closedThisSearch);
    const QString count = rulesCountText(shown, total, searching);
    section.count->setText(count);
    section.chevron->setText(section.open ? QStringLiteral("▾") : QStringLiteral("▸"));
    section.header->setAccessibleName(QStringLiteral("%1, %2, %3")
                                          .arg(title, count,
                                               section.open ? QStringLiteral("expanded")
                                                            : QStringLiteral("collapsed")));
    section.list->setVisible(section.open);
    // A word-wrapped label's minimum width is its longest unbreakable word, so a long pasted
    // search would widen the whole page past a phone screen; cap what is echoed back.
    constexpr int kMaxEchoedSearchWidth = 200;
    const QString echoed = section.noMatch->fontMetrics().elidedText(search, Qt::ElideMiddle,
                                                                     kMaxEchoedSearchWidth);
    section.noMatch->setText(QStringLiteral("No rules match \"%1\".").arg(echoed));
    section.noMatch->setVisible(section.open && searching && shown == 0 && total > 0);
}

void RulesPage::open(QWidget *source) {
    source_ = source;
    search_->clear();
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
    const RulesScreen screen = controller_.rulesScreen(search_->text());
    const bool searching = !screen.search.isEmpty();
    if (!searching) yours_.closedThisSearch = builtIn_.closedThisSearch = false;
    for (QVBoxLayout *rows : {yours_.rows, builtIn_.rows}) {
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
    for (const RuleRow &rule : screen.userRules)
        addRow(yours_.rows, makeUserRuleRow(rule, screen.userTotal, searching));
    userEmpty_->setVisible(screen.userTotal == 0);
    for (const RuleRow &rule : screen.builtInRules) addRow(builtIn_.rows, makeBuiltInRuleRow(rule));

    showSection(yours_, QStringLiteral("Your rules"), int(screen.userRules.size()),
                screen.userTotal, screen.userCollapsed, screen.search);
    showSection(builtIn_, QStringLiteral("Built-in rules"), int(screen.builtInRules.size()),
                screen.builtInTotal, screen.builtInCollapsed, screen.search);
    clearSearch_->setVisible(searching && screen.userRules.isEmpty() && screen.builtInRules.isEmpty());

    if (pendingFocus_.isEmpty()) return;
    if (QWidget *widget = focusKeyWidget(pendingFocus_))
        widget->setFocus();
    else if (searching)
        search_->setFocus();  // the rule the focus was on is hidden by the search now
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

QWidget *RulesPage::makeUserRuleRow(const RuleRow &rule, int total, bool searching) {
    // Edit and Delete act on the rule's place among all the student's rules, which a search
    // that hides earlier rules does not change.
    const int row = rule.row;
    const int count = total;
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
    // Moving a rule past rules the search hides would look like nothing happened.
    up->setVisible(!searching);
    down->setVisible(!searching);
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
    auto *toggle = new RuleSwitch(QString(text).replace(QLatin1Char('&'), QStringLiteral("&&")));
    toggle->setObjectName(QStringLiteral("builtInRuleSwitch"));
    toggle->setAccessibleName(QStringLiteral("Built-in rule: %1 to %2").arg(rule.matchText, rule.category));
    QFont font = toggle->font();
    font.setPointSize(12);  // the size of the student's own rules' category text
    toggle->setFont(font);
    toggle->setToolTip(text);  // the row elides a long rule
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
    if (editingRow_ >= 0) {
        QWidget *edit = focusKeyWidget(QStringLiteral("edit:") + QString::number(editingRow_));
        // The search may now hide the edited rule; keep the focus on the page, as refresh() does.
        if (!edit && !search_->text().simplified().isEmpty()) edit = search_;
        ruleSheet_->setReturnFocus(edit);
    }
    ruleSheet_->dismiss();
    if (returnFeedback_) moveMessage(ruleMessage_, returnFeedback_);
}
