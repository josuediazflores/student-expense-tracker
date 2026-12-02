#pragma once

// Home page parts.

#include "Theme.h"

class WeeklySpendingPlot : public QWidget {
public:
    WeeklySpendingPlot() {
        setObjectName(QStringLiteral("weeklySpendingPlot"));
        setAccessibleName(QStringLiteral("Weekly spending chart, oldest week first"));
        setFixedHeight(142);
        for (auto &button : weekButtons_) {
            button = new QPushButton(this);
            button->setObjectName(QStringLiteral("weekColumn"));
            button->setFocusPolicy(Qt::StrongFocus);
            button->setCursor(Qt::PointingHandCursor);
        }
    }

    void setSpending(const WeeklySpending &spending) {
        spending_ = spending;
        QStringList weeks;
        for (int i = 0; i < WeeklySpending::weekCount; ++i) {
            const auto &week = spending_.weeks.at(i);
            const QString summary = QStringLiteral("%1, %2 spent").arg(week.period, week.amount);
            weeks.append(summary);
            weekButtons_[i]->setAccessibleName(QStringLiteral("Daily breakdown for %1").arg(summary));
            weekButtons_[i]->setToolTip(summary);
        }
        positionWeekButtons();
        setAccessibleDescription(weeks.join(QStringLiteral(". ")));
        update();
    }

    QPushButton *weekButton(int i) const { return weekButtons_.at(i); }

    void setColors(const QColor &accent, const QColor &grid, const QColor &muted) {
        accent_ = accent;
        grid_ = grid;
        muted_ = muted;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        const QFont labels = labelFont();
        const QFontMetrics metrics(labels, this);
        const QRectF plot = plotBounds(metrics);
        const qreal columnWidth = plot.width() / WeeklySpending::weekCount;
        const qreal labelHeight = metrics.height();

        QPainter painter(this);
        painter.setFont(labels);
        const std::array<QString, 3> ticks{spending_.topTick, spending_.middleTick, QStringLiteral("$0")};
        for (size_t index = 0; index < ticks.size(); ++index) {
            const qreal y = plot.top() + index * plot.height() / 2;
            painter.setPen(QPen(grid_, 1, index == ticks.size() - 1 ? Qt::SolidLine : Qt::DashLine));
            painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
            painter.setPen(muted_);
            const QRectF label(0, y - labelHeight / 2, plot.left() - 8, labelHeight);
            painter.drawText(label, Qt::AlignRight | Qt::AlignVCenter,
                             metrics.elidedText(ticks.at(index), Qt::ElideRight, int(label.width())));
        }

        painter.setRenderHint(QPainter::Antialiasing);
        const qreal barWidth = qMin(38.0, columnWidth * 0.52);
        QFont values = labels;
        values.setBold(true);
        const QFontMetrics valueMetrics(values, this);
        const int available = int(columnWidth) - 4;
        for (int index = 0; index < WeeklySpending::weekCount; ++index) {
            const auto &week = spending_.weeks.at(index);
            const qreal x = plot.left() + index * columnWidth;
            const qreal barHeight = week.fraction * plot.height();
            const qreal barTop = plot.bottom() - barHeight;
            if (barHeight > 0) {
                painter.setBrush(accent_);
                painter.setPen(Qt::NoPen);
                const QRectF bar(x + (columnWidth - barWidth) / 2, barTop, barWidth, barHeight);
                const qreal bottomRadius = qMin(3.0, qMin(bar.width(), bar.height()) / 2);
                const qreal topRadius = qMin(7.0, qMin(bar.width() / 2, bar.height() - bottomRadius));
                const qreal topDiameter = 2 * topRadius;
                const qreal bottomDiameter = 2 * bottomRadius;

                QPainterPath shape(QPointF(bar.left() + topRadius, bar.top()));
                shape.arcTo(bar.right() - topDiameter, bar.top(), topDiameter, topDiameter, 90, -90);
                shape.arcTo(bar.right() - bottomDiameter, bar.bottom() - bottomDiameter,
                            bottomDiameter, bottomDiameter, 0, -90);
                shape.arcTo(bar.left(), bar.bottom() - bottomDiameter,
                            bottomDiameter, bottomDiameter, -90, -90);
                shape.arcTo(bar.left(), bar.top(), topDiameter, topDiameter, 180, -90);
                shape.closeSubpath();
                painter.drawPath(shape);
            }
            painter.setPen(palette().color(QPalette::WindowText));
            painter.setFont(values);
            const QRectF amountRect(x, barTop - labelHeight - 3, columnWidth, labelHeight);
            painter.drawText(amountRect, Qt::AlignCenter,
                             valueMetrics.elidedText(week.amount, Qt::ElideRight, available));
            painter.setFont(labels);
            painter.setPen(muted_);
            const QRectF dateRect(x, plot.bottom() + 5, columnWidth, labelHeight);
            painter.drawText(dateRect, Qt::AlignCenter,
                             metrics.elidedText(week.startLabel, Qt::ElideRight, available));
        }
    }

    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        positionWeekButtons();
    }

private:
    void positionWeekButtons() {
        const QRectF plot = plotBounds(QFontMetrics(labelFont(), this));
        const qreal step = plot.width() / WeeklySpending::weekCount;
        for (int i = 0; i < WeeklySpending::weekCount; ++i) {
            const int left = qRound(plot.left() + i * step);
            const int right = qRound(plot.left() + (i + 1) * step);
            weekButtons_[i]->setGeometry(left, 0, right - left, height());
        }
    }
    std::array<QPushButton *, WeeklySpending::weekCount> weekButtons_{};

    QFont labelFont() const {
        QFont labels = font();
        labels.setPointSize(11);
        return labels;
    }

    QRectF plotBounds(const QFontMetrics &metrics) const {
        const int tickWidth = qMax(metrics.horizontalAdvance(spending_.topTick),
                                   metrics.horizontalAdvance(spending_.middleTick));
        const int left = qMin(width() / 4, tickWidth + 12);
        const int top = metrics.height() + 4;
        const int bottom = height() - metrics.height() - 6;
        return QRectF(left, top, width() - left, bottom - top);
    }

    WeeklySpending spending_;
    QColor accent_;
    QColor grid_;
    QColor muted_;
};
