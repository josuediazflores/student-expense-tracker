// One card that holds several graphs, one at a time. Swipe left or right (drag, or a
// sideways trackpad swipe), or use the ‹ › buttons, to move between them. Dots under the
// graph show where you are. The star in the corner marks one graph as the default: the one
// that shows first. Only one graph can be the default. The ▾ button beside it opens a menu
// of every graph's title, to jump straight to one.
#pragma once

#include <QColor>
#include <QString>
#include <QVector>
#include <QWidget>

class QActionGroup;
class QLabel;
class QMenu;
class QMouseEvent;
class QVariantAnimation;
class QToolButton;
class QHBoxLayout;
class QScrollBar;

class ChartCarousel : public QWidget {
    Q_OBJECT
public:
    explicit ChartCarousel(QWidget *parent = nullptr);

    // Adds a graph at the end and returns its index. The id names it for the default
    // setting, so it must stay the same between launches, for example "category-ring".
    // The carousel takes ownership of chart.
    int addChart(const QString &id, const QString &title, QWidget *chart);
    // Takes a graph out, if there is one with this id. The default stays saved, so the graph
    // shows first again if it comes back.
    void removeChart(const QString &id);
    bool hasChart(const QString &id) const;
    int count() const { return int(pages_.size()); }
    int currentIndex() const { return current_; }
    QString currentId() const;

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

    // How far a drag must go, as a share of the width, to move to the next graph. A flick
    // counts where it would have coasted to, so a fast short one also moves.
    static constexpr double swipeThreshold = 0.25;
    // The slide's spring: critically damped (no overshoot), settling in about this long.
    static constexpr double springResponse = 0.35;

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
    // One menu action per graph, in order, to match pages_.
    void rebuildPicker();
    // Whether moves between graphs slide (animations on and the card on screen) or jump.
    bool slides() const { return animated_ && isVisible(); }
    // The drag on a graph: press, move, release. Move and release return true when they
    // used the event, so the graph under the finger doesn't also see it.
    void onPress(QMouseEvent *mouse);
    bool onMove(QObject *watched, QMouseEvent *mouse);
    bool onRelease(QObject *watched, QMouseEvent *mouse);
    // Makes index current and slides there, starting at velocity.
    void changeTo(int index, double velocity);
    void layoutStrip();
    // Sizes the card to its tallest graph.
    void fitHeight();
    // Slides to a graph on a spring that starts at velocity (pixels per second), so a
    // flick carries on at the finger's speed.
    void moveStripTo(int index, bool animate, double velocity = 0);
    // The strip's speed right now, in pixels per second, while it slides; 0 at rest.
    double stripVelocity() const;
    void trackDrag(int x, quint64 time);
    double releaseVelocity() const;
    void updateChrome();
    void watch(QObject *object);
    // A sideways move of dx over target: the scroll bar of a graph that can still scroll that
    // way (it takes the move before the card does), or null.
    QScrollBar *sidewaysScroller(QObject *target, int dx) const;
    void elideTitle();
    bool handleWheel(QObject *target, QWheelEvent *event);

    QVector<Page> pages_;
    int current_ = -1;
    QString defaultId_;
    bool animated_ = true;
    QColor accent_;
    QColor inactive_;
    QColor muted_;

    QLabel *title_;
    QToolButton *picker_;
    QMenu *pickerMenu_;
    QActionGroup *pickerChoices_;
    QToolButton *star_;
    QWidget *viewport_;
    QWidget *strip_;
    QToolButton *previous_;
    QToolButton *next_;
    QWidget *dotsRow_;
    QHBoxLayout *dots_;
    QVariantAnimation *slide_;
    // The running spring: where it started relative to its target, its starting speed.
    double springFrom_ = 0;
    double springVelocity_ = 0;
    int springTarget_ = 0;

    // Mouse drag state.
    bool pressed_ = false;
    bool dragging_ = false;
    bool caught_ = false;
    QPoint pressPos_;
    int dragStartX_ = 0;
    // Recent pointer positions and event times (ms), for the speed at release.
    struct Sample {
        int x;
        quint64 time;
    };
    QVector<Sample> samples_;
    // Sideways trackpad swipes add up until they pass a step.
    int wheelTotal_ = 0;
    quint64 lastWheelTime_ = 0;
    // After a swipe turns the page, the rest of that gesture (its momentum) is used up.
    bool wheelSpent_ = false;
    // A drag that scrolls a graph's own bars instead of turning the page.
    QScrollBar *dragScroll_ = nullptr;
    int dragScrollStart_ = 0;
};
