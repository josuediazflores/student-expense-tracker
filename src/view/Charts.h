// Reusable painted charts for the Spending, Budget, and Home pages: a bar chart with one or
// two bars per group, and a ring chart. They draw text the controller already formatted and
// fractions it already scaled, so no money math happens here.
#pragma once

#include <QColor>
#include <QIcon>
#include <QScrollArea>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QFont;
class QPushButton;

// The eight categorical colors, in a fixed order that stays readable with color blindness.
// Slot i always goes to the same category; a ninth category folds into "Other".
QVector<QColor> chartCategoryColors(bool dark);

// The font chart labels and ticks are set in.
QFont chartFont(const QWidget *widget);

struct BarValue {
    double fraction = 0;  // bar height as a share of the top tick, 0 to 1
    QString amount;       // formatted, for labels, tooltips, and screen readers
};

struct BarGroup {
    QString label;             // under the bars, for example "Mar" or "Nov 5"
    QVector<BarValue> values;  // one per series: 1 or 2
};

struct BarChartData {
    QVector<BarGroup> groups;  // oldest first
    QStringList seriesNames;   // one per value; a legend shows when there are 2
    QString topTick;           // for example "$1,500"
    QString middleTick;        // half of the top tick; the baseline is always "$0"
};

class BarCanvas;
class BarAxis;

// Bars grouped by period. When the groups don't fit, the bars scroll sideways and the
// axis stays put. Clicking a group, or focusing it and pressing Space, selects it.
class BarChart : public QWidget {
    Q_OBJECT
public:
    explicit BarChart(QWidget *parent = nullptr);

    void setData(const BarChartData &data);
    // seriesColors[i] paints series i. Text uses the widget palette.
    void setColors(const QVector<QColor> &seriesColors, const QColor &grid, const QColor &muted);
    // -1 clears the selection. Other groups fade while one is selected.
    void setSelectedGroup(int index);
    int selectedGroup() const { return selected_; }
    int groupCount() const { return int(data_.groups.size()); }
    QPushButton *groupButton(int index) const;
    // The narrowest a group may get before the bars scroll.
    static constexpr int minimumGroupWidth = 44;

signals:
    void groupSelected(int index);

private:
    friend class BarCanvas;
    friend class BarAxis;
    void rebuildButtons();
    void updateLegend();
    void updateCanvasWidth();
    // Sizes the bars when the scroll area's viewport resizes, which happens after this
    // widget's own resize, once the layout has run.
    bool eventFilter(QObject *watched, QEvent *event) override;

    BarChartData data_;
    QVector<QColor> seriesColors_;
    QColor grid_;
    QColor muted_;
    int selected_ = -1;
    QWidget *legend_;
    BarAxis *axis_;
    QScrollArea *scroll_;
    BarCanvas *canvas_;
    QVector<QPushButton *> buttons_;
};

struct RingSlice {
    double value = 0;  // in any unit, as long as every slice and the total share it
    QString label;     // for example "Groceries"
    QString amount;    // formatted, for example "$120.00"
};

// A ring of slices starting at 12 o'clock and going clockwise. With a total larger than
// the slices add up to, the rest shows as an empty track (a budget's "left to spend").
// A tap selects a slice (on release, so swiping across it doesn't); arrow keys move between
// slices; Escape clears the selection.
class RingChart : public QWidget {
    Q_OBJECT
public:
    explicit RingChart(QWidget *parent = nullptr);

    void setWideBand(bool wide) { wideBand_ = wide; update(); }

    // total <= 0 means the slices fill the whole ring.
    void setSlices(const QVector<RingSlice> &slices, double total = 0);
    void setCenter(const QString &label, const QString &amount);
    void setColors(const QVector<QColor> &sliceColors, const QColor &track, const QColor &muted);
    void setSelectedSlice(int index);
    int selectedSlice() const { return selected_; }
    // The slice under a point in widget coordinates, or -1 (outside the ring, the middle,
    // or the empty track). A point in the thin gap between two slices counts as the slice
    // whose span it falls in.
    int sliceAt(const QPointF &point) const;
    // The angles, in degrees clockwise from 12 o'clock, that slice index covers.
    std::pair<double, double> sliceSpan(int index) const;

    QSize sizeHint() const override { return {200, 200}; }
    QSize minimumSizeHint() const override { return {120, 120}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return width; }

signals:
    void sliceSelected(int index);
    void selectionChanged(int index);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QRectF ringBounds() const;
    qreal thickness() const;
    double ringTotal() const;
    void updateDescription();

    bool wideBand_ = false;
    QVector<RingSlice> slices_;
    double total_ = 0;
    QString centerLabel_;
    QString centerAmount_;
    QVector<QColor> colors_;
    QColor track_;
    QColor muted_;
    int selected_ = -1;
    int pressedSlice_ = -1;  // where a tap started, until it is released
};

// A bullet bar: what is spent, as a filled bar on a track as wide as the budget, with a thin
// tick at today's pace. Lengths are read against a mark more accurately than ring angles.
class BulletBar : public QWidget {
public:
    explicit BulletBar(QWidget *parent = nullptr);

    // fraction: spent / budget, clamped to 0..1. pace: the tick's position, clamped to 0..1;
    // a negative pace draws no tick.
    void setValues(double fraction, double pace);
    void setColors(const QColor &fill, const QColor &track, const QColor &tick);
    double fraction() const { return fraction_; }
    double pace() const { return pace_; }
    bool hasTick() const { return pace_ >= 0; }

    QSize sizeHint() const override { return {160, 12}; }
    QSize minimumSizeHint() const override { return {48, 12}; }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    double fraction_ = 0;
    double pace_ = -1;
    QColor fill_;
    QColor track_;
    QColor tick_;
};

struct LineChartData {
    int dayCount = 0;            // days in the period; the plot's width
    QVector<double> values;      // the solid line, from day 1
    QVector<double> comparison;  // a thin grey line from day 1; empty for none
    double reference = 0;        // a dashed straight line ending at this on day dayCount
    double referenceStart = 0;   // ...and starting at this on day 1 (0 rises from the bottom); no line when both are 0
    double top = 0;              // the top gridline's value; lines are drawn as shares of it
    QString topTick, middleTick, firstLabel, lastLabel;
    QString bottomTick = QStringLiteral("$0");  // the baseline's tick; points have no dollar sign
    QString valuesName, comparisonName, referenceName;  // the key; an empty name leaves its entry out
};

class LinePlot;

// A line graph over a period's days, such as spending against the budgeted pace. The key under
// the plot names each line and shows its style (solid, dashed or thin), so no line is told
// apart by color alone. Text is what the controller already formatted.
class LineChart : public QWidget {
public:
    explicit LineChart(QWidget *parent = nullptr);

    void setData(const LineChartData &data);
    const LineChartData &data() const { return data_; }
    // line paints the values and the key's solid sample; comparison the thin line; muted the
    // dashed reference and the axis text.
    void setColors(const QColor &line, const QColor &comparison, const QColor &grid, const QColor &muted);

private:
    friend class LinePlot;
    void rebuildKey();
    void updateDescription();

    LineChartData data_;
    QColor line_;
    QColor comparison_;
    QColor grid_;
    QColor muted_;
    LinePlot *plot_;
    QWidget *key_;
};

struct ChartKeyItem {
    QColor color;
    QIcon icon;
    QString name;
    QString amount;  // formatted
};

// What the colors of a ring mean: one row per item with its swatch, icon, name and amount.
// A long name elides; the amount stays whole.
class ChartKey : public QWidget {
public:
    explicit ChartKey(QWidget *parent = nullptr);

    void setItems(const QVector<ChartKeyItem> &items);
    int count() const { return count_; }

private:
    int count_ = 0;
};
