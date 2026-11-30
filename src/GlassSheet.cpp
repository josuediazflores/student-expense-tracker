// Author: Huy Tran
#include "GlassSheet.h"

#include "AccessibilityPrefs.h"
#include "GlassMath.h"

#include <QAction>
#include <QBoxLayout>
#include <QEasingCurve>
#include <QEvent>
#include <QEventLoop>
#include <QGraphicsBlurEffect>
#include <QGraphicsOpacityEffect>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVariantAnimation>

#include <cmath>

namespace {

// Brief A1: tint over the blurred window, and the blur at a quarter of the window's size.
constexpr double kLightTint = 0.18;
constexpr double kDarkTint = 0.42;
constexpr double kReducedTransparencyTint = 0.5;
constexpr int kBlurScale = 4;
constexpr qreal kBlurRadius = 7;
// Apple uses saturate(180%). Light mode comes close; dark mode stays near neutral, so a
// saturated accent behind the sheet does not compete with it (design review C1).
constexpr double kLightSaturation = 1.6;
constexpr double kDarkSaturation = 1.1;
// Brief D1, D2, D3 and B8.
constexpr qreal kSheetRadius = 20;
constexpr int kDesktopWidth = 460;
constexpr int kWindowGap = 16;
constexpr int kOpenMs = 200;
constexpr int kCloseMs = 150;
constexpr int kRise = 8;
constexpr int kMargin = 24;
constexpr int kSpacing = 12;

bool isDark(const QWidget *widget) {
    return widget->palette().color(QPalette::Window).lightness() < 128;
}

QImage saturated(QImage image, double amount) {
    image = image.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = line[x];
            const double grey = 0.2126 * qRed(pixel) + 0.7152 * qGreen(pixel) + 0.0722 * qBlue(pixel);
            const auto push = [&](int channel) {
                return qBound(0, int(std::lround(grey + amount * (channel - grey))), 255);
            };
            line[x] = qRgba(push(qRed(pixel)), push(qGreen(pixel)), push(qBlue(pixel)), qAlpha(pixel));
        }
    }
    return image;
}

// Blurs `image` once and renders its `source` part into an image of `size`.
QImage blurred(const QImage &image, qreal radius, const QRectF &source, const QSize &size,
               const QColor &ground) {
    QGraphicsScene scene;
    QGraphicsPixmapItem *item = scene.addPixmap(QPixmap::fromImage(image));
    auto *effect = new QGraphicsBlurEffect;
    effect->setBlurRadius(radius);
    effect->setBlurHints(QGraphicsBlurEffect::QualityHint);
    item->setGraphicsEffect(effect);

    QImage result(size, QImage::Format_ARGB32_Premultiplied);
    result.fill(ground);
    QPainter painter(&result);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    scene.render(&painter, QRectF(QPointF(0, 0), QSizeF(size)), source);
    return result;
}

// `image` with its edge pixels repeated outwards by `pad`, so a blur near the border averages
// real colours instead of the empty space past it (design review A2).
QImage edgeExtended(const QImage &image, int pad) {
    const int w = image.width();
    const int h = image.height();
    QImage out(w + 2 * pad, h + 2 * pad, QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&out);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.drawImage(QRect(pad, pad, w, h), image);
    painter.drawImage(QRect(0, pad, pad, h), image, QRect(0, 0, 1, h));
    painter.drawImage(QRect(pad + w, pad, pad, h), image, QRect(w - 1, 0, 1, h));
    painter.drawImage(QRect(pad, 0, w, pad), image, QRect(0, 0, w, 1));
    painter.drawImage(QRect(pad, pad + h, w, pad), image, QRect(0, h - 1, w, 1));
    painter.fillRect(QRect(0, 0, pad, pad), image.pixelColor(0, 0));
    painter.fillRect(QRect(pad + w, 0, pad, pad), image.pixelColor(w - 1, 0));
    painter.fillRect(QRect(0, pad + h, pad, pad), image.pixelColor(0, h - 1));
    painter.fillRect(QRect(pad + w, pad + h, pad, pad), image.pixelColor(w - 1, h - 1));
    return out;
}

// One blurred snapshot of the window. It is made once per sheet and never animated (brief C2).
QImage frostedSnapshot(QWidget *window, bool blur) {
    QImage shot = window->grab().toImage();
    shot.setDevicePixelRatio(1);
    if (!blur) return shot;

    const QSize small = (window->size() / kBlurScale).expandedTo(QSize(1, 1));
    const QImage image = shot.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const int pad = int(std::ceil(3 * kBlurRadius));
    const QRectF inside(pad, pad, small.width(), small.height());
    const QImage frosted = blurred(edgeExtended(image, pad), kBlurRadius, inside, small, Qt::black);
    return saturated(frosted, isDark(window) ? kDarkSaturation : kLightSaturation);
}

QPainterPath sheetPath(const QRectF &rect, bool bottomSheet) {
    const auto points = GlassMath::continuousRect(
        rect, kSheetRadius, bottomSheet ? GlassMath::TopCorners : GlassMath::AllCorners);
    QPainterPath path;
    path.addPolygon(QPolygonF(points));
    path.closeSubpath();
    return path;
}

// Brief D3: a soft shadow under the sheet in light mode only; dark mode relies on the rim.
constexpr int kShadowBlur = 32;
constexpr int kShadowOffset = 8;
constexpr int kShadowAlpha = 46;  // about 18%

// The shadow is painted by the backdrop rather than with QGraphicsDropShadowEffect, because
// the sheet also fades through an opacity effect and Qt cannot nest the two.
QImage sheetShadow(const QSize &size, bool bottomSheet) {
    const int pad = 2 * kShadowBlur;
    QImage shape(size + QSize(2 * pad, 2 * pad), QImage::Format_ARGB32_Premultiplied);
    shape.fill(Qt::transparent);
    QPainter painter(&shape);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillPath(sheetPath(QRectF(pad, pad, size.width(), size.height()), bottomSheet),
                     QColor(0, 0, 0, kShadowAlpha));
    painter.end();
    return blurred(shape, kShadowBlur, QRectF(QPointF(0, 0), QSizeF(shape.size())), shape.size(),
                   Qt::transparent);
}

}  // namespace

namespace GlassSheetDetail {

// Covers the whole window with the frosted snapshot and the tint. A click on it cancels.
class Backdrop : public QWidget {
public:
    Backdrop(QWidget *window, GlassSheet *sheet) : QWidget(window), sheet_(sheet) {
        setObjectName(QStringLiteral("glassBackdrop"));
        setFocusPolicy(Qt::NoFocus);
        window->installEventFilter(this);
    }

    void capture(bool reduceTransparency) {
        reduceTransparency_ = reduceTransparency;
        snapshot_ = frostedSnapshot(parentWidget(), !reduceTransparency);
        setGeometry(parentWidget()->rect());
        rescale();
    }

    // Where the sheet sits, so its shadow can be drawn under it. The shadow is rebuilt only on
    // a new size, and only the area the sheet and its shadow cover is repainted.
    void setSheetGeometry(const QRect &geometry, bool bottomSheet) {
        const bool resized = geometry.size() != sheetGeometry_.size() || shadow_.isNull();
        if (resized) shadow_ = sheetShadow(geometry.size(), bottomSheet);
        const int pad = 2 * kShadowBlur + kShadowOffset;
        const QRect old = sheetGeometry_.adjusted(-pad, -pad, pad, pad);
        sheetGeometry_ = geometry;
        bottomSheet_ = bottomSheet;
        update(old.united(geometry.adjusted(-pad, -pad, pad, pad)));
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.drawPixmap(0, 0, frosted_);
        const double tint = reduceTransparency_ ? kReducedTransparencyTint
                                                : (isDark(this) ? kDarkTint : kLightTint);
        painter.fillRect(rect(), QColor(0, 0, 0, int(std::lround(255 * tint))));

        if (isDark(this) || shadow_.isNull()) return;
        // Only outside the sheet, so the translucent sheet keeps the colour its contrast was
        // measured with (brief A2).
        QPainterPath outside;
        outside.addRect(rect());
        outside = outside.subtracted(sheetPath(QRectF(sheetGeometry_), bottomSheet_));
        painter.setClipPath(outside);
        const int pad = 2 * kShadowBlur;
        painter.drawImage(sheetGeometry_.topLeft() + QPoint(-pad, kShadowOffset - pad), shadow_);
    }

    void mousePressEvent(QMouseEvent *event) override {
        event->accept();
        sheet_->reject();
    }

    bool eventFilter(QObject *watched, QEvent *event) override {
        if (watched == parentWidget() && event->type() == QEvent::Resize) {
            setGeometry(parentWidget()->rect());
            rescale();
            sheet_->place();
        } else if (watched != parentWidget() && event->type() == QEvent::LayoutRequest) {
            // The scroll area keeps its content's layout requests to itself, so the sheet
            // watches the content directly to grow when an error or a bill row appears.
            sheet_->place();
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    // Scales the small blurred snapshot to the window once, so frames only copy pixels.
    void rescale() {
        if (snapshot_.isNull()) return;
        const qreal ratio = devicePixelRatioF();
        frosted_ = QPixmap::fromImage(snapshot_.scaled(size() * ratio, Qt::IgnoreAspectRatio,
                                                       Qt::SmoothTransformation));
        frosted_.setDevicePixelRatio(ratio);
        update();
    }

    GlassSheet *sheet_;
    QImage snapshot_;
    QPixmap frosted_;
    QImage shadow_;
    QRect sheetGeometry_;
    bool bottomSheet_ = false;
    bool reduceTransparency_ = false;
};

// The frosted panel: an 88% fill on a continuous-corner path, with a hairline rim.
class Panel : public QWidget {
public:
    Panel(QWidget *parent, GlassSheet *sheet, bool bottomSheet)
        : QWidget(parent), sheet_(sheet), bottomSheet_(bottomSheet) {
        setObjectName(QStringLiteral("glassSheet"));
        setAttribute(Qt::WA_TranslucentBackground);
    }

    void setOpaque(bool opaque) { opaque_ = opaque; }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF outline = QRectF(rect()).adjusted(0.5, 0.5, -0.5, bottomSheet_ ? 0.5 : -0.5);
        const QPainterPath path = sheetPath(outline, bottomSheet_);

        const bool dark = isDark(this);
        const double alpha = opaque_ ? 1.0 : GlassMath::kMinTextSurfaceAlpha;
        const QColor fill = dark ? QColor(42, 42, 44) : QColor(250, 250, 252);
        painter.fillPath(path, QColor(fill.red(), fill.green(), fill.blue(), int(std::lround(255 * alpha))));
        painter.setPen(QPen(dark ? QColor(255, 255, 255, 26) : QColor(0, 0, 0, 20), 1));
        painter.drawPath(path);
    }

    // Clicks inside the panel must not reach the backdrop, which would cancel.
    void mousePressEvent(QMouseEvent *event) override { event->accept(); }

    void keyPressEvent(QKeyEvent *event) override {
        switch (event->key()) {
        case Qt::Key_Escape:
            sheet_->reject();
            return;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            sheet_->clickDefault();
            return;
        default:
            QWidget::keyPressEvent(event);
        }
    }

    bool event(QEvent *event) override {
        // Content can grow while open, for example when a bill row is added.
        if (event->type() == QEvent::LayoutRequest) {
            const bool handled = QWidget::event(event);
            sheet_->place();
            return handled;
        }
        return QWidget::event(event);
    }

private:
    GlassSheet *sheet_;
    bool bottomSheet_;
    bool opaque_ = false;
};

}  // namespace GlassSheetDetail

using GlassSheetDetail::Backdrop;
using GlassSheetDetail::Panel;

GlassSheet::GlassSheet(QWidget *window, const QString &title, bool bottomSheet)
    : window_(window), bottomSheet_(bottomSheet) {
    backdrop_ = new Backdrop(window, this);
    backdrop_->hide();
    panel_ = new Panel(backdrop_, this, bottomSheet);
    panel_->setAccessibleName(title);

    auto *layout = new QVBoxLayout(panel_);
    layout->setContentsMargins(kMargin, kMargin, kMargin, kMargin);
    layout->setSpacing(kSpacing);
    auto *heading = new QLabel(title);
    QFont headingFont = heading->font();
    headingFont.setPointSize(15);
    headingFont.setWeight(QFont::DemiBold);
    heading->setFont(headingFont);
    heading->setWordWrap(true);
    layout->addWidget(heading);
    text_ = new QLabel;
    text_->setWordWrap(true);
    text_->hide();
    layout->addWidget(text_);
    // Long content (many bills) scrolls inside the sheet; the buttons stay put (review B2).
    scroll_ = new QScrollArea;
    scroll_->setObjectName(QStringLiteral("glassSheetScroll"));
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->viewport()->setAutoFillBackground(false);
    auto *contentWidget = new QWidget;
    contentWidget->setObjectName(QStringLiteral("glassSheetContent"));
    contentWidget->setAutoFillBackground(false);
    content_ = new QVBoxLayout(contentWidget);
    content_->setContentsMargins(0, 0, 0, 0);
    content_->setSpacing(kSpacing);
    scroll_->setWidget(contentWidget);
    contentWidget->installEventFilter(backdrop_);
    scroll_->hide();
    layout->addWidget(scroll_);
    // Desktop: a row ending in the default button. Bottom sheet: full-width buttons stacked
    // with the default on top and Cancel at the bottom, as on a phone.
    buttons_ = new QBoxLayout(bottomSheet ? QBoxLayout::BottomToTop : QBoxLayout::LeftToRight);
    buttons_->setSpacing(bottomSheet ? 8 : kSpacing);
    if (!bottomSheet) buttons_->addStretch(1);
    layout->addSpacing(4);
    layout->addLayout(buttons_);
}

GlassSheet::~GlassSheet() {
    if (loop_) loop_->quit();
    if (window_) window_->removeEventFilter(backdrop_);
    delete backdrop_;
}

QWidget *GlassSheet::panel() const { return panel_; }

void GlassSheet::setText(const QString &text) {
    text_->setText(text);
    text_->setAccessibleDescription(text);
    panel_->setAccessibleDescription(text);
    text_->setVisible(!text.isEmpty());
}

QPushButton *GlassSheet::addButton(const QString &text, ButtonRole role, bool closes) {
    auto *button = new QPushButton(text, panel_);
    button->setFixedHeight(bottomSheet_ ? 44 : 32);
    button->setProperty("primary", role == Primary);
    button->setProperty("destructive", role == Destructive);
    button->setAutoDefault(false);
    if (bottomSheet_) button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    buttons_->addWidget(button);
    buttonList_.append(button);
    if (closes) {
        QObject::connect(button, &QPushButton::clicked, panel_, [this, button] {
            clicked_ = button;
            finish(button == escape_ ? Rejected : Accepted);
        });
    }
    return button;
}

void GlassSheet::reject() {
    if (closing_ || rejecting_) return;
    // Cancelling is the same as clicking the escape button, so callers see one result.
    if (escape_ && escape_->isEnabled()) {
        rejecting_ = true;
        escape_->click();
        rejecting_ = false;
        if (closing_) return;
    }
    finish(Rejected);
}

void GlassSheet::clickDefault() {
    if (default_ && default_->isEnabled()) default_->click();
}

int GlassSheet::sheetHeight(int width) const {
    QLayout *layout = panel_->layout();
    return layout->hasHeightForWidth() ? layout->heightForWidth(width) : layout->sizeHint().height();
}

void GlassSheet::place() {
    if (!window_) return;
    const QRect area = backdrop_->rect();
    const int width = bottomSheet_
        ? area.width()
        : qMin(qMax(kDesktopWidth, panel_->layout()->minimumSize().width()),
               area.width() - 2 * kWindowGap);
    const int maxHeight = area.height() - (bottomSheet_ ? kWindowGap : 2 * kWindowGap);

    // The content area is as tall as its content, unless that would push the sheet past the
    // window; then it shrinks and scrolls.
    const bool hasContent = content_->count() > 0;
    scroll_->setVisible(hasContent);
    if (hasContent) {
        const int inner = width - 2 * kMargin;
        const int wanted = content_->hasHeightForWidth() ? content_->totalHeightForWidth(inner)
                                                         : content_->totalSizeHint().height();
        // Everything but the content area, measured with the content area as it is now.
        // The layout gives the scroll area its size hint, held between its min and max.
        const int current =
            qBound(scroll_->minimumHeight(), scroll_->sizeHint().height(), scroll_->maximumHeight());
        const int chrome = sheetHeight(width) - current;
        const int target = qMax(kMargin * 3, qMin(wanted, maxHeight - chrome));
        // Set only on a change: each set requests a layout, which calls place() again.
        if (scroll_->minimumHeight() != target || scroll_->maximumHeight() != target)
            scroll_->setFixedHeight(target);
    }
    const QSize size(width, qMin(sheetHeight(width), maxHeight));
    rest_ = QPoint((area.width() - size.width()) / 2,
                   bottomSheet_ ? area.height() - size.height()
                                : (area.height() - size.height()) / 2);
    panel_->resize(size);
    setProgress(progress_);
}

void GlassSheet::setProgress(double progress) {
    progress_ = progress;
    if (auto *fade = qobject_cast<QGraphicsOpacityEffect *>(backdrop_->graphicsEffect()))
        fade->setOpacity(progress);
    // Reduce Motion keeps the fade but drops the rise (review B1).
    const int rise = reduceMotion_ ? 0 : int(std::lround((1.0 - progress) * kRise));
    panel_->move(rest_ + QPoint(0, rise));
    backdrop_->setSheetGeometry(panel_->geometry(), bottomSheet_);
}

void GlassSheet::setBehindEnabled(bool enabled) {
    if (!enabled) {
        // Everything behind the sheet, so Tab and the menu shortcuts stay with the sheet.
        for (QWidget *child : window_->findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) {
            if (child == backdrop_ || !child->isEnabled()) continue;
            disabled_.append(child);
            child->setEnabled(false);
        }
        for (QAction *action : window_->findChildren<QAction *>()) {
            if (!action->isEnabled()) continue;
            disabledActions_.append(action);
            action->setEnabled(false);
        }
        return;
    }
    for (const QPointer<QWidget> &child : disabled_)
        if (child) child->setEnabled(true);
    for (const QPointer<QObject> &action : disabledActions_)
        if (auto *a = qobject_cast<QAction *>(action.data())) a->setEnabled(true);
    disabled_.clear();
    disabledActions_.clear();
}

QAbstractButton *GlassSheet::exec() {
    if (!window_) return nullptr;
    reduceMotion_ = AccessibilityPrefs::reduceMotion();
    const bool reduceTransparency = AccessibilityPrefs::reduceTransparency();
    panel_->setOpaque(reduceTransparency);
    previousFocus_ = window_->focusWidget();

    // Snapshot first, before anything behind the sheet looks disabled.
    backdrop_->capture(reduceTransparency);
    setBehindEnabled(false);

    progress_ = 0.0;
    backdrop_->setGraphicsEffect(new QGraphicsOpacityEffect);
    backdrop_->show();
    backdrop_->raise();
    place();
    if (initialFocus_) initialFocus_->setFocus();
    else if (default_) default_->setFocus();
    else panel_->setFocus();

    QEasingCurve curve(QEasingCurve::BezierSpline);
    curve.addCubicBezierSegment(QPointF(0.23, 1), QPointF(0.32, 1), QPointF(1, 1));
    animation_ = new QVariantAnimation(panel_);
    animation_->setEasingCurve(curve);
    QObject::connect(animation_, &QVariantAnimation::valueChanged, panel_,
                     [this](const QVariant &value) { setProgress(value.toDouble()); });
    QObject::connect(animation_, &QVariantAnimation::finished, panel_, [this] {
        if (closing_) {
            if (loop_) loop_->quit();
        } else {
            // Fully open: drop the fade so typing does not redraw the whole sheet offscreen.
            backdrop_->setGraphicsEffect(nullptr);
        }
    });
    animation_->setStartValue(0.0);
    animation_->setEndValue(1.0);
    animation_->setDuration(kOpenMs);
    animation_->start();

    QEventLoop loop;
    loop_ = &loop;
    loop.exec();
    loop_ = nullptr;

    backdrop_->hide();
    setBehindEnabled(true);
    if (previousFocus_) previousFocus_->setFocus();
    return clicked_;
}

void GlassSheet::finish(Result result) {
    if (closing_) return;
    closing_ = true;
    result_ = result;
    if (!loop_) return;
    // Reverse from wherever the sheet is, so closing mid-open never jumps (brief A8).
    const double from = progress_;
    if (!backdrop_->graphicsEffect()) {
        auto *fade = new QGraphicsOpacityEffect;
        fade->setOpacity(from);
        backdrop_->setGraphicsEffect(fade);
    }
    {
        // Re-arming a stopped animation recomputes its value at the old time; blocked, so the
        // sheet does not flash to the end value before the close starts.
        const QSignalBlocker quiet(animation_);
        animation_->stop();
        animation_->setStartValue(from);
        animation_->setEndValue(0.0);
        animation_->setDuration(qMax(1, int(std::lround(kCloseMs * from))));
    }
    animation_->start();
}
