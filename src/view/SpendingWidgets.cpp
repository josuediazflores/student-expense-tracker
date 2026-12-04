#include "SpendingWidgets.h"

#include <QAbstractButton>
#include <QApplication>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cstdlib>

namespace {
constexpr int kBarHeight = 5;
constexpr int kRowSpacing = 2;
// A pause this long starts a new trackpad gesture; macOS keeps sending momentum events
// after the fingers lift, so a gesture can't be ended by its phase alone.
constexpr quint64 kWheelGapMs = 200;
// A tiny but nonzero amount still shows a bar this wide.
constexpr int kMinimumSliver = 4;

// The rounded bar on its faint track. The track color comes from the palette so it works
// in light and dark.
class BarTrack : public QWidget {
public:
    BarTrack(double fraction, const QColor &color, QWidget *parent)
        : QWidget(parent), fraction_(std::clamp(fraction, 0.0, 1.0)), color_(color) {
        setFixedHeight(kBarHeight);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        const qreal radius = kBarHeight / 2.0;
        QColor track = palette().color(QPalette::Mid);
        track.setAlphaF(0.35);
        painter.setBrush(track);
        painter.drawRoundedRect(rect(), radius, radius);
        if (fraction_ <= 0) return;
        const int length = std::min(width(), std::max(kMinimumSliver, int(width() * fraction_)));
        painter.setBrush(color_);
        painter.drawRoundedRect(QRect(0, 0, length, height()), radius, radius);
    }

private:
    double fraction_;
    QColor color_;
};

// An activatable row draws a focus ring, since a plain widget has none of its own.
class BarRow : public QWidget {
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent *) override {
        if (!hasFocus()) return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(palette().color(QPalette::Highlight), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 6, 6);
    }
};

QWidget *makeRow(const CategoryBarRow &row, QWidget *parent) {
    auto *widget = new BarRow(parent);
    widget->setMinimumHeight(44);
    widget->setAccessibleName(
        QStringLiteral("%1, %2, %3").arg(row.label, row.amount, row.detail));
    auto *column = new QVBoxLayout(widget);
    column->setContentsMargins(2, 5, 2, 5);
    column->setSpacing(5);

    auto *top = new QHBoxLayout;
    top->setSpacing(8);
    auto *name = new ElidedLabel(row.label, widget);
    name->setMaximumWidth(name->sizeHint().width());
    name->setToolTip(row.label);
    auto *detail = new QLabel(row.detail, widget);
    detail->setTextFormat(Qt::PlainText);
    detail->setProperty("muted", true);
    QFont detailFont = detail->font();
    detailFont.setPointSize(11);
    detail->setFont(detailFont);
    auto *amount = new QLabel(row.amount, widget);
    amount->setTextFormat(Qt::PlainText);
    QFont bold = amount->font();
    bold.setBold(true);
    amount->setFont(bold);
    top->addWidget(name, 1);
    top->addWidget(detail);
    top->addStretch();
    top->addWidget(amount, 0, Qt::AlignRight);
    column->addLayout(top);
    column->addWidget(new BarTrack(row.fraction, row.color, widget));
    if (row.activatable) {
        widget->setCursor(Qt::PointingHandCursor);
        widget->setFocusPolicy(Qt::StrongFocus);
        // The row takes the clicks itself, so a tap on its name or bar activates it.
        for (QWidget *child : widget->findChildren<QWidget *>())
            child->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    return widget;
}
}  // namespace

ElidedLabel::ElidedLabel(const QString &text, QWidget *parent) : QLabel(text, parent) {
    setTextFormat(Qt::PlainText);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
}

void ElidedLabel::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setPen(palette().color(QPalette::WindowText));
    painter.drawText(rect(), int(alignment()),
                     fontMetrics().elidedText(text(), Qt::ElideRight, width()));
}

CategoryBars::CategoryBars(QWidget *parent) : QWidget(parent) {
    layout_ = new QVBoxLayout(this);
    layout_->setContentsMargins(0, 0, 0, 0);
    layout_->setSpacing(kRowSpacing);
    showAll_ = new QPushButton(this);
    showAll_->setFlat(true);
    showAll_->setCursor(Qt::PointingHandCursor);
    showAll_->hide();
    layout_->addWidget(showAll_, 0, Qt::AlignLeft);
    connect(showAll_, &QPushButton::clicked, this, [this] { setExpanded(!expanded_); });
}

void CategoryBars::setRows(const QVector<CategoryBarRow> &rows, const QString &purchaseAction) {
    qDeleteAll(rows_);
    rows_.clear();
    for (const CategoryBarRow &row : rows) {
        QWidget *widget = makeRow(row, this);
        if (row.activatable) {
            widget->installEventFilter(this);
            if (!purchaseAction.isEmpty()) {
                const QString description = tr("%1 for %2").arg(purchaseAction, row.label);
                widget->setAccessibleDescription(description);
                widget->setToolTip(description);
            }
        }
        layout_->insertWidget(int(rows_.size()), widget);
        rows_.append(widget);
    }
    updateRows();
}

bool CategoryBars::eventFilter(QObject *watched, QEvent *event) {
    auto *row = static_cast<QWidget *>(watched);
    bool activated = false;
    if (event->type() == QEvent::MouseButtonRelease) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        activated = mouse->button() == Qt::LeftButton && row->rect().contains(mouse->position().toPoint());
    } else if (event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        activated = key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space;
    }
    if (!activated) return false;
    emit rowActivated(int(rows_.indexOf(row)));
    return true;
}

int CategoryBars::visibleRowCount() const {
    return int(std::count_if(rows_.begin(), rows_.end(),
                             [](const QWidget *row) { return !row->isHidden(); }));
}

void CategoryBars::setExpanded(bool expanded) {
    expanded_ = expanded;
    updateRows();
}

QString CategoryBars::rowText(int index) const {
    const QWidget *row = rows_.value(index);
    return row ? row->accessibleName() : QString();
}

void CategoryBars::updateRows() {
    for (int i = 0; i < rows_.size(); ++i)
        rows_[i]->setVisible(expanded_ || i < collapsedRows);
    showAll_->setVisible(rows_.size() > collapsedRows);
    showAll_->setText(expanded_ ? tr("Show fewer")
                                : tr("Show all (%1)").arg(rows_.size()));
}

PeriodSwipe::PeriodSwipe(QWidget *area) : QObject(area), area_(area) {
    qApp->installEventFilter(this);
}

bool PeriodSwipe::eventFilter(QObject *watched, QEvent *event) {
    const QEvent::Type type = event->type();
    if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonRelease &&
        type != QEvent::Wheel)
        return false;
    auto *widget = qobject_cast<QWidget *>(watched);
    if (!widget || (widget != area_ && !area_->isAncestorOf(widget))) return false;
    if (type == QEvent::Wheel) return handleWheel(widget, static_cast<QWheelEvent *>(event));
    auto *mouse = static_cast<QMouseEvent *>(event);
    if (mouse->button() != Qt::LeftButton) return false;

    if (type == QEvent::MouseButtonPress) {
        const QPoint global = mouse->globalPosition().toPoint();
        // A press nobody accepts is offered to each parent in turn; keep the widget that
        // was actually under the finger.
        const bool offeredToParent =
            pressed_ && global == pressGlobal_ && widget->isAncestorOf(pressed_);
        if (!offeredToParent) pressed_ = widget;
        pressGlobal_ = global;
        return false;
    }

    if (!pressed_) return false;
    QWidget *start = pressed_;
    pressed_.clear();
    const QPoint delta = mouse->globalPosition().toPoint() - pressGlobal_;
    const int dx = delta.x();
    if (std::abs(dx) < threshold || std::abs(dx) <= sidewaysRatio * std::abs(delta.y()))
        return false;

    // The widget saw the press but not a release, so a button would stay drawn as pressed.
    if (auto *button = qobject_cast<QAbstractButton *>(start)) button->setDown(false);
    // Scroll areas here have no drag scrolling of their own, so the drag moves them.
    if (QScrollArea *scroller = sidewaysScroller(start, dx)) {
        QScrollBar *bar = scroller->horizontalScrollBar();
        bar->setValue(std::clamp(bar->value() - dx, bar->minimum(), bar->maximum()));
        return true;
    }
    emit swiped(dx < 0 ? 1 : -1);
    return true;
}

bool PeriodSwipe::handleWheel(QWidget *target, QWheelEvent *event) {
    const QPoint delta =
        event->pixelDelta().isNull() ? event->angleDelta() / 2 : event->pixelDelta();
    if (std::abs(delta.x()) <= std::abs(delta.y())) return false;
    const quint64 time = event->timestamp();
    if (event->phase() == Qt::ScrollBegin || time - lastWheelTime_ > kWheelGapMs) {
        wheelTotal_ = 0;
        wheelSpent_ = false;
    }
    lastWheelTime_ = time;
    if (sidewaysScroller(target, delta.x())) {
        // The bars are scrolling; momentum left over once they hit their edge must not
        // add up to a period change.
        wheelSpent_ = true;
        return false;
    }
    if (wheelSpent_) return true;
    wheelTotal_ += delta.x();
    if (std::abs(wheelTotal_) >= threshold) {
        wheelSpent_ = true;
        emit swiped(wheelTotal_ < 0 ? 1 : -1);
        wheelTotal_ = 0;
    }
    return true;
}

QScrollArea *PeriodSwipe::sidewaysScroller(const QWidget *from, int dx) const {
    for (const QWidget *w = from; w && w != area_; w = w->parentWidget()) {
        auto *scroll = const_cast<QScrollArea *>(qobject_cast<const QScrollArea *>(w));
        if (!scroll) continue;
        const QScrollBar *bar = scroll->horizontalScrollBar();
        // Dragging left pulls the content left, which moves the bar toward its maximum.
        if (dx < 0 ? bar->value() < bar->maximum() : bar->value() > bar->minimum())
            return scroll;
    }
    return nullptr;
}
