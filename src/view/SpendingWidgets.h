// The Spending page's two helper widgets: a category bar list that collapses to six rows
// with a Show all button, and a sideways swipe that moves the period. Both show text the
// controller already formatted and fractions it already scaled, so no money math happens here.
#pragma once

#include <QColor>
#include <QObject>
#include <QPointer>
#include <QPoint>
#include <QString>
#include <QVector>
#include <QWidget>

class QPushButton;
class QVBoxLayout;

struct CategoryBarRow {
    QString label;      // the category name, shown on the left
    QString amount;     // formatted, shown on the right
    QString detail;     // beside the bar, for example "42%" or "+$12.00 more"
    double fraction = 0;  // bar length as a share of the full width, 0 to 1
    QColor color;
};

// Rows stacked top to bottom in the order given (the controller sorts them). Each row names
// its category and amount above a bar, so nothing depends on a legend or on color alone.
class CategoryBars : public QWidget {
    Q_OBJECT
public:
    explicit CategoryBars(QWidget *parent = nullptr);

    void setRows(const QVector<CategoryBarRow> &rows);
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

private:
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

signals:
    void swiped(int moves);

private:
    bool eventFilter(QObject *watched, QEvent *event) override;
    // True when a scroll area between the pressed widget and `area` can still scroll in the
    // drag's direction, so the drag belongs to it.
    bool scrollAreaWantsDrag(const QWidget *from, int dx) const;

    QWidget *area_;
    QPointer<QWidget> pressed_;
    QPoint pressGlobal_;
};
