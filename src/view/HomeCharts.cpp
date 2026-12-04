// LineChart and ChartKey, the widgets Home's pace graph and category ring are built from.
// Declared in Charts.h; kept apart from Charts.cpp to keep that file short.
#include "Charts.h"
#include "SpendingWidgets.h"

#include <QFontMetrics>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>

#include <algorithm>
#include <array>

namespace {
constexpr int kPlotMinimumHeight = 140;
constexpr int kLineWidth = 2;
constexpr int kKeyRowSpacing = 4;
constexpr int kSwatchSize = 12;
constexpr int kIconSize = 16;

// The reference is dashed in the plot and in its key sample, so the two look alike.
QPen referencePen(const QColor &color) {
    QPen pen(color, kLineWidth, Qt::CustomDashLine, Qt::FlatCap);
    pen.setDashPattern({3, 3});
    return pen;
}

// A short sample of one line in the key. The lineStyle property says which kind it is.
class LineSample : public QWidget {
public:
    LineSample(const QString &style, const QColor &color, QWidget *parent)
        : QWidget(parent), style_(style), color_(color) {
        setProperty("lineStyle", style);
        setFixedSize(24, 12);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const qreal y = height() / 2.0;
        if (style_ == QLatin1String("dashed"))
            painter.setPen(referencePen(color_));
        else
            painter.setPen(QPen(color_, style_ == QLatin1String("thin") ? 1 : kLineWidth, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(1, y), QPointF(width() - 1, y));
    }

private:
    QString style_;
    QColor color_;
};

// A rounded square of one category color, for the key.
class KeySwatch : public QWidget {
public:
    KeySwatch(const QColor &color, QWidget *parent) : QWidget(parent), color_(color) {
        setObjectName(QStringLiteral("chartKeySwatch"));
        setProperty("swatchColor", color.name());
        setFixedSize(kSwatchSize, kSwatchSize);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color_);
        painter.drawRoundedRect(rect(), 3, 3);
    }

private:
    QColor color_;
};

QString lastValueText(const QString &name, const QVector<double> &values) {
    return QStringLiteral("%1 %2 on day %3")
        .arg(name, QString::number(values.last(), 'f', 2))
        .arg(values.size());
}
}  // namespace

// The plot: gridlines with ticks, the comparison, the dashed reference and the solid line.
class LinePlot : public QWidget {
public:
    explicit LinePlot(LineChart *chart) : QWidget(chart), chart_(chart) {
        setMinimumSize(120, kPlotMinimumHeight);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

    QSize sizeHint() const override { return {300, 180}; }

protected:
    void paintEvent(QPaintEvent *) override {
        const LineChartData &data = chart_->data_;
        QPainter painter(this);
        const QFont font = chartFont(this);
        const QFontMetrics metrics(font, this);
        painter.setFont(font);

        const int axisWidth = std::max({metrics.horizontalAdvance(data.bottomTick),
                                        metrics.horizontalAdvance(data.topTick),
                                        metrics.horizontalAdvance(data.middleTick)});
        const QRectF plot(axisWidth + 8, metrics.height() / 2.0 + 2, width() - axisWidth - 8 - 4,
                          height() - metrics.height() * 1.5 - 8);
        if (plot.width() <= 0 || plot.height() <= 0) return;

        const std::array<QString, 3> ticks{data.topTick, data.middleTick, data.bottomTick};
        for (int i = 0; i < 3; ++i) {
            const qreal y = plot.top() + i * plot.height() / 2;
            painter.setPen(QPen(chart_->grid_, 1));
            painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
            painter.setPen(chart_->muted_);
            painter.drawText(QRectF(0, y - metrics.height() / 2.0, axisWidth, metrics.height()),
                             Qt::AlignRight | Qt::AlignVCenter, ticks.at(i));
        }
        painter.setPen(chart_->muted_);
        const int labelWidth = int(plot.width() / 2);
        painter.drawText(QRectF(plot.left(), plot.bottom() + 5, labelWidth, metrics.height()),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         metrics.elidedText(data.firstLabel, Qt::ElideRight, labelWidth));
        painter.drawText(QRectF(plot.right() - labelWidth, plot.bottom() + 5, labelWidth, metrics.height()),
                         Qt::AlignRight | Qt::AlignVCenter,
                         metrics.elidedText(data.lastLabel, Qt::ElideLeft, labelWidth));

        if (data.top <= 0) return;
        painter.setRenderHint(QPainter::Antialiasing);
        // Day 1 at the left edge, the last of `days` at the right.
        const auto point = [&](int day, double value, int days) {
            const qreal x = days > 1 ? plot.left() + (day - 1) * plot.width() / (days - 1)
                                     : plot.center().x();
            return QPointF(x, plot.bottom() - std::clamp(value / data.top, 0.0, 1.0) * plot.height());
        };
        // `days` is the month the values belong to: the comparison month can be longer than this one.
        const auto line = [&](const QVector<double> &values, int days, const QPen &pen) {
            painter.setPen(pen);
            QPainterPath path;
            for (int i = 0; i < values.size(); ++i) {
                const QPointF p = point(i + 1, values.at(i), days);
                if (i == 0)
                    path.moveTo(p);
                else
                    path.lineTo(p);
            }
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(path);
        };

        line(data.comparison, int(data.comparison.size()), QPen(chart_->comparison_, 1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (data.reference > 0 || data.referenceStart > 0) {
            painter.setPen(referencePen(chart_->muted_));
            painter.drawLine(point(1, data.referenceStart, data.dayCount),
                             point(data.dayCount, data.reference, data.dayCount));
        }
        line(data.values, data.dayCount, QPen(chart_->line_, kLineWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        // A dot on the latest value, so a single day still shows.
        if (!data.values.isEmpty()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(chart_->line_);
            painter.drawEllipse(point(int(data.values.size()), data.values.last(), data.dayCount), 3.5, 3.5);
        }
    }

private:
    LineChart *chart_;
};

LineChart::LineChart(QWidget *parent)
    : QWidget(parent),
      line_(palette().color(QPalette::Highlight)),
      comparison_(palette().color(QPalette::Mid)),
      grid_(palette().color(QPalette::Mid)),
      muted_(palette().color(QPalette::PlaceholderText)) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    plot_ = new LinePlot(this);
    layout->addWidget(plot_, 1);
    key_ = new QWidget(this);
    key_->setObjectName(QStringLiteral("lineChartKey"));
    auto *rows = new QVBoxLayout(key_);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(kKeyRowSpacing);
    key_->hide();
    layout->addWidget(key_);
}

void LineChart::setData(const LineChartData &data) {
    data_ = data;
    rebuildKey();
    updateDescription();
    plot_->update();
}

void LineChart::setColors(const QColor &line, const QColor &comparison, const QColor &grid,
                          const QColor &muted) {
    line_ = line;
    comparison_ = comparison;
    grid_ = grid;
    muted_ = muted;
    rebuildKey();
    plot_->update();
}

// One entry per series that has a name: a line sample and the name in the text color.
void LineChart::rebuildKey() {
    auto *rows = static_cast<QVBoxLayout *>(key_->layout());
    while (QLayoutItem *item = rows->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const auto addEntry = [&](const QString &name, const QString &style, const QColor &color) {
        if (name.isEmpty()) return;
        auto *row = new QWidget(key_);
        auto *line = new QHBoxLayout(row);
        line->setContentsMargins(0, 0, 0, 0);
        line->setSpacing(8);
        line->addWidget(new LineSample(style, color, row));
        line->addWidget(new ElidedLabel(name, row), 1);
        rows->addWidget(row);
    };
    addEntry(data_.valuesName, QStringLiteral("solid"), line_);
    addEntry(data_.comparisonName, QStringLiteral("thin"), comparison_);
    addEntry(data_.referenceName, QStringLiteral("dashed"), muted_);
    key_->setVisible(rows->count() > 0);
}

// The last value of each named series, for a screen reader that cannot see the plot.
void LineChart::updateDescription() {
    QStringList parts;
    if (!data_.valuesName.isEmpty() && !data_.values.isEmpty())
        parts.append(lastValueText(data_.valuesName, data_.values));
    if (!data_.comparisonName.isEmpty() && !data_.comparison.isEmpty())
        parts.append(lastValueText(data_.comparisonName, data_.comparison));
    if (!data_.referenceName.isEmpty()) parts.append(data_.referenceName);
    if (!data_.firstLabel.isEmpty() || !data_.lastLabel.isEmpty())
        parts.append(QStringLiteral("%1 to %2").arg(data_.firstLabel, data_.lastLabel));
    setAccessibleDescription(parts.join(QStringLiteral(". ")));
}

ChartKey::ChartKey(QWidget *parent) : QWidget(parent) {
    auto *rows = new QVBoxLayout(this);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(kKeyRowSpacing * 2);
}

void ChartKey::setItems(const QVector<ChartKeyItem> &items) {
    auto *rows = static_cast<QVBoxLayout *>(layout());
    while (QLayoutItem *item = rows->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (const ChartKeyItem &item : items) {
        auto *row = new QWidget(this);
        row->setObjectName(QStringLiteral("chartKeyRow"));
        row->setAccessibleName(QStringLiteral("%1, %2").arg(item.name, item.amount));
        auto *line = new QHBoxLayout(row);
        line->setContentsMargins(0, 0, 0, 0);
        line->setSpacing(8);
        line->addWidget(new KeySwatch(item.color, row));

        auto *icon = new QLabel(row);
        icon->setObjectName(QStringLiteral("chartKeyIcon"));
        icon->setFixedSize(kIconSize, kIconSize);
        icon->setPixmap(item.icon.pixmap(QSize(kIconSize, kIconSize), devicePixelRatioF()));
        line->addWidget(icon);

        auto *name = new ElidedLabel(item.name, row);
        name->setObjectName(QStringLiteral("chartKeyName"));
        line->addWidget(name, 1);

        auto *amount = new QLabel(item.amount, row);
        amount->setObjectName(QStringLiteral("chartKeyAmount"));
        amount->setTextFormat(Qt::PlainText);
        amount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        line->addWidget(amount);
        rows->addWidget(row);
    }
    count_ = int(items.size());
}
