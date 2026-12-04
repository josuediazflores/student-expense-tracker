#include "SpendingPlanSheet.h"

#include "ThemeTokens.h"

#include <QApplication>
#include <QBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QVariantAnimation>

namespace {
constexpr int kInset = 14;          // from the window's sides and bottom
constexpr int kMaxCardWidth = 420;
constexpr int kMargin = 20;         // inside the card
constexpr int kFooterGap = 14;      // between the content and the buttons
constexpr int kButtonHeight = 46;
constexpr int kScrimAlpha = 102;    // the black dim over the window, as AskSheet's

QString money(qint64 cents) {
    return QLocale(QLocale::English, QLocale::UnitedStates)
        .toCurrencyString(double(cents) / 100.0, QStringLiteral("$"), 2);
}

QLabel *makeText(const QString &text, int pointSize, QFont::Weight weight = QFont::Normal,
                 bool muted = false) {
    auto *label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setProperty("muted", muted);
    QFont font = label->font();
    font.setPointSize(pointSize);
    font.setWeight(weight);
    label->setFont(font);
    return label;
}

QVBoxLayout *makeColumn(QWidget *widget, int spacing) {
    auto *layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(spacing);
    return layout;
}

void clearLayout(QVBoxLayout *layout) {
    while (QLayoutItem *item = layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
}

// The category's icon on a soft tile of its colour, as the Budgets rows pair them.
class CategoryTile : public QWidget {
public:
    CategoryTile(const QString &category, bool dark) : category_(category), dark_(dark) {
        setFixedSize(36, 36);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    void setDark(bool dark) {
        dark_ = dark;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor color = Theme::categoryColor(category_, dark_);
        QColor tile = color;
        tile.setAlphaF(dark_ ? 0.26 : 0.16);
        painter.setPen(Qt::NoPen);
        painter.setBrush(tile);
        painter.drawRoundedRect(QRectF(rect()), 10, 10);
        const QIcon icon = QIcon::fromTheme(Theme::categoryIconName(category_));
        const QRect glyph = rect().adjusted(9, 9, -9, -9);
        if (icon.isNull()) {
            painter.setBrush(color);
            painter.drawEllipse(QRectF(glyph).adjusted(4, 4, -4, -4));
            return;
        }
        // The symbol takes the category's colour, so it reads in light and dark.
        const qreal ratio = devicePixelRatioF();
        QPixmap tinted = icon.pixmap(glyph.size(), ratio);
        QPainter tint(&tinted);
        tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tint.fillRect(tinted.rect(), color);
        tint.end();
        painter.drawPixmap(glyph, tinted);
    }

private:
    QString category_;
    bool dark_;
};

// A turning arc while Claude works; it runs only while shown.
class Spinner : public QWidget {
public:
    Spinner() {
        setFixedSize(30, 30);
        turn_.setStartValue(0.0);
        turn_.setEndValue(360.0);
        turn_.setDuration(900);
        turn_.setLoopCount(-1);
        QObject::connect(&turn_, &QVariantAnimation::valueChanged, this, [this] { update(); });
    }
    void setColor(const QColor &color) {
        color_ = color;
        update();
    }

protected:
    void showEvent(QShowEvent *) override { turn_.start(); }
    void hideEvent(QHideEvent *) override { turn_.stop(); }
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(color_, 3, Qt::SolidLine, Qt::RoundCap));
        const qreal angle = turn_.currentValue().toReal();
        painter.drawArc(QRectF(rect()).adjusted(3, 3, -3, -3), int(-angle * 16), 270 * 16);
    }

private:
    QVariantAnimation turn_;
    QColor color_;
};
}  // namespace

SpendingPlanSheet::SpendingPlanSheet(QWidget *parent, PlanClient &client, ApiKeyStore &keys,
                                     SpendingPlanSheetHooks hooks)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint),
      client_(client), keys_(keys), hooks_(std::move(hooks)), card_(new QWidget(this)) {
    setObjectName(QStringLiteral("spendingPlanSheet"));
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowTitle(QStringLiteral("Spending plan"));
    setAccessibleName(windowTitle());
    card_->setObjectName(QStringLiteral("planCard"));
    card_->installEventFilter(this);

    // The plan scrolls when it is taller than the window, so the buttons stay in view.
    scroll_ = new QScrollArea(card_);
    scroll_->setObjectName(QStringLiteral("planScroll"));
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->setWidgetResizable(true);
    scroll_->setFocusPolicy(Qt::NoFocus);
    scroll_->viewport()->setAutoFillBackground(false);
    body_ = new QWidget;
    body_->setObjectName(QStringLiteral("planBody"));
    body_->installEventFilter(this);
    auto *bodyLayout = makeColumn(body_, 14);

    // Made in reading order, so a screen reader hears each view top to bottom.
    bodyLayout->addWidget(makeText(QStringLiteral("Spending plan"), 19, QFont::DemiBold));

    intro_ = new QWidget;
    auto *intro = makeColumn(intro_, 6);
    intro->addWidget(makeText(QStringLiteral("Claude reads this period's budgets and spending and "
                                             "suggests budgets for 3 to 5 categories."),
                              13));
    intro->addWidget(makeText(QStringLiteral("Sends category totals only — never names, notes or tags."),
                              12, QFont::Normal, true));
    bodyLayout->addWidget(intro_);

    keyPage_ = new QWidget;
    auto *keyPage = makeColumn(keyPage_, 6);
    keyPage->addWidget(makeText(QStringLiteral("Anthropic API key"), 13, QFont::DemiBold));
    keyField_ = new QLineEdit;
    keyField_->setObjectName(QStringLiteral("planKeyField"));
    keyField_->setEchoMode(QLineEdit::Password);
    keyField_->setPlaceholderText(QStringLiteral("Paste your key"));
    keyField_->setAccessibleName(QStringLiteral("Anthropic API key"));
    connect(keyField_, &QLineEdit::returnPressed, this, [this] { saveKey(); });
    keyPage->addWidget(keyField_);
    keyError_ = makeText(QStringLiteral("Paste your key first."), 12);
    keyError_->setProperty("error", true);
    keyError_->hide();
    keyPage->addWidget(keyError_);
    keyPage->addWidget(makeText(QStringLiteral("Make one in the Anthropic Console. It is saved on this "
                                               "device only. Setting ANTHROPIC_API_KEY works too."),
                                12, QFont::Normal, true));
    bodyLayout->addWidget(keyPage_);

    loadingPage_ = new QWidget;
    auto *loading = makeColumn(loadingPage_, 10);
    auto *spinner = new Spinner;
    spinner->setObjectName(QStringLiteral("planSpinner"));
    spinner_ = spinner;
    loading->addSpacing(8);
    loading->addWidget(spinner_, 0, Qt::AlignHCenter);
    auto *working = makeText(QStringLiteral("Claude is making your plan…"), 13, QFont::Normal, true);
    working->setAlignment(Qt::AlignHCenter);
    loading->addWidget(working);
    loading->addSpacing(8);
    bodyLayout->addWidget(loadingPage_);

    // The weekly figure leads: the amount large, its label under it.
    resultPage_ = new QWidget;
    auto *result = makeColumn(resultPage_, 4);
    weekLeft_ = makeText(QString(), 30, QFont::Bold);
    weekLeft_->setObjectName(QStringLiteral("planWeekLeft"));
    result->addWidget(weekLeft_);
    result->addWidget(makeText(QStringLiteral("Left to spend this week"), 12, QFont::Normal, true));
    result->addSpacing(10);
    summary_ = makeText(QString(), 14);
    summary_->setObjectName(QStringLiteral("planSummary"));
    result->addWidget(summary_);
    result->addSpacing(10);
    rowsHeading_ = makeText(QString(), 12, QFont::DemiBold, true);
    result->addWidget(rowsHeading_);
    auto *rows = new QWidget;
    rows->setObjectName(QStringLiteral("planRows"));
    rows->setAttribute(Qt::WA_StyledBackground);
    rows_ = makeColumn(rows, 0);
    rows_->setContentsMargins(12, 4, 12, 4);
    result->addWidget(rows);
    bodyLayout->addWidget(resultPage_);

    errorPage_ = new QWidget;
    auto *errorPage = makeColumn(errorPage_, 6);
    errorPage->addWidget(makeText(QStringLiteral("No plan this time"), 15, QFont::DemiBold));
    error_ = makeText(QString(), 13);
    error_->setObjectName(QStringLiteral("planError"));
    errorPage->addWidget(error_);
    bodyLayout->addWidget(errorPage_);

    confirmPage_ = new QWidget;
    auto *confirm = makeColumn(confirmPage_, 8);
    confirmHeading_ = makeText(QString(), 15, QFont::DemiBold);
    confirm->addWidget(confirmHeading_);
    changes_ = new QVBoxLayout;
    changes_->setSpacing(6);
    confirm->addLayout(changes_);
    confirm->addWidget(makeText(QStringLiteral("Each change goes through the same checks as Add budget."),
                                12, QFont::Normal, true));
    bodyLayout->addWidget(confirmPage_);

    appliedPage_ = new QWidget;
    auto *applied = makeColumn(appliedPage_, 4);
    appliedText_ = makeText(QString(), 17, QFont::DemiBold);
    applied->addWidget(appliedText_);
    appliedDetail_ = makeText(QString(), 13, QFont::Normal, true);
    applied->addWidget(appliedDetail_);
    bodyLayout->addWidget(appliedPage_);

    // Which key is in use, under Idle and Error, so a refused key can be replaced.
    keyRow_ = new QWidget;
    auto *keyRow = new QHBoxLayout(keyRow_);
    keyRow->setContentsMargins(0, 0, 0, 0);
    keyNote_ = makeText(QString(), 12, QFont::Normal, true);
    keyRow->addWidget(keyNote_, 1);
    removeKey_ = new QPushButton(QStringLiteral("Remove key"));
    removeKey_->setObjectName(QStringLiteral("planRemoveKey"));
    removeKey_->setProperty("link", true);
    removeKey_->setCursor(Qt::PointingHandCursor);
    connect(removeKey_, &QPushButton::clicked, this, [this] { removeKey(); });
    keyRow->addWidget(removeKey_);
    bodyLayout->addWidget(keyRow_);
    scroll_->setWidget(body_);

    auto *footer = new QHBoxLayout;
    footer->setSpacing(10);
    auto *layout = new QVBoxLayout(card_);
    layout->setContentsMargins(kMargin, kMargin, kMargin, kMargin);
    layout->setSpacing(0);
    layout->addWidget(scroll_, 1);
    layout->addSpacing(kFooterGap);
    layout->addLayout(footer);
    // The secondary choice sits on the left, the primary on the right; one of each shows at a time.
    close_ = addButton(QStringLiteral("planClose"), QStringLiteral("Close"), false);
    cancel_ = addButton(QStringLiteral("planCancel"), QStringLiteral("Cancel"), false);
    back_ = addButton(QStringLiteral("planBack"), QStringLiteral("Back"), false);
    saveKey_ = addButton(QStringLiteral("planSaveKey"), QStringLiteral("Save key"), true);
    get_ = addButton(QStringLiteral("planGet"), QStringLiteral("Make my plan"), true);
    apply_ = addButton(QStringLiteral("planApply"), QStringLiteral("Apply as budgets"), true);
    retry_ = addButton(QStringLiteral("planRetry"), QStringLiteral("Try again"), true);
    confirm_ = addButton(QStringLiteral("planConfirm"), QStringLiteral("Set budgets"), true);
    done_ = addButton(QStringLiteral("planDone"), QStringLiteral("Done"), true);
    for (QPushButton *button : {close_, cancel_, back_, saveKey_, get_, apply_, retry_, confirm_, done_})
        footer->addWidget(button, 1);
    connect(close_, &QPushButton::clicked, this, &QDialog::reject);
    connect(cancel_, &QPushButton::clicked, this, [this] { cancelRequest(); });
    connect(back_, &QPushButton::clicked, this, [this] { setState(State::Result); });
    connect(saveKey_, &QPushButton::clicked, this, [this] { saveKey(); });
    connect(get_, &QPushButton::clicked, this, [this] { makePlan(); });
    connect(retry_, &QPushButton::clicked, this, [this] { makePlan(); });
    connect(apply_, &QPushButton::clicked, this, [this] {
        fillConfirm();
        setState(State::Confirm);
    });
    connect(confirm_, &QPushButton::clicked, this, [this] { apply(); });
    connect(done_, &QPushButton::clicked, this, &QDialog::accept);

    setDark(Theme::isDark(QApplication::palette()));
    setState(keys_.key().isEmpty() ? State::NeedsKey : State::Idle);
    if (parent) {
        parent->window()->installEventFilter(this);
        coverParentWindow();
    }
}

SpendingPlanSheet::~SpendingPlanSheet() {
    // The client must never call back into a sheet that is gone.
    if (state_ == State::Loading) client_.cancel();
}

QPushButton *SpendingPlanSheet::addButton(const QString &name, const QString &text, bool primary) {
    auto *button = new QPushButton(text, card_);
    button->setObjectName(name);
    button->setMinimumHeight(kButtonHeight);
    button->setProperty("primary", primary);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

void SpendingPlanSheet::setDark(bool dark) {
    dark_ = dark;
    const QColor accent = Theme::accentColor(QApplication::palette());
    QString style = QStringLiteral(R"(
        QScrollArea#planScroll, QWidget#planBody { background: transparent; border: none; }
        QWidget#planRows { background: @fill; border-radius: 14px; }
        QScrollBar:vertical { background: transparent; width: 7px; margin: 2px 0; border: none; }
        QScrollBar::handle:vertical { background: @thumb; min-height: 26px; border-radius: 3px; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; background: none; }
        QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
        QLabel { color: @text; background: transparent; }
        QLabel[muted="true"] { color: @muted; }
        QLabel[error="true"] { color: @over; }
        QPushButton {
            background: @fill; color: @text; border: 1px solid @fill;
            border-radius: 14px; padding: 0 14px; font-size: 14px;
        }
        QPushButton:hover { border-color: @grid; }
        QPushButton:focus { border: 2px solid @accent; }
        QPushButton:pressed { background: @grid; }
        QPushButton[primary="true"] {
            background: @accent; color: @onAccent; border-color: @accent; font-weight: 600;
        }
        QPushButton[primary="true"]:focus { border: 2px solid @onAccent; }
        QPushButton[link="true"] {
            background: transparent; border: none; color: @accent; padding: 4px 0; font-size: 12px;
        }
        QLineEdit {
            background: @fill; color: @text; border: 1px solid @fill;
            border-radius: 12px; padding: 0 12px; min-height: 42px;
            selection-background-color: @accent; selection-color: @onAccent;
        }
        QLineEdit:focus { border-color: @accent; }
    )");
    style.replace("@text", Theme::textColor(dark).name());
    style.replace("@muted", Theme::mutedColor(dark).name());
    style.replace("@over", Theme::negativeColor(dark).name());
    style.replace("@thumb", Theme::scrollThumbColor(dark).name());
    style.replace("@fill", Theme::fillColor(dark).name());
    style.replace("@grid", Theme::gridColor(dark).name());
    style.replace("@accent", accent.name());
    style.replace("@onAccent", Theme::textOnAccent(accent));
    // Qt repolishes for a new stylesheet only once the widget is polished.
    ensurePolished();
    setStyleSheet(style);
    static_cast<Spinner *>(spinner_)->setColor(accent);
    for (QWidget *glyph : glyphs_) static_cast<CategoryTile *>(glyph)->setDark(dark);
    update();
}

void SpendingPlanSheet::done(int result) {
    if (state_ == State::Loading) cancelRequest();
    QDialog::done(result);
}

void SpendingPlanSheet::setState(State state) {
    state_ = state;
    const bool envKey = keys_.fromEnvironment();
    const bool hasKey = !keys_.key().isEmpty();
    intro_->setVisible(state == State::NeedsKey || state == State::Idle || state == State::Loading);
    keyPage_->setVisible(state == State::NeedsKey);
    loadingPage_->setVisible(state == State::Loading);
    resultPage_->setVisible(state == State::Result);
    errorPage_->setVisible(state == State::Error);
    confirmPage_->setVisible(state == State::Confirm);
    appliedPage_->setVisible(state == State::Applied);
    keyRow_->setVisible(hasKey && (state == State::Idle || state == State::Error));
    keyNote_->setText(envKey ? QStringLiteral("Using the key in ANTHROPIC_API_KEY.")
                             : QStringLiteral("Using your saved key."));
    removeKey_->setVisible(!envKey);

    close_->setVisible(state == State::NeedsKey || state == State::Idle || state == State::Result ||
                       state == State::Error);
    cancel_->setVisible(state == State::Loading);
    back_->setVisible(state == State::Confirm);
    saveKey_->setVisible(state == State::NeedsKey);
    get_->setVisible(state == State::Idle);
    apply_->setVisible(state == State::Result);
    retry_->setVisible(state == State::Error);
    confirm_->setVisible(state == State::Confirm);
    done_->setVisible(state == State::Applied);

    QPushButton *primary = nullptr;
    for (QPushButton *button : {saveKey_, get_, apply_, retry_, confirm_, done_}) {
        button->setDefault(false);
        if (button->isVisibleTo(this)) primary = button;
    }
    if (primary) primary->setDefault(true);
    if (state == State::NeedsKey) keyField_->setFocus();
    else if (primary) primary->setFocus();
    else cancel_->setFocus();
    scroll_->verticalScrollBar()->setValue(0);
    positionCard();
}

void SpendingPlanSheet::saveKey() {
    const QString key = keyField_->text().trimmed();
    keyError_->setVisible(key.isEmpty());
    if (key.isEmpty()) return;
    keys_.save(key);
    keyField_->clear();
    setState(State::Idle);
}

void SpendingPlanSheet::removeKey() {
    keys_.remove();
    setState(keys_.key().isEmpty() ? State::NeedsKey : State::Idle);
}

void SpendingPlanSheet::makePlan() {
    input_ = hooks_.input();
    // Loading first: a client may answer at once, such as when there is no key.
    setState(State::Loading);
    client_.requestPlan(SpendingAdvisor::requestBody(input_), keys_.key(),
                        [this](const PlanResult &result) { showReply(result); });
}

void SpendingPlanSheet::cancelRequest() {
    client_.cancel();
    setState(State::Idle);
}

void SpendingPlanSheet::showReply(const PlanResult &result) {
    if (!result.ok) {
        showError(result.error);
        return;
    }
    QString error;
    const std::optional<SpendingPlan> plan = SpendingAdvisor::parseResponse(result.body, input_, &error);
    if (!plan) {
        showError(error);
        return;
    }
    plan_ = *plan;
    fillResult();
    setState(State::Result);
}

void SpendingPlanSheet::showError(const QString &sentence) {
    error_->setText(sentence);
    setState(State::Error);
}

void SpendingPlanSheet::fillResult() {
    clearLayout(rows_);
    glyphs_.clear();
    weekLeft_->setText(money(plan_.weekLeftCents));
    summary_->setText(plan_.summary);
    rowsHeading_->setText(QStringLiteral("Suggested budgets · %1").arg(input_.periodLabel));
    for (const PlanRecommendation &recommendation : plan_.recommendations) {
        auto *row = new QWidget;
        row->setObjectName(QStringLiteral("planRow"));
        row->setAccessibleName(QStringLiteral("%1, %2. %3")
                                   .arg(recommendation.category, money(recommendation.amountCents),
                                        recommendation.reason));
        auto *line = new QHBoxLayout(row);
        line->setContentsMargins(0, 10, 0, 10);
        line->setSpacing(12);
        auto *tile = new CategoryTile(recommendation.category, dark_);
        glyphs_.append(tile);
        line->addWidget(tile, 0, Qt::AlignTop);
        // The amount first and large, then the category under it, then the reason.
        auto *text = new QVBoxLayout;
        text->setSpacing(1);
        text->addWidget(makeText(money(recommendation.amountCents), 19, QFont::Bold));
        text->addWidget(makeText(recommendation.category, 13, QFont::DemiBold));
        text->addWidget(makeText(recommendation.reason, 12, QFont::Normal, true));
        line->addLayout(text, 1);
        rows_->addWidget(row);
    }
}

void SpendingPlanSheet::fillConfirm() {
    clearLayout(changes_);
    confirmHeading_->setText(QStringLiteral("Set these budgets for %1?").arg(input_.periodLabel));
    for (const PlanRecommendation &recommendation : plan_.recommendations) {
        qint64 oldCents = -1;
        for (const AdvisorCategory &category : input_.categories)
            if (category.name == recommendation.category) oldCents = category.budgetCents;
        const QString old = oldCents < 0 ? QStringLiteral("no budget") : money(oldCents);
        changes_->addWidget(makeText(QStringLiteral("%1: %2 to %3")
                                         .arg(recommendation.category, old,
                                              money(recommendation.amountCents)),
                                     13));
    }
    confirm_->setText(plan_.recommendations.size() == 1
                          ? QStringLiteral("Set 1 budget")
                          : QStringLiteral("Set %1 budgets").arg(plan_.recommendations.size()));
}

void SpendingPlanSheet::apply() {
    const int set = hooks_.apply(plan_);
    const int wanted = int(plan_.recommendations.size());
    if (set == wanted) {
        appliedText_->setText(set == 1 ? QStringLiteral("Set 1 budget.")
                                       : QStringLiteral("Set %1 budgets.").arg(set));
        appliedDetail_->setText(QStringLiteral("You'll find them on the Budgets tab."));
    } else {
        appliedText_->setText(QStringLiteral("Set %1 of %2 budgets.").arg(set).arg(wanted));
        appliedDetail_->setText(
            QStringLiteral("The app stopped at %1. Check its message on the Budgets tab.")
                .arg(plan_.recommendations.at(set).category));
    }
    setState(State::Applied);
}

bool SpendingPlanSheet::eventFilter(QObject *watched, QEvent *event) {
    if (watched == card_ && event->type() == QEvent::Paint) {
        paintCard();
        return true;
    }
    if (watched == card_ || watched == body_) {
        // Content that changed height, such as a new plan, resizes the card.
        if (event->type() == QEvent::LayoutRequest) positionCard();
        return false;
    }
    // The parent window moved or was resized.
    if (event->type() == QEvent::Resize || event->type() == QEvent::Move) coverParentWindow();
    return QDialog::eventFilter(watched, event);
}

// The card paints its own rounded surface, so it reads the same when grabbed alone.
void SpendingPlanSheet::paintCard() {
    QPainter painter(card_);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(Theme::gridColor(dark_), 1));
    painter.setBrush(Theme::cardColor(dark_));
    painter.drawRoundedRect(QRectF(card_->rect()).adjusted(0.5, 0.5, -0.5, -0.5), Theme::kSheetRadius,
                            Theme::kSheetRadius);
}

void SpendingPlanSheet::paintEvent(QPaintEvent *) {
    QPainter(this).fillRect(rect(), QColor(0, 0, 0, kScrimAlpha));
}

void SpendingPlanSheet::resizeEvent(QResizeEvent *event) {
    QDialog::resizeEvent(event);
    positionCard();
}

void SpendingPlanSheet::showEvent(QShowEvent *event) {
    QDialog::showEvent(event);
    coverParentWindow();
    positionCard();
}

void SpendingPlanSheet::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && !cardRect().contains(event->position().toPoint()))
        reject();
    event->accept();
}

void SpendingPlanSheet::coverParentWindow() {
    if (!parentWidget()) return;
    const QWidget *window = parentWidget()->window();
    setGeometry(QRect(window->mapToGlobal(QPoint(0, 0)), window->size()));
}

void SpendingPlanSheet::positionCard() {
    card_->setGeometry(cardRect());
    update();
}

QRect SpendingPlanSheet::cardRect() const {
    const int width = qMax(0, qMin(kMaxCardWidth, this->width() - 2 * kInset));
    QLayout *body = body_->layout();
    const int bodyWidth = width - 2 * kMargin;
    const int bodyHeight = body->hasHeightForWidth() ? body->totalHeightForWidth(bodyWidth)
                                                     : body->totalSizeHint().height();
    const int footerHeight = card_->layout()->itemAt(2)->sizeHint().height();
    const int wanted = 2 * kMargin + bodyHeight + kFooterGap + footerHeight;
    const int height = qMax(0, qMin(this->height() - 2 * kInset, wanted));
    return {(this->width() - width) / 2, this->height() - kInset - height, width, height};
}
