#include "ChartCarousel.h"

#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QDateTime>
#include <QEasingCurve>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPropertyAnimation>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace {
constexpr int kSlideMs = 260;
// A drag only becomes a swipe once it has gone this far sideways, so taps still tap.
constexpr int kDragStart = 10;
// Trackpad pixels that make one step, and the pause before the next one can start, so a
// single flick with momentum moves one graph, not three.
constexpr int kWheelStep = 60;
constexpr qint64 kWheelPauseMs = 400;

// One page dot. It is a button so it can be clicked and read out, but it paints a small
// circle inside a larger hit area.
class PageDot : public QAbstractButton {
public:
    explicit PageDot(QWidget *parent) : QAbstractButton(parent) {
        setFixedSize(20, 20);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
    }
    void setLook(bool current, const QColor &accent, const QColor &inactive) {
        current_ = current;
        accent_ = accent;
        inactive_ = inactive;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(current_ ? accent_ : inactive_);
        const qreal size = current_ ? 8 : 6;
        painter.drawEllipse(QRectF((width() - size) / 2, (height() - size) / 2, size, size));
        if (hasFocus()) {
            painter.setPen(QPen(accent_, 1.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(QRectF(2, 2, width() - 4, height() - 4));
        }
    }

private:
    bool current_ = false;
    QColor accent_;
    QColor inactive_;
};

QToolButton *makeChromeButton(const QString &text, const QString &name) {
    auto *button = new QToolButton;
    button->setText(text);
    button->setAccessibleName(name);
    button->setToolTip(name);
    button->setAutoRaise(true);
    button->setCursor(Qt::PointingHandCursor);
    // A full touch target, even though the glyph is small.
    button->setFixedSize(44, 44);
    QFont font = button->font();
    font.setPointSize(20);
    button->setFont(font);
    return button;
}
}  // namespace

ChartCarousel::ChartCarousel(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("chartCarousel"));
    setAccessibleName(QStringLiteral("Graphs"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *header = new QHBoxLayout;
    header->setContentsMargins(0, 0, 0, 0);
    title_ = new QLabel;
    title_->setObjectName(QStringLiteral("chartCarouselTitle"));
    QFont titleFont = title_->font();
    titleFont.setPointSize(17);
    titleFont.setBold(true);
    title_->setFont(titleFont);
    header->addWidget(title_, 1);
    star_ = makeChromeButton(QStringLiteral("☆"), QStringLiteral("Show this graph first"));
    star_->setObjectName(QStringLiteral("chartDefaultStar"));
    connect(star_, &QToolButton::clicked, this, &ChartCarousel::toggleDefault);
    header->addWidget(star_, 0, Qt::AlignTop);
    layout->addLayout(header);

    viewport_ = new QWidget;
    viewport_->setObjectName(QStringLiteral("chartCarouselViewport"));
    strip_ = new QWidget(viewport_);
    layout->addWidget(viewport_);
    viewport_->installEventFilter(this);
    slide_ = new QPropertyAnimation(strip_, "pos", this);
    slide_->setDuration(kSlideMs);
    slide_->setEasingCurve(QEasingCurve::OutCubic);

    auto *footer = new QHBoxLayout;
    footer->setContentsMargins(0, 0, 0, 0);
    previous_ = makeChromeButton(QStringLiteral("‹"), QStringLiteral("Previous graph"));
    previous_->setObjectName(QStringLiteral("chartPrevious"));
    connect(previous_, &QToolButton::clicked, this, &ChartCarousel::previous);
    next_ = makeChromeButton(QStringLiteral("›"), QStringLiteral("Next graph"));
    next_->setObjectName(QStringLiteral("chartNext"));
    connect(next_, &QToolButton::clicked, this, &ChartCarousel::next);
    dotsRow_ = new QWidget;
    dots_ = new QHBoxLayout(dotsRow_);
    dots_->setContentsMargins(0, 0, 0, 0);
    dots_->setSpacing(2);
    footer->addWidget(previous_);
    footer->addStretch();
    footer->addWidget(dotsRow_);
    footer->addStretch();
    footer->addWidget(next_);
    layout->addLayout(footer);

    accent_ = palette().color(QPalette::Highlight);
    inactive_ = palette().color(QPalette::Mid);
    muted_ = palette().color(QPalette::PlaceholderText);
    updateChrome();
}

int ChartCarousel::addChart(const QString &id, const QString &title, QWidget *chart) {
    chart->setParent(strip_);
    chart->show();
    pages_.append({id, title, chart});
    watch(chart);
    int tallest = 0;
    for (const Page &page : pages_) tallest = qMax(tallest, page.chart->sizeHint().height());
    for (const Page &page : pages_)
        tallest = qMax(tallest, page.chart->minimumHeight());
    viewport_->setFixedHeight(tallest);
    if (current_ < 0) current_ = 0;
    auto *dot = new PageDot(dotsRow_);
    const int index = int(pages_.size()) - 1;
    connect(dot, &QAbstractButton::clicked, this, [this, index] { setCurrentIndex(index); });
    dots_->addWidget(dot);
    layoutStrip();
    updateChrome();
    return index;
}

QString ChartCarousel::currentId() const {
    return current_ >= 0 ? pages_.at(current_).id : QString();
}

QWidget *ChartCarousel::chart(int index) const {
    return index >= 0 && index < pages_.size() ? pages_.at(index).chart : nullptr;
}

void ChartCarousel::setCurrentIndex(int index) {
    if (index < 0 || index >= pages_.size() || index == current_) {
        // A drag that didn't go far enough springs back.
        moveStripTo(current_, animated_ && isVisible());
        return;
    }
    current_ = index;
    moveStripTo(current_, animated_ && isVisible());
    updateChrome();
    emit currentChanged(current_);
}

void ChartCarousel::setDefaultId(const QString &id) {
    defaultId_ = id;
    updateChrome();
}

void ChartCarousel::showDefault() {
    int index = 0;
    for (int i = 0; i < pages_.size(); ++i)
        if (!defaultId_.isEmpty() && pages_.at(i).id == defaultId_) index = i;
    if (pages_.isEmpty()) return;
    const bool changed = index != current_;
    current_ = index;
    moveStripTo(current_, false);
    updateChrome();
    if (changed) emit currentChanged(current_);
}

void ChartCarousel::setColors(const QColor &accent, const QColor &inactive, const QColor &muted) {
    accent_ = accent;
    inactive_ = inactive;
    muted_ = muted;
    updateChrome();
}

void ChartCarousel::toggleDefault() {
    if (current_ < 0) return;
    // Starring another graph moves the star there; starring the default again clears it.
    defaultId_ = currentId() == defaultId_ ? QString() : currentId();
    updateChrome();
    emit defaultChanged(defaultId_);
}

void ChartCarousel::layoutStrip() {
    const int width = viewport_->width();
    const int height = viewport_->height();
    strip_->resize(width * qMax(1, int(pages_.size())), height);
    for (int i = 0; i < pages_.size(); ++i) pages_.at(i).chart->setGeometry(i * width, 0, width, height);
    slide_->stop();
    strip_->move(-qMax(0, current_) * width, 0);
}

void ChartCarousel::moveStripTo(int index, bool animate) {
    const QPoint target(-qMax(0, index) * viewport_->width(), 0);
    slide_->stop();
    if (!animate || strip_->pos() == target) {
        strip_->move(target);
        return;
    }
    slide_->setStartValue(strip_->pos());
    slide_->setEndValue(target);
    slide_->start();
}

void ChartCarousel::updateChrome() {
    const bool any = current_ >= 0;
    const bool several = pages_.size() > 1;
    title_->setText(any ? pages_.at(current_).title : QString());
    const bool isDefault = any && !defaultId_.isEmpty() && currentId() == defaultId_;
    star_->setVisible(several);
    star_->setText(isDefault ? QStringLiteral("★") : QStringLiteral("☆"));
    star_->setAccessibleName(isDefault ? QStringLiteral("Shown first. Tap to stop showing it first")
                                       : QStringLiteral("Show this graph first"));
    star_->setToolTip(star_->accessibleName());
    // Flat glyphs with a round focus ring, so they read as part of the card, not boxes.
    const auto chromeStyle = [this](const QColor &ink) {
        QColor disabled = muted_;
        disabled.setAlphaF(0.35);
        return QStringLiteral(
                   "QToolButton { border: 2px solid transparent; border-radius: 22px;"
                   " background: transparent; color: %1; padding: 0; }"
                   "QToolButton:focus { border-color: %2; }"
                   "QToolButton:disabled { color: %3; }")
            .arg(ink.name(QColor::HexArgb), accent_.name(), disabled.name(QColor::HexArgb));
    };
    star_->setStyleSheet(chromeStyle(isDefault ? accent_ : muted_));
    for (QToolButton *arrow : {previous_, next_}) {
        arrow->setVisible(several);
        arrow->setStyleSheet(chromeStyle(muted_));
    }
    previous_->setEnabled(current_ > 0);
    next_->setEnabled(current_ >= 0 && current_ < pages_.size() - 1);
    dotsRow_->setVisible(several);
    for (int i = 0; i < dots_->count(); ++i) {
        auto *dot = static_cast<PageDot *>(dots_->itemAt(i)->widget());
        dot->setLook(i == current_, accent_, inactive_);
        dot->setAccessibleName(QStringLiteral("Graph %1 of %2: %3")
                                   .arg(i + 1)
                                   .arg(pages_.size())
                                   .arg(pages_.at(i).title));
    }
    setAccessibleDescription(any ? QStringLiteral("Graph %1 of %2: %3")
                                       .arg(current_ + 1)
                                       .arg(pages_.size())
                                       .arg(pages_.at(current_).title)
                                 : QString());
}

void ChartCarousel::watch(QObject *object) {
    object->installEventFilter(this);
    for (QObject *child : object->children()) watch(child);
}

bool ChartCarousel::childScrollsSideways(QObject *target, int dx) const {
    for (QObject *object = target; object && object != viewport_; object = object->parent()) {
        const auto *area = qobject_cast<const QAbstractScrollArea *>(object);
        if (!area) continue;
        const QScrollBar *bar = area->horizontalScrollBar();
        if (bar->maximum() <= bar->minimum()) continue;
        // A negative dx scrolls the content right, raising the scroll bar's value.
        if ((dx < 0 && bar->value() < bar->maximum()) || (dx > 0 && bar->value() > bar->minimum()))
            return true;
    }
    return false;
}

bool ChartCarousel::handleWheel(QObject *target, QWheelEvent *event) {
    const QPoint delta = event->pixelDelta().isNull() ? event->angleDelta() / 2 : event->pixelDelta();
    if (std::abs(delta.x()) <= std::abs(delta.y())) return false;
    if (childScrollsSideways(target, delta.x())) return false;
    if (event->phase() == Qt::ScrollBegin) wheelTotal_ = 0;
    wheelTotal_ += delta.x();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (std::abs(wheelTotal_) >= kWheelStep && now - lastWheelSwitch_ >= kWheelPauseMs) {
        lastWheelSwitch_ = now;
        // Fingers moving left (a negative delta) bring in the next graph, like a page.
        wheelTotal_ < 0 ? next() : previous();
        wheelTotal_ = 0;
    }
    if (event->phase() == Qt::ScrollEnd) wheelTotal_ = 0;
    event->accept();
    return true;
}

void ChartCarousel::wheelEvent(QWheelEvent *event) {
    if (!handleWheel(this, event)) QWidget::wheelEvent(event);
}

void ChartCarousel::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    layoutStrip();
}

bool ChartCarousel::eventFilter(QObject *watched, QEvent *event) {
    switch (event->type()) {
    case QEvent::ChildAdded:
        // Graphs rebuild their parts (a bar chart's group buttons) when their data changes.
        watch(static_cast<QChildEvent *>(event)->child());
        break;
    case QEvent::Resize:
        if (watched == viewport_) layoutStrip();
        break;
    case QEvent::Wheel:
        return handleWheel(watched, static_cast<QWheelEvent *>(event));
    case QEvent::MouseButtonPress: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton || pages_.size() < 2) break;
        pressed_ = true;
        dragging_ = false;
        pressPos_ = mouse->globalPosition().toPoint();
        break;
    }
    case QEvent::MouseMove: {
        if (!pressed_) break;
        auto *mouse = static_cast<QMouseEvent *>(event);
        const QPoint moved = mouse->globalPosition().toPoint() - pressPos_;
        if (!dragging_) {
            if (std::abs(moved.x()) < kDragStart || std::abs(moved.x()) <= std::abs(moved.y()))
                break;
            dragging_ = true;
            slide_->stop();
            dragStartX_ = -current_ * viewport_->width();
            // The press landed on a graph part, such as a bar; it must not count as a tap.
            if (auto *button = qobject_cast<QAbstractButton *>(watched)) button->setDown(false);
        }
        int dx = moved.x();
        // Past the first or last graph, the card follows the finger at a third of the speed.
        const bool pastStart = current_ == 0 && dx > 0;
        const bool pastEnd = current_ == pages_.size() - 1 && dx < 0;
        if (pastStart || pastEnd) dx /= 3;
        strip_->move(dragStartX_ + dx, 0);
        return true;
    }
    case QEvent::MouseButtonRelease: {
        if (!pressed_) break;
        pressed_ = false;
        if (!dragging_) break;
        dragging_ = false;
        auto *mouse = static_cast<QMouseEvent *>(event);
        const int dx = mouse->globalPosition().toPoint().x() - pressPos_.x();
        const int needed = int(viewport_->width() * swipeThreshold);
        if (dx <= -needed)
            setCurrentIndex(current_ + 1);
        else if (dx >= needed)
            setCurrentIndex(current_ - 1);
        else
            moveStripTo(current_, animated_);
        if (auto *button = qobject_cast<QAbstractButton *>(watched)) button->setDown(false);
        return true;
    }
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}
