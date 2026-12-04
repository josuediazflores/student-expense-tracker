#include "AskSheet.h"

#include "ThemeTokens.h"

#include <QApplication>
#include <QBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>

namespace {
constexpr int kInset = 14;           // from the window's sides and bottom
constexpr int kMaxCardWidth = 460;
constexpr int kMargin = 18;          // inside the card
constexpr int kChoiceSpacing = 10;   // between two choices
constexpr int kChoiceGap = 12;       // between the question and the choices
constexpr int kMinChoiceHeight = 44;
constexpr int kScrimAlpha = 102;     // the black dim over the window, as ExpenseSheet's
constexpr int kOpenMs = 450;
constexpr int kCloseMs = 150;

QLabel *makeText(QWidget *parent, const QString &name, const QString &text, int pointSize,
                 QFont::Weight weight) {
    auto *label = new QLabel(text, parent);
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    QFont font = label->font();
    font.setPointSize(pointSize);
    font.setWeight(weight);
    label->setFont(font);
    label->setVisible(!text.isEmpty());
    return label;
}
}  // namespace

AskSheet::AskSheet(QWidget *parent, const QString &title, const QString &message,
                   const QString &detail)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint),
      card_(new QWidget(this)) {
    setObjectName(QStringLiteral("askSheet"));
    // The dimmed window shows through around the card.
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowTitle(title);
    setAccessibleName(title);
    card_->setObjectName(QStringLiteral("askSheetCard"));
    card_->installEventFilter(this);

    // The question scrolls when it is taller than the window, so the choices stay in view.
    scroll_ = new QScrollArea(card_);
    scroll_->setObjectName(QStringLiteral("askSheetScroll"));
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->setWidgetResizable(true);
    // Only the choices and fields take Tab; the scroll area has no focus ring to show.
    scroll_->setFocusPolicy(Qt::NoFocus);
    scroll_->viewport()->setAutoFillBackground(false);
    body_ = new QWidget;
    body_->setObjectName(QStringLiteral("askSheetBody"));
    body_->installEventFilter(this);
    // Made in reading order, so a screen reader hears the question before the choices.
    title_ = makeText(body_, QStringLiteral("askSheetTitle"), title, 17, QFont::DemiBold);
    message_ = makeText(body_, QStringLiteral("askSheetMessage"), message, 13, QFont::Normal);
    detail_ = makeText(body_, QStringLiteral("askSheetDetail"), detail, 12, QFont::Normal);
    auto *bodyLayout = new QVBoxLayout(body_);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(6);
    bodyLayout->addWidget(title_);
    bodyLayout->addWidget(message_);
    bodyLayout->addWidget(detail_);
    content_ = new QVBoxLayout;
    content_->setSpacing(6);
    bodyLayout->addLayout(content_);
    scroll_->setWidget(body_);
    auto *layout = new QVBoxLayout(card_);
    layout->setContentsMargins(kMargin, kMargin, kMargin, kMargin);
    layout->setSpacing(0);
    layout->addWidget(scroll_, 1);
    layout->addSpacing(kChoiceGap);
    choiceLayout_ = new QBoxLayout(QBoxLayout::LeftToRight);
    choiceLayout_->setSpacing(kChoiceSpacing);
    layout->addLayout(choiceLayout_);

    connect(&slide_, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        progress_ = value.toReal();
        positionCard();
    });
    connect(&slide_, &QVariantAnimation::finished, this, [this] {
        if (closing_) QDialog::done(closingResult_);
    });

    appDark_ = Theme::isDark(QApplication::palette());
    setDark(appDark_);
    if (parent) {
        parent->window()->installEventFilter(this);
        coverParentWindow();
    }
}

QPushButton *AskSheet::addChoice(const QString &label, Role role) {
    auto *button = new QPushButton(label, card_);
    button->setObjectName(QStringLiteral("askChoice"));
    button->setMinimumHeight(kMinChoiceHeight);
    button->setProperty("primary", role == Role::Primary);
    button->setProperty("destructive", role == Role::Destructive);
    connect(button, &QPushButton::clicked, this, [this, button, role] { choose(button, role); });
    choices_.append({button, role});
    positionCard();
    return button;
}

void AskSheet::addContent(QWidget *widget) {
    widget->setParent(body_);
    content_->addWidget(widget);
    positionCard();
}

void AskSheet::setAcceptCheck(std::function<bool(QPushButton *)> check) {
    acceptCheck_ = std::move(check);
}

void AskSheet::setDefaultChoice(QPushButton *choice) {
    default_ = choice;
    choice->setDefault(true);
}

void AskSheet::setDark(bool dark) {
    dark_ = dark;
    const QColor accent = Theme::accentColor(QApplication::palette());
    QString style = QStringLiteral(R"(
        QScrollArea#askSheetScroll, QWidget#askSheetBody { background: transparent; border: none; }
        QScrollBar:vertical { background: transparent; width: 7px; margin: 2px 0; border: none; }
        QScrollBar::handle:vertical { background: @thumb; min-height: 26px; border-radius: 3px; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; background: none; }
        QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
        QLabel { color: @text; background: transparent; }
        QLabel#askSheetMessage, QLabel#askSheetDetail, QLabel[muted="true"] { color: @muted; }
        QLabel[error="true"] { color: @over; }
        QPushButton {
            background: @fill; color: @text; border: 1px solid @fill;
            border-radius: 12px; padding: 0 14px;
        }
        QPushButton:hover { border-color: @grid; }
        QPushButton:focus { border: 2px solid @accent; }
        QPushButton:pressed { background: @grid; }
        QPushButton[primary="true"] {
            background: @accent; color: @onAccent; border-color: @accent; font-weight: 600;
        }
        QPushButton[primary="true"]:focus { border: 2px solid @onAccent; }
        QPushButton[destructive="true"] { color: @over; font-weight: 600; }
        QLineEdit {
            background: @fill; color: @text; border: 1px solid @fill;
            border-radius: 9px; padding: 0 10px; min-height: 38px;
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
    update();
}

void AskSheet::setAnimated(bool animated) { animated_ = animated; }

QPushButton *AskSheet::ask() {
    clicked_ = nullptr;
    exec();
    return clicked_;
}

void AskSheet::done(int result) {
    if (closing_) return;
    if (!animated_ || !isVisible()) {
        QDialog::done(result);
        return;
    }
    closing_ = true;
    closingResult_ = result;
    slide_.stop();
    slide_.setStartValue(progress_);
    slide_.setEndValue(0.0);
    slide_.setEasingCurve(QEasingCurve::OutCubic);
    slide_.setDuration(kCloseMs);
    slide_.start();
}

QSize AskSheet::sizeHint() const {
    return {kMaxCardWidth + 2 * kInset, cardHeightFor(kMaxCardWidth) + 2 * kInset};
}

// The card's whole height at this width, with the question unscrolled.
int AskSheet::cardHeightFor(int width) const {
    QLayout *body = body_->layout();
    const int bodyWidth = width - 2 * kMargin;
    const int bodyHeight = body->hasHeightForWidth() ? body->totalHeightForWidth(bodyWidth)
                                                     : body->totalSizeHint().height();
    return 2 * kMargin + bodyHeight + kChoiceGap + choiceLayout_->sizeHint().height();
}

bool AskSheet::eventFilter(QObject *watched, QEvent *event) {
    if (watched == card_ && event->type() == QEvent::Paint) {
        paintCard();
        return true;
    }
    if (watched == card_ || watched == body_) {
        // Content that changed height, such as a validation message, resizes the card.
        if (event->type() == QEvent::LayoutRequest) positionCard();
        return false;
    }
    // The parent window moved or was resized.
    if (event->type() == QEvent::Resize || event->type() == QEvent::Move) coverParentWindow();
    return QDialog::eventFilter(watched, event);
}

// The card paints its own rounded surface, so it reads the same when grabbed alone.
void AskSheet::paintCard() {
    QPainter painter(card_);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(Theme::gridColor(dark_), 1));
    painter.setBrush(Theme::cardColor(dark_));
    painter.drawRoundedRect(QRectF(card_->rect()).adjusted(0.5, 0.5, -0.5, -0.5),
                            Theme::kSheetRadius, Theme::kSheetRadius);
}

void AskSheet::changeEvent(QEvent *event) {
    QDialog::changeEvent(event);
    // A switch between light and dark reaches a widget as PaletteChange; QWidget does not
    // pass ApplicationPaletteChange to changeEvent. Only a real switch restyles the sheet,
    // so the PaletteChange its own stylesheet causes, or a caller's setDark, stays put.
    if (event->type() != QEvent::PaletteChange) return;
    const bool appDark = Theme::isDark(QApplication::palette());
    if (appDark == appDark_) return;
    appDark_ = appDark;
    setDark(appDark);
}

void AskSheet::paintEvent(QPaintEvent *) {
    QPainter(this).fillRect(rect(), QColor(0, 0, 0, qRound(kScrimAlpha * progress_)));
}

void AskSheet::resizeEvent(QResizeEvent *event) {
    QDialog::resizeEvent(event);
    positionCard();
}

void AskSheet::showEvent(QShowEvent *event) {
    QDialog::showEvent(event);
    coverParentWindow();
    clicked_ = nullptr;
    closing_ = false;
    // A field in the content, such as a tag name, takes the typing; else the default choice.
    QWidget *first = nullptr;
    for (int i = 0; i < content_->count() && !first; ++i) {
        QWidget *widget = content_->itemAt(i)->widget();
        if (widget && widget->isVisibleTo(this) && (widget->focusPolicy() & Qt::TabFocus))
            first = widget;
    }
    if (!first) first = default_;
    if (first) first->setFocus();
    slide_.stop();
    if (!animated_) {
        progress_ = 1;
        positionCard();
        return;
    }
    progress_ = 0;
    positionCard();
    slide_.setStartValue(0.0);
    slide_.setEndValue(1.0);
    slide_.setEasingCurve(QEasingCurve::InOutSine);
    slide_.setDuration(kOpenMs);
    slide_.start();
}

void AskSheet::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && !cardRect().contains(event->position().toPoint()))
        reject();
    event->accept();
}

void AskSheet::choose(QPushButton *button, Role role) {
    if (closing_) return;
    if (role != Role::Cancel && acceptCheck_ && !acceptCheck_(button)) return;
    clicked_ = button;
    if (role == Role::Cancel) reject();
    else accept();
}

void AskSheet::coverParentWindow() {
    if (!parentWidget()) return;
    const QWidget *window = parentWidget()->window();
    setGeometry(QRect(window->mapToGlobal(QPoint(0, 0)), window->size()));
}

// Two choices share a row with Cancel on the left; three, or two too wide for one row,
// stack full width with Cancel last, as an iPhone action sheet does.
void AskSheet::arrangeChoices() {
    const int room = qMin(kMaxCardWidth, width() - 2 * kInset) - 2 * kMargin;
    int rowWidth = kChoiceSpacing * (int(choices_.size()) - 1);
    for (const Choice &choice : choices_) rowWidth += choice.button->sizeHint().width();
    const bool stacked = choices_.size() > 2 || rowWidth > room;
    if (stacked == stacked_ && arrangedChoices_ == choices_.size()) return;
    stacked_ = stacked;
    arrangedChoices_ = int(choices_.size());
    for (const Choice &choice : choices_) choiceLayout_->removeWidget(choice.button);
    choiceLayout_->setDirection(stacked ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    const auto add = [this](bool cancel) {
        for (const Choice &choice : choices_)
            if ((choice.role == Role::Cancel) == cancel) choiceLayout_->addWidget(choice.button, 1);
    };
    add(!stacked);
    add(stacked);
    // Tab follows the order the choices are drawn in.
    for (int i = 1; i < choiceLayout_->count(); ++i)
        QWidget::setTabOrder(choiceLayout_->itemAt(i - 1)->widget(), choiceLayout_->itemAt(i)->widget());
}

void AskSheet::positionCard() {
    arrangeChoices();
    card_->setGeometry(cardRect());
    update();
}

QRect AskSheet::cardRect() const {
    const int width = qMax(0, qMin(kMaxCardWidth, this->width() - 2 * kInset));
    const int height = qMax(0, qMin(this->height() - 2 * kInset, cardHeightFor(width)));
    const int travel = height + kInset;
    return {(this->width() - width) / 2, this->height() - qRound(progress_ * travel), width, height};
}
