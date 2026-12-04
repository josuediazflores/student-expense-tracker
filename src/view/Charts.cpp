#include "Charts.h"

#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QVBoxLayout>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <array>

QVector<QColor> chartCategoryColors(bool dark) {
    // Checked with the data-viz palette validator on the app's card colors (#ffffff and
    // #222226): every neighboring pair stays apart for the common kinds of color blindness.
    // In light mode four of them are faint against white, so pages show labels with them.
    static const std::array<const char *, 8> light{"#257de0", "#f47230", "#00b894", "#f2a600",
                                                   "#ee7fac", "#008a17", "#6a4ce2", "#ec4647"};
    static const std::array<const char *, 8> darkSteps{"#338ced", "#e76624", "#00a888",
                                                       "#d28e05", "#e24d8b", "#0aac23",
                                                       "#9887ef", "#eb6263"};
    QVector<QColor> colors;
    for (const char *hex : dark ? darkSteps : light) colors.append(QColor(hex));
    return colors;
}

QFont chartFont(const QWidget *widget) {
    QFont font = widget->font();
    font.setPointSize(11);
    return font;
}

namespace {
// Room kept beside a selected group when scrolling to it, so its wider label shows too.
constexpr int kSelectionMargin = 80;

// The plot area's top and bottom, shared by the axis and the bars so the ticks line up.
// Room above for an amount label and below for the group label.
std::pair<qreal, qreal> plotRange(const QWidget *widget, int height) {
    const QFontMetrics metrics(chartFont(widget), widget);
    return {qreal(metrics.height() + 4), qreal(height - metrics.height() - 6)};
}

// A bar with rounded top corners, flat on its baseline, like Home's weekly chart.
QPainterPath barShape(const QRectF &bar) {
    // At most 4px at the top and square on the baseline, so short bars still read as bars.
    const qreal radius = qMin(4.0, qMin(bar.width() / 2, bar.height()));
    const qreal arc = 2 * radius;
    QPainterPath shape(QPointF(bar.left(), bar.bottom()));
    shape.lineTo(bar.left(), bar.top() + radius);
    shape.arcTo(bar.left(), bar.top(), arc, arc, 180, -90);
    shape.arcTo(bar.right() - arc, bar.top(), arc, arc, 90, -90);
    shape.lineTo(bar.right(), bar.bottom());
    shape.closeSubpath();
    return shape;
}

// Keep the radial ends inside their category's angular span. A narrow slice gets
// smaller corners so its neighbors cannot cover it.
QPainterPath roundedRingSlice(const QRectF &ring, qreal thickness, qreal start, qreal sweep, qreal maxCorner) {
    const qreal half = thickness / 2;
    const QRectF outer = ring.adjusted(-half, -half, half, half);
    const QRectF inner = ring.adjusted(half, half, -half, -half);
    const qreal innerRadius = inner.width() / 2;
    const qreal outerRadius = outer.width() / 2;
    const qreal corner = qMin(maxCorner, innerRadius * qDegreesToRadians(sweep) / 2);
    const qreal outerTrim = qRadiansToDegrees(corner / outerRadius);
    const qreal innerTrim = qRadiansToDegrees(corner / innerRadius);
    const qreal end = start - sweep;
    const QPointF first = QLineF::fromPolar(1, start).p2();
    const QPointF last = QLineF::fromPolar(1, end).p2();
    const QPointF center = ring.center();

    QPainterPath path;
    path.arcMoveTo(outer, start - outerTrim);
    const QPointF outerStart = path.currentPosition();
    path.arcTo(outer, start - outerTrim, -(sweep - 2 * outerTrim));
    path.quadTo(center + last * outerRadius, center + last * (outerRadius - corner));
    path.lineTo(center + last * (innerRadius + corner));
    const QPointF innerEnd = center + QLineF::fromPolar(innerRadius, end + innerTrim).p2();
    path.quadTo(center + last * innerRadius, innerEnd);
    path.arcTo(inner, end + innerTrim, qMax(0.0, sweep - 2 * innerTrim));
    path.quadTo(center + first * innerRadius, center + first * (innerRadius + corner));
    path.lineTo(center + first * (outerRadius - corner));
    path.quadTo(center + first * outerRadius, outerStart);
    path.closeSubpath();
    return path;
}

QString groupSummary(const BarGroup &group, const QStringList &seriesNames) {
    QStringList parts;
    for (qsizetype i = 0; i < group.values.size(); ++i) {
        const QString name = i < seriesNames.size() ? seriesNames.at(i) : QString();
        parts.append(name.isEmpty() || group.values.size() == 1
                         ? group.values.at(i).amount
                         : QStringLiteral("%1 %2").arg(name, group.values.at(i).amount));
    }
    return QStringLiteral("%1: %2").arg(group.label, parts.join(QStringLiteral(", ")));
}

// Every amount shows when there are few single bars; otherwise only the selected group's,
// so the chart never turns into a wall of numbers.
bool showsAllAmounts(const BarChartData &data) {
    return data.groups.size() <= 6 &&
           std::all_of(data.groups.cbegin(), data.groups.cend(),
                       [](const BarGroup &group) { return group.values.size() <= 1; });
}

class BarLegend : public QWidget {
public:
    explicit BarLegend(BarChart *chart) : QWidget(chart) {
        setObjectName(QStringLiteral("chartLegend"));
        setFixedHeight(QFontMetrics(chartFont(this), this).height() + 6);
    }
    void setEntries(const QStringList &names, const QVector<QColor> &colors) {
        names_ = names;
        colors_ = colors;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QFont font = chartFont(this);
        const QFontMetrics metrics(font, this);
        painter.setFont(font);
        qreal x = 0;
        const qreal dot = 8;
        for (qsizetype i = 0; i < names_.size(); ++i) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(i < colors_.size() ? colors_.at(i) : palette().color(QPalette::Text));
            painter.drawEllipse(QRectF(x, (height() - dot) / 2, dot, dot));
            x += dot + 6;
            painter.setPen(palette().color(QPalette::WindowText));
            painter.drawText(QRectF(x, 0, width() - x, height()), Qt::AlignLeft | Qt::AlignVCenter,
                             names_.at(i));
            x += metrics.horizontalAdvance(names_.at(i)) + 16;
        }
    }

private:
    QStringList names_;
    QVector<QColor> colors_;
};
}  // namespace

class BarCanvas : public QWidget {
public:
    explicit BarCanvas(BarChart *chart) : QWidget(), chart_(chart) {}

    qreal groupWidth() const {
        const int groups = chart_->groupCount();
        return groups == 0 ? width() : qreal(width()) / groups;
    }

protected:
    void paintEvent(QPaintEvent *) override {
        const BarChartData &data = chart_->data_;
        QPainter painter(this);
        const QFont labels = chartFont(this);
        QFont values = labels;
        values.setBold(true);
        const QFontMetrics labelMetrics(labels, this);
        const QFontMetrics valueMetrics(values, this);
        const qreal lineHeight = labelMetrics.height();
        const auto [top, bottom] = plotRange(this, height());
        const qreal plotHeight = bottom - top;

        for (int i = 0; i < 3; ++i) {
            const qreal y = top + i * plotHeight / 2;
            painter.setPen(QPen(chart_->grid_, 1, i == 2 ? Qt::SolidLine : Qt::DashLine));
            painter.drawLine(QPointF(0, y), QPointF(width(), y));
        }

        painter.setRenderHint(QPainter::Antialiasing);
        const qreal column = groupWidth();
        const bool allAmounts = showsAllAmounts(data);
        const int selected = chart_->selected_;
        for (int g = 0; g < data.groups.size(); ++g) {
            const BarGroup &group = data.groups.at(g);
            const qreal left = g * column;
            const int count = int(group.values.size());
            const qreal gap = count > 1 ? 2 : 0;
            const qreal barWidth = count == 0 ? 0 : qMin(30.0, (column * 0.6 - gap * (count - 1)) / count);
            const qreal pairWidth = count * barWidth + (count - 1) * gap;
            const qreal fade = selected >= 0 && selected != g ? 0.35 : 1.0;
            qreal tallest = bottom;
            for (int v = 0; v < count; ++v) {
                const qreal fraction = std::clamp(group.values.at(v).fraction, 0.0, 1.0);
                const qreal height = fraction * plotHeight;
                if (height <= 0) continue;
                const QRectF bar(left + (column - pairWidth) / 2 + v * (barWidth + gap),
                                 bottom - height, barWidth, height);
                tallest = qMin(tallest, bar.top());
                QColor color = v < chart_->seriesColors_.size() ? chart_->seriesColors_.at(v)
                                                                : palette().color(QPalette::Highlight);
                color.setAlphaF(color.alphaF() * fade);
                painter.setPen(Qt::NoPen);
                painter.setBrush(color);
                painter.drawPath(barShape(bar));
            }
            if (allAmounts || g == selected) {
                QStringList amounts;
                for (const BarValue &value : group.values) amounts.append(value.amount);
                const QString text = amounts.join(QStringLiteral(" · "));
                // A selected group's label may spread over its neighbors to stay readable.
                const qreal wanted = g == selected && !allAmounts
                                         ? qMax(column, qreal(valueMetrics.horizontalAdvance(text) + 8))
                                         : column;
                const qreal labelWidth = qMin(qreal(width()), wanted);
                // Centered over the group, but kept inside the canvas at either end.
                const qreal labelLeft =
                    std::clamp(left + (column - labelWidth) / 2, 0.0, width() - labelWidth);
                painter.setFont(values);
                painter.setPen(palette().color(QPalette::WindowText));
                painter.drawText(QRectF(labelLeft, tallest - lineHeight - 3,
                                        labelWidth, lineHeight),
                                 Qt::AlignCenter,
                                 valueMetrics.elidedText(text, Qt::ElideRight, int(labelWidth) - 4));
            }
            painter.setFont(labels);
            painter.setPen(chart_->muted_);
            painter.drawText(QRectF(left, bottom + 5, column, lineHeight), Qt::AlignCenter,
                             labelMetrics.elidedText(group.label, Qt::ElideRight, int(column) - 4));
        }
    }

    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        placeButtons();
    }

public:
    void placeButtons() {
        const qreal column = groupWidth();
        for (int i = 0; i < chart_->buttons_.size(); ++i) {
            const int left = qRound(i * column);
            const int right = qRound((i + 1) * column);
            chart_->buttons_.at(i)->setGeometry(left, 0, right - left, height());
        }
    }

private:
    BarChart *chart_;
};

class BarAxis : public QWidget {
public:
    explicit BarAxis(BarChart *chart) : QWidget(chart), chart_(chart) {}
    void refit() {
        const QFontMetrics metrics(chartFont(this), this);
        int widest = metrics.horizontalAdvance(QStringLiteral("$0"));
        widest = qMax(widest, metrics.horizontalAdvance(chart_->data_.topTick));
        widest = qMax(widest, metrics.horizontalAdvance(chart_->data_.middleTick));
        setFixedWidth(widest + 8);
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        const QFont font = chartFont(this);
        painter.setFont(font);
        painter.setPen(chart_->muted_);
        const qreal lineHeight = QFontMetrics(font, this).height();
        // The canvas's height, not the axis's: a scroll bar under the bars shortens it.
        const auto [top, bottom] = plotRange(this, chart_->canvas_->height());
        const std::array<QString, 3> ticks{chart_->data_.topTick, chart_->data_.middleTick,
                                           QStringLiteral("$0")};
        for (size_t i = 0; i < ticks.size(); ++i) {
            const qreal y = top + i * (bottom - top) / 2;
            painter.drawText(QRectF(0, y - lineHeight / 2, width() - 6, lineHeight),
                             Qt::AlignRight | Qt::AlignVCenter, ticks.at(i));
        }
    }

private:
    BarChart *chart_;
};

BarChart::BarChart(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("barChart"));
    // Pages give it a specific name, such as "Income vs. spend by month".
    setAccessibleName(QStringLiteral("Bar chart"));
    setMinimumHeight(150);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    legend_ = new BarLegend(this);
    legend_->hide();
    layout->addWidget(legend_);
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    axis_ = new BarAxis(this);
    row->addWidget(axis_);
    scroll_ = new QScrollArea;
    scroll_->setObjectName(QStringLiteral("barChartScroll"));
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(false);
    scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // No desktop scroll bar on a phone: the bars scroll by dragging or swiping them.
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->viewport()->setAutoFillBackground(false);
    canvas_ = new BarCanvas(this);
    scroll_->setWidget(canvas_);
    // setWidget turns background filling on; the chart sits on its card's color instead.
    canvas_->setAutoFillBackground(false);
    scroll_->setStyleSheet(QStringLiteral("QScrollArea#barChartScroll { background: transparent; }"));
    scroll_->viewport()->installEventFilter(this);
    row->addWidget(scroll_, 1);
    layout->addLayout(row, 1);
    grid_ = palette().color(QPalette::Mid);
    muted_ = palette().color(QPalette::PlaceholderText);
}

void BarChart::setData(const BarChartData &data) {
    data_ = data;
    if (selected_ >= data_.groups.size()) selected_ = -1;
    rebuildButtons();
    updateLegend();
    axis_->refit();
    updateCanvasWidth();
    QStringList summaries;
    for (const BarGroup &group : data_.groups) summaries.append(groupSummary(group, data_.seriesNames));
    setAccessibleDescription(summaries.join(QStringLiteral(". ")));
    canvas_->update();
}

void BarChart::setColors(const QVector<QColor> &seriesColors, const QColor &grid,
                         const QColor &muted) {
    seriesColors_ = seriesColors;
    grid_ = grid;
    muted_ = muted;
    updateLegend();
    axis_->update();
    canvas_->update();
}

void BarChart::setSelectedGroup(int index) {
    const int next = index >= 0 && index < groupCount() ? index : -1;
    if (next == selected_) return;
    selected_ = next;
    if (selected_ >= 0) scroll_->ensureWidgetVisible(buttons_.at(selected_), kSelectionMargin, 0);
    canvas_->update();
}

QPushButton *BarChart::groupButton(int index) const {
    return index >= 0 && index < buttons_.size() ? buttons_.at(index) : nullptr;
}

void BarChart::rebuildButtons() {
    qDeleteAll(buttons_);
    buttons_.clear();
    for (int i = 0; i < data_.groups.size(); ++i) {
        auto *button = new QPushButton(canvas_);
        button->setObjectName(QStringLiteral("chartGroup"));
        button->setFlat(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::StrongFocus);
        // Invisible except for the focus ring; the canvas paints the bars underneath.
        button->setStyleSheet(QStringLiteral(
            "QPushButton { background: transparent; border: 2px solid transparent;"
            " border-radius: 8px; min-height: 0; padding: 0; }"
            "QPushButton:focus { border-color: palette(highlight); }"));
        const QString summary = groupSummary(data_.groups.at(i), data_.seriesNames);
        button->setAccessibleName(summary);
        button->setToolTip(summary);
        connect(button, &QPushButton::clicked, this, [this, i] {
            setSelectedGroup(i);
            emit groupSelected(i);
        });
        button->show();
        buttons_.append(button);
    }
    canvas_->placeButtons();
}

void BarChart::updateLegend() {
    auto *legend = static_cast<BarLegend *>(legend_);
    legend->setEntries(data_.seriesNames, seriesColors_);
    legend_->setVisible(data_.seriesNames.size() > 1);
}

void BarChart::updateCanvasWidth() {
    const int viewport = scroll_->viewport()->width();
    const int needed = int(data_.groups.size()) * minimumGroupWidth;
    canvas_->setFixedSize(qMax(viewport, needed), scroll_->height());
    canvas_->placeButtons();
    // Keep the newest group in view, or the selected one when there is a selection. Queued:
    // the scroll area updates its range only after it handles the canvas's new size.
    QMetaObject::invokeMethod(this, [this] {
        if (selected_ >= 0)
            scroll_->ensureWidgetVisible(buttons_.at(selected_), kSelectionMargin, 0);
        else
            scroll_->horizontalScrollBar()->setValue(scroll_->horizontalScrollBar()->maximum());
    }, Qt::QueuedConnection);
}

bool BarChart::eventFilter(QObject *watched, QEvent *event) {
    if (watched == scroll_->viewport() && event->type() == QEvent::Resize) updateCanvasWidth();
    return QWidget::eventFilter(watched, event);
}

RingChart::RingChart(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("ringChart"));
    // Pages give it a specific name, such as "Spending by category".
    setAccessibleName(QStringLiteral("Ring chart"));
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    track_ = palette().color(QPalette::Mid);
    muted_ = palette().color(QPalette::PlaceholderText);
}

void RingChart::setSlices(const QVector<RingSlice> &slices, double total) {
    slices_ = slices;
    total_ = total;
    if (selected_ >= slices_.size()) selected_ = -1;
    updateDescription();
    update();
}

void RingChart::setCenter(const QString &label, const QString &amount) {
    centerLabel_ = label;
    centerAmount_ = amount;
    updateDescription();
    update();
}

void RingChart::setColors(const QVector<QColor> &sliceColors, const QColor &track,
                          const QColor &muted) {
    colors_ = sliceColors;
    track_ = track;
    muted_ = muted;
    update();
}

void RingChart::setSelectedSlice(int index) {
    const int next = index >= 0 && index < slices_.size() ? index : -1;
    if (next == selected_) return;
    selected_ = next;
    updateDescription();
    update();
    emit selectionChanged(next);
}

QRectF RingChart::ringBounds() const {
    const qreal side = qMin(width(), height());
    // Inset by half the selected thickness so the grown slice still fits.
    const qreal inset = thickness() / 2 + 3;
    return QRectF((width() - side) / 2 + inset, (height() - side) / 2 + inset, side - 2 * inset,
                  side - 2 * inset);
}

qreal RingChart::thickness() const {
    return qMax(8.0, qMin(width(), height()) * (wideBand_ ? 0.22 : 0.08));
}

double RingChart::ringTotal() const {
    double sum = 0;
    for (const RingSlice &slice : slices_) sum += qMax(0.0, slice.value);
    return qMax(sum, total_);
}

std::pair<double, double> RingChart::sliceSpan(int index) const {
    const double total = ringTotal();
    if (index < 0 || index >= slices_.size() || total <= 0) return {0, 0};
    double start = 0;
    for (int i = 0; i < index; ++i) start += qMax(0.0, slices_.at(i).value) / total * 360;
    return {start, start + qMax(0.0, slices_.at(index).value) / total * 360};
}

int RingChart::sliceAt(const QPointF &point) const {
    const QRectF ring = ringBounds();
    const QPointF offset = point - ring.center();
    const qreal distance = std::hypot(offset.x(), offset.y());
    const qreal radius = ring.width() / 2;
    const qreal hitWidth = wideBand_ ? thickness() / 2 + 3 : thickness();
    if (distance < radius - hitWidth || distance > radius + hitWidth) return -1;
    // Degrees clockwise from 12 o'clock; screen y grows downward.
    double angle = qRadiansToDegrees(std::atan2(offset.x(), -offset.y()));
    if (angle < 0) angle += 360;
    for (int i = 0; i < slices_.size(); ++i) {
        const auto [start, end] = sliceSpan(i);
        if (angle >= start && angle < end) return i;
    }
    return -1;
}

void RingChart::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF ring = ringBounds();
    const qreal width = thickness();

    painter.setPen(QPen(track_, width, Qt::SolidLine, Qt::FlatCap));
    painter.drawEllipse(ring);

    int visible = 0;
    for (const RingSlice &slice : slices_) visible += slice.value > 0 ? 1 : 0;
    // A small gap between neighboring slices keeps them apart without relying on color.
    for (int i = 0; i < slices_.size(); ++i) {
        const auto [start, end] = sliceSpan(i);
        const double gap = visible > 1 ? qMin(1.5, (end - start) / 2) : 0;
        const double sweep = end - start - gap;
        if (sweep <= 0) continue;
        QColor color = i < colors_.size() ? colors_.at(i) : palette().color(QPalette::Highlight);
        if (selected_ >= 0 && selected_ != i) color.setAlphaF(color.alphaF() * 0.35);
        const qreal sliceWidth = i == selected_ ? width + 6 : width;
        if (visible > 1) {
            const qreal corner = wideBand_ ? 7.0 : 0.45 * sliceWidth;
            painter.fillPath(roundedRingSlice(ring, sliceWidth, 90 - start - gap / 2, sweep, corner), color);
            continue;
        }
        // A lone slice on its track gets round ends, like a progress ring.
        const Qt::PenCapStyle cap = sweep < 359 ? Qt::RoundCap : Qt::FlatCap;
        painter.setPen(QPen(color, sliceWidth, Qt::SolidLine, cap));
        // Qt counts 1/16 degrees counter-clockwise from 3 o'clock.
        painter.drawArc(ring, int((90 - start - gap / 2) * 16), int(-sweep * 16));
    }

    const bool showSlice = selected_ >= 0;
    const QString label = showSlice ? slices_.at(selected_).label : centerLabel_;
    const QString amount = showSlice ? slices_.at(selected_).amount : centerAmount_;
    const qreal inset = wideBand_ ? width / 2 : width;
    const QRectF inner = ring.adjusted(inset, inset, -inset, -inset);
    QFont amountFont = font();
    amountFont.setBold(true);
    amountFont.setPointSizeF(qBound(13.0, inner.width() / (wideBand_ ? 5 : 7), 26.0));
    // A long total ("$10,444.00") shrinks to fit inside the ring rather than losing digits.
    const qreal room = inner.width() * 0.88;
    while (amountFont.pointSizeF() > 11 && QFontMetricsF(amountFont, this).horizontalAdvance(amount) > room)
        amountFont.setPointSizeF(amountFont.pointSizeF() - 1);
    QFont labelFont = font();
    labelFont.setPointSize(11);
    const QFontMetrics amountMetrics(amountFont, this);
    const QFontMetrics labelMetrics(labelFont, this);
    const qreal blockHeight = (amount.isEmpty() ? 0 : amountMetrics.height()) + labelMetrics.height();
    const qreal top = inner.center().y() - blockHeight / 2;
    painter.setFont(labelFont);
    painter.setPen(muted_);
    painter.drawText(QRectF(inner.left(), top, inner.width(), labelMetrics.height()), Qt::AlignCenter,
                     labelMetrics.elidedText(label, Qt::ElideRight, int(inner.width())));
    painter.setFont(amountFont);
    painter.setPen(palette().color(QPalette::WindowText));
    painter.drawText(QRectF(inner.left(), top + labelMetrics.height(), inner.width(),
                            amountMetrics.height()),
                     Qt::AlignCenter,
                     amountMetrics.elidedText(amount, Qt::ElideRight, int(inner.width())));

    if (hasFocus()) {
        painter.setPen(QPen(palette().color(QPalette::Highlight), 2));
        painter.setBrush(Qt::NoBrush);
        const qreal side = qMin(this->width(), height()) - 2;
        painter.drawEllipse(QRectF((this->width() - side) / 2, (height() - side) / 2, side, side));
    }
}

void RingChart::mousePressEvent(QMouseEvent *event) {
    // The tap counts on release, so a swipe that starts on a slice doesn't select it.
    pressedSlice_ = sliceAt(event->position());
    event->accept();
}

void RingChart::mouseReleaseEvent(QMouseEvent *event) {
    const int index = sliceAt(event->position());
    // Sliding off the slice before letting go cancels the tap.
    if (index != pressedSlice_) return;
    pressedSlice_ = -1;
    setSelectedSlice(index == selected_ ? -1 : index);
    if (selected_ >= 0) emit sliceSelected(selected_);
}

void RingChart::keyPressEvent(QKeyEvent *event) {
    const int count = int(slices_.size());
    // Arrows step over slices with nothing to show, since they take no room on the ring.
    const auto step = [&](int direction) {
        int index = selected_;
        for (int tries = 0; tries < count; ++tries) {
            index = index < 0 ? (direction > 0 ? 0 : count - 1) : (index + direction + count) % count;
            if (slices_.at(index).value > 0) return index;
        }
        return -1;
    };
    switch (event->key()) {
    case Qt::Key_Right:
    case Qt::Key_Down:
    case Qt::Key_Left:
    case Qt::Key_Up: {
        const int next = step(event->key() == Qt::Key_Right || event->key() == Qt::Key_Down ? 1 : -1);
        if (next < 0) return QWidget::keyPressEvent(event);
        setSelectedSlice(next);
        break;
    }
    case Qt::Key_Escape:
        if (selected_ < 0) return QWidget::keyPressEvent(event);
        setSelectedSlice(-1);
        return;
    default:
        return QWidget::keyPressEvent(event);
    }
    emit sliceSelected(selected_);
}

void RingChart::updateDescription() {
    QStringList parts;
    if (!centerLabel_.isEmpty() || !centerAmount_.isEmpty())
        parts.append(QStringLiteral("%1 %2").arg(centerLabel_, centerAmount_).trimmed());
    for (const RingSlice &slice : slices_)
        parts.append(QStringLiteral("%1 %2").arg(slice.label, slice.amount).trimmed());
    if (selected_ >= 0)
        parts.append(QStringLiteral("Selected: %1").arg(slices_.at(selected_).label));
    setAccessibleDescription(parts.join(QStringLiteral(". ")));
}

BulletBar::BulletBar(QWidget *parent)
    : QWidget(parent),
      fill_(palette().color(QPalette::Highlight)),
      track_(palette().color(QPalette::Mid)),
      tick_(palette().color(QPalette::WindowText)) {}

void BulletBar::setValues(double fraction, double pace) {
    fraction_ = std::clamp(fraction, 0.0, 1.0);
    pace_ = pace < 0 ? -1 : std::min(pace, 1.0);
    update();
}

void BulletBar::setColors(const QColor &fill, const QColor &track, const QColor &tick) {
    fill_ = fill;
    track_ = track;
    tick_ = tick;
    update();
}

void BulletBar::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    // The tick stands a little taller than the bar so it reads as a mark across it.
    constexpr qreal tickOverhang = 2;
    constexpr qreal tickWidth = 2;
    const qreal barHeight = std::max<qreal>(2, height() - 2 * tickOverhang);
    const QRectF bar(0, (height() - barHeight) / 2, width(), barHeight);

    QPainterPath track;
    track.addRoundedRect(bar, barHeight / 2, barHeight / 2);
    painter.fillPath(track, track_);

    painter.save();
    painter.setClipPath(track);
    painter.fillRect(QRectF(bar.left(), bar.top(), bar.width() * fraction_, bar.height()), fill_);
    painter.restore();

    if (!hasTick()) return;
    // Kept inside the widget so a pace of 0 or 1 still shows its whole tick.
    const qreal x = std::clamp(pace_ * width(), tickWidth / 2, width() - tickWidth / 2);
    painter.fillRect(QRectF(x - tickWidth / 2, 0, tickWidth, height()), tick_);
}
