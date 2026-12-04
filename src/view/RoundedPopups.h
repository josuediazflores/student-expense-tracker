#pragma once

// Rounded pop-up windows: combo-box lists, the date calendar and menus. A pop-up is its own
// window, so the stylesheet's border-radius shows only once that window is frameless and
// transparent; install() makes every such window so before it first opens. It needs only
// QtWidgets, so the view tests can check it without the app.

class QApplication;
class QCalendarWidget;
class QWidget;

namespace RoundedPopups {
// Idempotent: one app-wide event filter.
void install(QApplication &app);
// The window is frameless and has a transparent background.
bool isRounded(const QWidget *window);
// Plain weekends, no grid or week numbers, and the selected day as an accent circle.
void styleCalendar(QCalendarWidget *calendar, bool dark);
}  // namespace RoundedPopups
