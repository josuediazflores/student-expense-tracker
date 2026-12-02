// One card that holds several graphs, one at a time. Swipe left or right (drag, or a
// sideways trackpad swipe), or use the ‹ › buttons, to move between them. Dots under the
// graph show where you are. The star in the corner marks one graph as the default: the one
// that shows first. Only one graph can be the default.
#pragma once

#include <QColor>
#include <QString>
#include <QVector>
#include <QWidget>

class QLabel;
class QPropertyAnimation;
class QToolButton;
class QHBoxLayout;

class ChartCarousel : public QWidget {
    Q_OBJECT
public:
    explicit ChartCarousel(QWidget *parent = nullptr);

    // Adds a graph at the end and returns its index. The id names it for the default
    // setting, so it must stay the same between launches, for example "category-ring".
    // The carousel takes ownership of chart.
    int addChart(const QString &id, const QString &title, QWidget *chart);
    int count() const { return int(pages_.size()); }
    int currentIndex() const { return current_; }
    QString currentId() const;
    QWidget *chart(int index) const;

    // Moves to a graph. Out-of-range indexes are ignored.
    void setCurrentIndex(int index);
    void next() { setCurrentIndex(current_ + 1); }
    void previous() { setCurrentIndex(current_ - 1); }

    // The default graph's id, or empty for none (then the first graph shows first).
    QString defaultId() const { return defaultId_; }
    // Sets the default without saying so through defaultChanged: for restoring a saved one.
    void setDefaultId(const QString &id);
    // Jumps straight to the default graph, without the slide. Call it when the page opens.
    void showDefault();

    // Sliding between graphs; off when the student turned animations off.
    void setAnimated(bool animated) { animated_ = animated; }
    void setColors(const QColor &accent, const QColor &inactive, const QColor &muted);

    // How far a drag must go, as a share of the width, to move to the next graph.
    static constexpr double swipeThreshold = 0.25;

signals:
    void currentChanged(int index);
    // The student starred a graph (id) or un-starred the default (empty id). Save it.
    void defaultChanged(const QString &id);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    struct Page {
        QString id;
        QString title;
        QWidget *chart;
    };
    void toggleDefault();
    void layoutStrip();
    void moveStripTo(int index, bool animate);
    void updateChrome();
    void watch(QObject *object);
    // A sideways swipe of dx: true when a scrollable graph should take it instead.
    bool childScrollsSideways(QObject *target, int dx) const;
    bool handleWheel(QObject *target, QWheelEvent *event);

    QVector<Page> pages_;
    int current_ = -1;
    QString defaultId_;
    bool animated_ = true;
    QColor accent_;
    QColor inactive_;
    QColor muted_;

    QLabel *title_;
    QToolButton *star_;
    QWidget *viewport_;
    QWidget *strip_;
    QToolButton *previous_;
    QToolButton *next_;
    QWidget *dotsRow_;
    QHBoxLayout *dots_;
    QPropertyAnimation *slide_;

    // Mouse drag state.
    bool pressed_ = false;
    bool dragging_ = false;
    QPoint pressPos_;
    int dragStartX_ = 0;
    // Sideways trackpad swipes add up until they pass a step.
    int wheelTotal_ = 0;
    qint64 lastWheelSwitch_ = 0;
};
