#include "SpendingWidgets.h"

#include <QApplication>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

#include <algorithm>
#include <cstdlib>

namespace {
constexpr int kBarHeight = 8;
constexpr int kRowSpacing = 10;
// A tiny but nonzero amount still shows a bar this wide.
constexpr int kMinimumSliver = 4;

// A name that elides instead of pushing the amount off a narrow screen.
class ElidedLabel : public QLabel {
public:
    explicit ElidedLabel(const QString &text, QWidget *parent) : QLabel(text, parent) {
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(rect(), int(alignment()),
                         fontMetrics().elidedText(text(), Qt::ElideRight, width()));
    }
};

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

QWidget *makeRow(const CategoryBarRow &row, QWidget *parent) {
    auto *widget = new QWidget(parent);
    widget->setAccessibleName(
        QStringLiteral("%1, %2, %3").arg(row.label, row.amount, row.detail));
    auto *column = new QVBoxLayout(widget);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(4);

    auto *top = new QHBoxLayout;
    top->setSpacing(8);
    auto *name = new ElidedLabel(row.label, widget);
    auto *amount = new QLabel(row.amount, widget);
    amount->setTextFormat(Qt::PlainText);
    QFont bold = amount->font();
    bold.setBold(true);
    amount->setFont(bold);
    top->addWidget(name, 1);
    top->addWidget(amount, 0, Qt::AlignRight);
    column->addLayout(top);

    auto *bottom = new QHBoxLayout;
    bottom->setSpacing(8);
    auto *detail = new QLabel(row.detail, widget);
    detail->setTextFormat(Qt::PlainText);
    QPalette muted = detail->palette();
    muted.setColor(QPalette::WindowText, muted.color(QPalette::PlaceholderText));
    detail->setPalette(muted);
    bottom->addWidget(new BarTrack(row.fraction, row.color, widget), 1);
    bottom->addWidget(detail, 0);
    column->addLayout(bottom);
    return widget;
}
}  // namespace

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

void CategoryBars::setRows(const QVector<CategoryBarRow> &rows) {
    qDeleteAll(rows_);
    rows_.clear();
    for (const CategoryBarRow &row : rows) {
        QWidget *widget = makeRow(row, this);
        layout_->insertWidget(int(rows_.size()), widget);
        rows_.append(widget);
    }
    updateRows();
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
    if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonRelease)
        return false;
    auto *widget = qobject_cast<QWidget *>(watched);
    if (!widget || (widget != area_ && !area_->isAncestorOf(widget))) return false;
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
    if (std::abs(dx) < threshold || std::abs(dx) <= 2 * std::abs(delta.y())) return false;
    if (scrollAreaWantsDrag(start, dx)) return false;

    // The button saw the press but not a release, so it would stay drawn as pressed.
    if (auto *button = qobject_cast<QPushButton *>(start)) button->setDown(false);
    emit swiped(dx < 0 ? 1 : -1);
    return true;
}

bool PeriodSwipe::scrollAreaWantsDrag(const QWidget *from, int dx) const {
    for (const QWidget *w = from; w && w != area_; w = w->parentWidget()) {
        const auto *scroll = qobject_cast<const QScrollArea *>(w);
        if (!scroll) continue;
        const QScrollBar *bar = scroll->horizontalScrollBar();
        // Dragging left pulls the content left, which moves the bar toward its maximum.
        if (dx < 0 ? bar->value() < bar->maximum() : bar->value() > bar->minimum()) return true;
    }
    return false;
}
