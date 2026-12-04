#include "ChartCarousel.h"

#include <algorithm>

#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QAction>
#include <QActionGroup>
#include <QtMath>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollBar>
#include <QToolButton>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace {
// The spring's natural frequency, from its response time (Apple's "response" parameter).
constexpr double kOmega = 2 * M_PI / ChartCarousel::springResponse;
// How far a released graph coasts, per pixel per second of speed: Apple's scroll
// deceleration (rate 0.998 per millisecond), so a flick lands where scrolling would.
constexpr double kCoast = 0.998 / (1 - 0.998) / 1000;
// Only the last stretch of a drag sets its release speed.
constexpr quint64 kVelocityWindowMs = 100;

// A critically damped spring released at offset x0 from its target with speed v0, t seconds
// later: where it is, and how fast it moves. It never overshoots.
double springOffset(double x0, double v0, double t) {
    return (x0 + (v0 + kOmega * x0) * t) * std::exp(-kOmega * t);
}
double springSpeed(double x0, double v0, double t) {
    return (v0 - kOmega * t * (v0 + kOmega * x0)) * std::exp(-kOmega * t);
}

// Past the first or last graph the card still follows, but less the further it goes, the
// way a scroll view's edge stretches.
double rubberBand(double overshoot, double width) {
    constexpr double c = 0.55;
    return overshoot * width * c / (width + c * std::abs(overshoot));
}
// A drag only becomes a swipe once it has gone this far sideways, so taps still tap.
constexpr int kDragStart = 10;
// Trackpad pixels that make one step. One gesture, momentum included, turns one page.
constexpr int kWheelStep = 60;
// A pause this long between trackpad events starts a new gesture.
constexpr quint64 kWheelGapMs = 200;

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
    // A long title wraps onto a second line rather than widening the card past the phone.
    title_->setWordWrap(true);
    title_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    title_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Minimum);
    title_->setMinimumWidth(0);
    title_->installEventFilter(this);
    header->addWidget(title_, 1);
    picker_ = makeChromeButton(QStringLiteral("▾"), QStringLiteral("Choose a graph"));
    picker_->setObjectName(QStringLiteral("graphPicker"));
    picker_->setPopupMode(QToolButton::InstantPopup);
    pickerMenu_ = new QMenu(picker_);
    pickerChoices_ = new QActionGroup(pickerMenu_);
    picker_->setMenu(pickerMenu_);
    connect(pickerMenu_, &QMenu::triggered, this,
            [this](QAction *action) { setCurrentIndex(int(pickerMenu_->actions().indexOf(action))); });
    header->addWidget(picker_, 0, Qt::AlignTop);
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
    slide_ = new QVariantAnimation(this);
    slide_->setStartValue(0.0);
    slide_->setEndValue(1.0);
    connect(slide_, &QVariantAnimation::valueChanged, this, [this] {
        const double t = slide_->currentTime() / 1000.0;
        positionStrip(springTarget_ + qRound(springOffset(springFrom_, springVelocity_, t)));
    });
    connect(slide_, &QVariantAnimation::finished, this,
            [this] { positionStrip(springTarget_); });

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
    if (current_ < 0) current_ = 0;
    auto *dot = new PageDot(dotsRow_);
    const int index = int(pages_.size()) - 1;
    // Looked up on click: removing a graph shifts the ones after it.
    connect(dot, &QAbstractButton::clicked, this, [this, dot] { setCurrentIndex(dots_->indexOf(dot)); });
    dots_->addWidget(dot);
    rebuildPicker();
    fitTitle();
    layoutStrip();
    moveStripTo(current_, false);
    updateChrome();
    return index;
}

QString ChartCarousel::currentId() const {
    return current_ >= 0 ? pages_.at(current_).id : QString();
}

void ChartCarousel::setCurrentIndex(int index) { changeTo(index, stripVelocity()); }

bool ChartCarousel::hasChart(const QString &id) const {
    return std::any_of(pages_.cbegin(), pages_.cend(), [&id](const Page &page) { return page.id == id; });
}

void ChartCarousel::removeChart(const QString &id) {
    const auto found = std::find_if(pages_.cbegin(), pages_.cend(), [&id](const Page &page) { return page.id == id; });
    if (found == pages_.cend()) return;
    const int index = int(found - pages_.cbegin());
    delete pages_.at(index).chart;
    pages_.remove(index);
    delete dots_->itemAt(index)->widget();
    // Stay on the same graph when an earlier one goes; fall back to the one before.
    if (current_ > index || current_ >= pages_.size()) --current_;
    if (current_ < 0 && !pages_.isEmpty()) current_ = 0;
    rebuildPicker();
    fitTitle();
    layoutStrip();
    moveStripTo(current_, false);
    updateChrome();
}

void ChartCarousel::changeTo(int index, double velocity) {
    if (index < 0 || index >= pages_.size() || index == current_) {
        // A drag that didn't go far enough springs back.
        moveStripTo(current_, slides(), velocity);
        return;
    }
    current_ = index;
    moveStripTo(current_, slides(), velocity);
    updateChrome();
    emit currentChanged(current_);
}

void ChartCarousel::setDefaultId(const QString &id) {
    defaultId_ = id;
    updateChrome();
}

void ChartCarousel::showDefault() {
    if (pages_.isEmpty()) return;
    int index = 0;
    for (int i = 0; i < pages_.size(); ++i)
        if (!defaultId_.isEmpty() && pages_.at(i).id == defaultId_) {
            index = i;
            break;
        }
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

void ChartCarousel::rebuildPicker() {
    pickerMenu_->clear();
    for (const Page &page : pages_) {
        QAction *choice = pickerMenu_->addAction(page.title);
        choice->setCheckable(true);
        pickerChoices_->addAction(choice);
    }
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
}

void ChartCarousel::positionStrip(int x) {
    strip_->move(x, 0);
    fitHeight();
}

void ChartCarousel::moveStripTo(int index, bool animate, double velocity) {
    const int target = -qMax(0, index) * viewport_->width();
    // Start from where the strip is on screen now, so a slide that is interrupted (a tap on
    // an arrow mid-slide, a finger catching it) carries on from there without a jump.
    slide_->stop();
    if (!animate || (strip_->x() == target && velocity == 0)) {
        positionStrip(target);
        return;
    }
    springTarget_ = target;
    springFrom_ = strip_->x() - target;
    springVelocity_ = velocity;
    // Run until the strip is within half a pixel and nearly still.
    int ms = 16;
    while (ms < 1500 && (std::abs(springOffset(springFrom_, velocity, ms / 1000.0)) > 0.5 ||
                         std::abs(springSpeed(springFrom_, velocity, ms / 1000.0)) > 20))
        ms += 16;
    slide_->setDuration(ms);
    fitHeight();
    slide_->start();
}

double ChartCarousel::stripVelocity() const {
    if (slide_->state() != QAbstractAnimation::Running) return 0;
    return springSpeed(springFrom_, springVelocity_, slide_->currentTime() / 1000.0);
}

void ChartCarousel::trackDrag(int x, quint64 time) {
    samples_.append({x, time});
    while (samples_.size() > 2 && time - samples_.first().time > kVelocityWindowMs)
        samples_.removeFirst();
}

double ChartCarousel::releaseVelocity() const {
    if (samples_.size() < 2) return 0;
    const quint64 elapsed = samples_.last().time - samples_.first().time;
    // Events without times (or a pause before letting go) give no speed.
    if (elapsed == 0 || elapsed > kVelocityWindowMs) return 0;
    return (samples_.last().x - samples_.first().x) * 1000.0 / double(elapsed);
}

void ChartCarousel::updateChrome() {
    const bool any = current_ >= 0;
    const bool several = pages_.size() > 1;
    title_->setAccessibleName(any ? pages_.at(current_).title : QString());
    title_->setText(title_->accessibleName());
    const bool isDefault = any && !defaultId_.isEmpty() && currentId() == defaultId_;
    picker_->setVisible(several);
    star_->setVisible(several);
    star_->setText(isDefault ? QStringLiteral("★") : QStringLiteral("☆"));
    star_->setAccessibleName(isDefault ? QStringLiteral("Shown first. Tap to stop showing it first")
                                       : QStringLiteral("Show this graph first"));
    star_->setToolTip(star_->accessibleName());
    // Flat glyphs with a round focus ring, so they read as part of the card, not boxes.
    const auto chromeStyle = [this](const QColor &ink) {
        QColor disabled = muted_;
        disabled.setAlphaF(0.35);
        // Shown the moment the button goes down, before it is released.
        QColor pressed = muted_;
        pressed.setAlphaF(0.18);
        return QStringLiteral(
                   "QToolButton { border: 2px solid transparent; border-radius: 22px;"
                   " background: transparent; color: %1; padding: 0; }"
                   "QToolButton:focus { border-color: %2; }"
                   "QToolButton:pressed { background: %4; }"
                   "QToolButton:disabled { color: %3; }"
                   "QToolButton::menu-indicator { image: none; width: 0; }")
            .arg(ink.name(QColor::HexArgb), accent_.name(), disabled.name(QColor::HexArgb),
                 pressed.name(QColor::HexArgb));
    };
    star_->setStyleSheet(chromeStyle(isDefault ? accent_ : muted_));
    picker_->setStyleSheet(chromeStyle(muted_));
    // The menu marks the graph on show, so a choice is never told by position alone.
    const QList<QAction *> choices = pickerChoices_->actions();
    for (int i = 0; i < choices.size(); ++i) choices.at(i)->setChecked(i == current_);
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

void ChartCarousel::fitHeight() {
    int height = 0;
    if (current_ >= 0) {
        const int width = qMax(1, viewport_->width());
        const int offset = qBound(0, -strip_->x(), (count() - 1) * width);
        // Leave room for both the sliding pages and the selected chart.
        const int first = qMin(current_, offset / width);
        const int last = qMax(current_, (offset + width - 1) / width);
        for (int i = first; i <= last; ++i) {
            const QWidget *chart = pages_.at(i).chart;
            height = std::max({height, chart->sizeHint().height(), chart->minimumHeight()});
        }
    }
    if (viewport_->minimumHeight() != height || viewport_->maximumHeight() != height)
        viewport_->setFixedHeight(height);
}

void ChartCarousel::fitTitle() {
    // Reserve room for the longest title at this width so it fits on every page.
    int titleHeight = 0;
    for (const Page &page : pages_)
        titleHeight = std::max(titleHeight, title_->fontMetrics()
                                                .boundingRect(0, 0, title_->width(), 0,
                                                              Qt::TextWordWrap, page.title)
                                                .height());
    title_->setFixedHeight(titleHeight);
}

void ChartCarousel::watch(QObject *object) {
    object->installEventFilter(this);
    for (QObject *child : object->children()) watch(child);
}

QScrollBar *ChartCarousel::sidewaysScroller(QObject *target, int dx) const {
    for (QObject *object = target; object && object != viewport_; object = object->parent()) {
        const auto *area = qobject_cast<const QAbstractScrollArea *>(object);
        if (!area) continue;
        QScrollBar *bar = area->horizontalScrollBar();
        if (bar->maximum() <= bar->minimum()) continue;
        // A negative dx scrolls the content right, raising the scroll bar's value.
        if ((dx < 0 && bar->value() < bar->maximum()) || (dx > 0 && bar->value() > bar->minimum()))
            return bar;
    }
    return nullptr;
}

bool ChartCarousel::handleWheel(QObject *target, QWheelEvent *event) {
    const QPoint delta = event->pixelDelta().isNull() ? event->angleDelta() / 2 : event->pixelDelta();
    if (std::abs(delta.x()) <= std::abs(delta.y())) return false;
    const quint64 time = event->timestamp();
    // macOS sends momentum events after the fingers lift (after ScrollEnd), so a gesture
    // only ends at the next ScrollBegin or after a pause.
    if (event->phase() == Qt::ScrollBegin || time - lastWheelTime_ > kWheelGapMs) {
        wheelTotal_ = 0;
        wheelSpent_ = false;
    }
    lastWheelTime_ = time;
    if (wheelSpent_) {
        event->accept();
        return true;
    }
    if (sidewaysScroller(target, delta.x())) return false;
    wheelTotal_ += delta.x();
    if (std::abs(wheelTotal_) >= kWheelStep) {
        wheelSpent_ = true;
        // Fingers moving left (a negative delta) bring in the next graph, like a page.
        if (wheelTotal_ < 0)
            next();
        else
            previous();
        wheelTotal_ = 0;
    }
    event->accept();
    return true;
}

void ChartCarousel::wheelEvent(QWheelEvent *event) {
    if (!handleWheel(this, event)) QWidget::wheelEvent(event);
}

bool ChartCarousel::eventFilter(QObject *watched, QEvent *event) {
    switch (event->type()) {
    case QEvent::ChildAdded:
        // Graphs rebuild their parts (a bar chart's group buttons) when their data changes.
        watch(static_cast<QChildEvent *>(event)->child());
        break;
    case QEvent::LayoutRequest:
        // A graph showed or hid a part (an empty-state line), so its height changed.
        for (const Page &page : pages_)
            if (page.chart == watched) fitHeight();
        break;
    case QEvent::Resize:
        if (watched == viewport_) {
            layoutStrip();
            const auto *resize = static_cast<QResizeEvent *>(event);
            if (resize->oldSize().width() != resize->size().width())
                moveStripTo(current_, false);
        }
        if (watched == title_) fitTitle();
        break;
    case QEvent::Wheel:
        return handleWheel(watched, static_cast<QWheelEvent *>(event));
    case QEvent::MouseButtonPress:
        onPress(static_cast<QMouseEvent *>(event));
        break;
    case QEvent::MouseMove:
        if (onMove(watched, static_cast<QMouseEvent *>(event))) return true;
        break;
    case QEvent::MouseButtonRelease:
        if (onRelease(watched, static_cast<QMouseEvent *>(event))) return true;
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void ChartCarousel::onPress(QMouseEvent *mouse) {
    if (mouse->button() != Qt::LeftButton || pages_.size() < 2) return;
    pressed_ = true;
    dragging_ = false;
    pressPos_ = mouse->globalPosition().toPoint();
    samples_.clear();
    trackDrag(pressPos_.x(), mouse->timestamp());
    // A finger on a sliding graph catches it where it is.
    caught_ = slide_->state() == QAbstractAnimation::Running;
    slide_->stop();
}

bool ChartCarousel::onMove(QObject *watched, QMouseEvent *mouse) {
    if (!pressed_) return false;
    const QPoint moved = mouse->globalPosition().toPoint() - pressPos_;
    if (!dragging_) {
        if (std::abs(moved.x()) < kDragStart || std::abs(moved.x()) <= std::abs(moved.y()))
            return false;
        dragging_ = true;
        // The press landed on a graph part, such as a bar; it must not count as a tap.
        if (auto *button = qobject_cast<QAbstractButton *>(watched)) button->setDown(false);
        // A graph that can still scroll this way (older months) scrolls first; the card
        // turns once it reaches its end, on the next swipe.
        dragScroll_ = sidewaysScroller(watched, moved.x());
        dragScrollStart_ = dragScroll_ ? dragScroll_->value() : 0;
        // Follow the finger from where the strip is, even if it was caught mid-slide.
        // The first few pixels only decided that this is a swipe, so they don't move it.
        dragStartX_ = strip_->x() - (moved.x() > 0 ? kDragStart : -kDragStart);
    }
    if (dragScroll_) {
        const int slop = moved.x() > 0 ? kDragStart : -kDragStart;
        dragScroll_->setValue(dragScrollStart_ - (moved.x() - slop));
        return true;
    }
    trackDrag(mouse->globalPosition().toPoint().x(), mouse->timestamp());
    const int width = viewport_->width();
    const int first = 0;
    const int last = -(int(pages_.size()) - 1) * width;
    double x = dragStartX_ + moved.x();
    if (x > first) x = first + rubberBand(x - first, width);
    if (x < last) x = last - rubberBand(last - x, width);
    positionStrip(qRound(x));
    return true;
}

bool ChartCarousel::onRelease(QObject *watched, QMouseEvent *mouse) {
    if (!pressed_) return false;
    pressed_ = false;
    const bool wasCaught = caught_;
    caught_ = false;
    if (!dragging_) {
        // A tap on a caught graph lets it finish its slide.
        if (wasCaught) moveStripTo(current_, slides());
        return false;
    }
    dragging_ = false;
    if (auto *button = qobject_cast<QAbstractButton *>(watched)) button->setDown(false);
    if (dragScroll_) {
        dragScroll_ = nullptr;
        return true;
    }
    trackDrag(mouse->globalPosition().toPoint().x(), mouse->timestamp());
    const double velocity = releaseVelocity();
    // Decide by where the graph would coast to, not where the finger let go, so a quick
    // short flick turns the page and a slow drag back cancels it.
    const double offset = strip_->x() + current_ * viewport_->width();
    const double landing = offset + velocity * kCoast;
    const double needed = viewport_->width() * swipeThreshold;
    if (landing <= -needed && current_ < pages_.size() - 1)
        changeTo(current_ + 1, velocity);
    else if (landing >= needed && current_ > 0)
        changeTo(current_ - 1, velocity);
    else
        moveStripTo(current_, slides(), velocity);
    return true;
}
