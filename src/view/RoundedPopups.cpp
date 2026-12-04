#include "RoundedPopups.h"

#include "ThemeTokens.h"

#include <QApplication>
#include <QCalendarWidget>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QLayout>
#include <QMenu>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTableView>
#include <QTextCharFormat>
#include <QToolButton>

namespace {
constexpr int kDayCellWidth = 40;
constexpr int kDayCellHeight = 34;
constexpr int kCalendarInset = 6;         // keeps the square bar and table inside the corners
constexpr int kCalendarBottomInset = 8;
constexpr int kNavigationBarHeight = 44;  // month, year and arrows

// Rounds a pop-up window before it is first shown: once the native window exists, new
// window flags would make Qt rebuild it in the middle of opening.
void round(QWidget *window) {
    if (!window || !window->isWindow() || RoundedPopups::isRounded(window)) return;
    window->setWindowFlag(Qt::FramelessWindowHint);
    window->setAttribute(Qt::WA_TranslucentBackground);
}

// Qt places a calendar or menu under its field or button by the screen's edges, so in the
// phone-wide window it can hang past the window's right side. Keep it inside, 8 px from the edges.
void keepInsideWindow(QWidget *popup) {
    if (!popup->parentWidget()) return;
    // A calendar's month menu or a submenu belongs to another pop-up; use the app window.
    const QWidget *window = popup->parentWidget()->window();
    while (window->windowType() == Qt::Popup && window->parentWidget())
        window = window->parentWidget()->window();
    const QRect bounds(window->mapToGlobal(QPoint(0, 0)), window->size());
    constexpr int edge = 8;
    const int x = qMax(bounds.left() + edge, qMin(popup->x(), bounds.right() + 1 - edge - popup->width()));
    if (x != popup->x()) popup->move(x, popup->y());
}

// Watches every widget as it is polished, which happens just before it is first shown. A
// combo box, date field or menu button is polished before its pop-up exists or opens, so its
// pop-up is rounded then; a menu without a button is rounded as it polishes itself.
class PopupRounder final : public QObject {
public:
    explicit PopupRounder(QObject *parent) : QObject(parent) {
        setObjectName(QStringLiteral("roundedPopups"));
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::Show &&
            (watched->inherits("QCalendarPopup") || watched->inherits("QMenu")))
            keepInsideWindow(static_cast<QWidget *>(watched));
        if (event->type() != QEvent::Polish || !watched->isWidgetType())
            return QObject::eventFilter(watched, event);
        auto *widget = static_cast<QWidget *>(watched);
        if (auto *combo = qobject_cast<QComboBox *>(widget)) {
            round(combo->view()->window());
        } else if (auto *edit = qobject_cast<QDateTimeEdit *>(widget)) {
            if (edit->calendarPopup())
                if (QCalendarWidget *calendar = edit->calendarWidget()) round(calendar->window());
        } else if (auto *button = qobject_cast<QToolButton *>(widget)) {
            if (button->menu()) round(button->menu());
        } else if (!widget->testAttribute(Qt::WA_WState_Created) &&
                   (qobject_cast<QMenu *>(widget) || widget->inherits("QComboBoxPrivateContainer") ||
                    widget->inherits("QCalendarPopup") || widget->inherits("QTipLabel"))) {
            round(widget);
        }
        return QObject::eventFilter(watched, event);
    }
};

// Paints the calendar's days: the selected day in an accent circle, today's number in the
// accent, days of the next and last month muted. No square cell backgrounds.
class RoundedDayDelegate final : public QStyledItemDelegate {
public:
    RoundedDayDelegate(QCalendarWidget *calendar, QObject *parent)
        : QStyledItemDelegate(parent), calendar_(calendar) {
        setObjectName(QStringLiteral("roundedDayDelegate"));
    }

    void setDark(bool dark) { dark_ = dark; }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override {
        const QDate date = dateAt(index);
        QFont font = option.font;
        QColor ink = Theme::textColor(dark_);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        if (!date.isValid()) {
            // The row of day names.
            ink = Theme::mutedColor(dark_);
            font.setPointSizeF(font.pointSizeF() * 0.85);
            font.setWeight(QFont::DemiBold);
        } else if (date == calendar_->selectedDate()) {
            const QColor accent = Theme::accentColor(QApplication::palette());
            const qreal diameter = qMin<qreal>(34, qMin(option.rect.width(), option.rect.height()) - 2);
            QRectF circle(0, 0, diameter, diameter);
            circle.moveCenter(QRectF(option.rect).center());
            painter->setPen(Qt::NoPen);
            painter->setBrush(accent);
            painter->drawEllipse(circle);
            ink = QColor(Theme::textOnAccent(accent));
            font.setWeight(QFont::DemiBold);
        } else if (date == QDate::currentDate()) {
            ink = Theme::accentColor(QApplication::palette());
            font.setWeight(QFont::DemiBold);
        } else if (date.month() != calendar_->monthShown() || date < calendar_->minimumDate() ||
                   date > calendar_->maximumDate()) {
            ink = Theme::mutedColor(dark_);
        }
        painter->setFont(font);
        painter->setPen(ink);
        painter->drawText(option.rect, Qt::AlignCenter, index.data(Qt::DisplayRole).toString());
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return {kDayCellWidth, kDayCellHeight};
    }

private:
    // The model knows each cell's date but does not share it, so this mirrors its layout:
    // the first row shows the days before the 1st, and a whole week of them when the month
    // starts on the first day of the week.
    QDate dateAt(const QModelIndex &index) const {
        const int headerRows =
            calendar_->horizontalHeaderFormat() == QCalendarWidget::NoHorizontalHeader ? 0 : 1;
        const int weekColumns =
            calendar_->verticalHeaderFormat() == QCalendarWidget::NoVerticalHeader ? 0 : 1;
        const int row = index.row() - headerRows;
        const int column = index.column() - weekColumns;
        if (row < 0 || column < 0) return {};
        const QDate first(calendar_->yearShown(), calendar_->monthShown(), 1);
        int lead = (first.dayOfWeek() - int(calendar_->firstDayOfWeek()) + 7) % 7;
        if (lead == 0) lead = 7;
        return first.addDays(7 * row + column - lead);
    }

    QCalendarWidget *calendar_;
    bool dark_ = false;
};
}  // namespace

namespace RoundedPopups {

void install(QApplication &app) {
    if (app.findChild<QObject *>(QStringLiteral("roundedPopups"), Qt::FindDirectChildrenOnly))
        return;
    app.installEventFilter(new PopupRounder(&app));
}

bool isRounded(const QWidget *window) {
    return window && window->windowFlags().testFlag(Qt::FramelessWindowHint) &&
           window->testAttribute(Qt::WA_TranslucentBackground);
}

void styleCalendar(QCalendarWidget *calendar, bool dark) {
    calendar->setGridVisible(false);
    calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    calendar->setHorizontalHeaderFormat(QCalendarWidget::ShortDayNames);
    QTextCharFormat days;
    days.setForeground(Theme::textColor(dark));
    for (int day = Qt::Monday; day <= Qt::Sunday; ++day)
        calendar->setWeekdayTextFormat(Qt::DayOfWeek(day), days);
    QTextCharFormat header;
    header.setForeground(Theme::mutedColor(dark));
    calendar->setHeaderTextFormat(header);

    // The stylesheet paints the calendar as a rounded card; the inset keeps the square
    // navigation bar and day table inside its corners.
    calendar->setAttribute(Qt::WA_StyledBackground);
    calendar->layout()->setContentsMargins(kCalendarInset, kCalendarInset, kCalendarInset,
                                           kCalendarBottomInset);
    // Seven columns of days; a row of day names and six weeks under the navigation bar.
    calendar->setMinimumSize(7 * kDayCellWidth + 2 * kCalendarInset,
                             kNavigationBarHeight + 7 * kDayCellHeight + kCalendarInset +
                                 kCalendarBottomInset);
    const std::pair<const char *, const char *> arrows[] = {
        {"qt_calendar_prevmonth", "‹"}, {"qt_calendar_nextmonth", "›"}};
    for (const auto &[name, text] : arrows) {
        if (auto *button = calendar->findChild<QToolButton *>(QLatin1String(name))) {
            // The style's arrow icons are black in dark mode; a text chevron takes the color.
            button->setToolButtonStyle(Qt::ToolButtonTextOnly);
            button->setText(QString::fromUtf8(text));
        }
    }

    auto *view = calendar->findChild<QTableView *>(QStringLiteral("qt_calendar_calendarview"));
    if (!view) return;
    auto *delegate = dynamic_cast<RoundedDayDelegate *>(view->itemDelegate());
    if (!delegate) {
        delegate = new RoundedDayDelegate(calendar, view);
        view->setItemDelegate(delegate);
    }
    delegate->setDark(dark);
    view->viewport()->update();
}

}  // namespace RoundedPopups
