// The Spending page's two helper widgets: a category bar list that collapses to six rows
// with a Show all button, and a sideways swipe that moves the period. Both show text the
// controller already formatted and fractions it already scaled, so no money math happens here.
#pragma once

#include <QColor>
#include <QLabel>
#include <QObject>
#include <QPointer>
#include <QPoint>
#include <QString>
#include <QVector>
#include <QWidget>

class QPushButton;
class QScrollArea;
class QWheelEvent;
class QVBoxLayout;

struct CategoryBarRow {
    QString label;      // the category name, shown on the left
    QString amount;     // formatted, shown on the right
    QString detail;     // beside the category, for example "42%" or "+$12.00 more"
    double fraction = 0;  // bar length as a share of the full width, 0 to 1
    QColor color;
    bool activatable = true;  // a tap or Enter on the row sends rowActivated
};

// A name that elides instead of pushing its neighbors off a narrow screen.
class ElidedLabel : public QLabel {
public:
    explicit ElidedLabel(const QString &text, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *) override;
};

// Rows stacked top to bottom in the order given (the controller sorts them). Each row names
// its category and amount above a bar, so nothing depends on a legend or on color alone.
class CategoryBars : public QWidget {
    Q_OBJECT
public:
    explicit CategoryBars(QWidget *parent = nullptr);

    void setRows(const QVector<CategoryBarRow> &rows, const QString &purchaseAction = {});
    int rowCount() const { return int(rows_.size()); }
    int visibleRowCount() const;
    bool expanded() const { return expanded_; }
    void setExpanded(bool expanded);
    // Always exists; hidden when every row already fits.
    QPushButton *showAllButton() const { return showAll_; }
    // The row's accessible name is "label, amount, detail".
    QWidget *rowWidget(int index) const { return rows_.value(index); }
    QString rowText(int index) const;

    static constexpr int collapsedRows = 6;

signals:
    // A click, Enter or Space on an activatable row.
    void rowActivated(int index);

private:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void updateRows();

    QVBoxLayout *layout_;
    QVector<QWidget *> rows_;
    QPushButton *showAll_;
    bool expanded_ = false;
};

// Turns a sideways drag anywhere inside `area` into one swiped() signal: -1 for a drag to
// the right (the earlier period), +1 for a drag to the left (the later one). A watcher on
// the whole application is used so buttons and labels inside the area need no wiring, and
// widgets added later are covered too.
class PeriodSwipe : public QObject {
    Q_OBJECT
public:
    explicit PeriodSwipe(QWidget *area);

    // Shorter drags are taps and pass through untouched.
    static constexpr int threshold = 48;
    // A drag counts as sideways when its width is more than this times its height.
    static constexpr int sidewaysRatio = 2;

signals:
    void swiped(int moves);

private:
    bool eventFilter(QObject *watched, QEvent *event) override;
    bool handleWheel(QWidget *target, QWheelEvent *event);
    // The scroll area between `from` and `area` that can still scroll in the direction a
    // drag or wheel of `dx` moves it, or null when the swipe is free to change the period.
    QScrollArea *sidewaysScroller(const QWidget *from, int dx) const;

    QWidget *area_;
    QPointer<QWidget> pressed_;
    QPoint pressGlobal_;
    // The current trackpad gesture: its summed sideways travel, whether it already swiped,
    // and when its last event came.
    int wheelTotal_ = 0;
    bool wheelSpent_ = false;
    quint64 lastWheelTime_ = 0;
};
