#pragma once

// Status and category colors that every page shares, for light and dark mode. They need
// only QtWidgets, so the view tests can check them without the whole app.
//
// Contrast is checked against cardColor and canvasColor below: status colors reach 4.5:1
// because they color text; category colors reach 3:1 because they color bars and ring
// slices. tests/view/test_theme_tokens.cpp checks both, so a changed color or surface that
// loses contrast fails the build's tests. Put status badges and status text on a card or
// the canvas only: the dark hero cards and the gray @fill controls are not checked, and the
// light status colors fail there.
//
// The pages still color their charts with chartCategoryColors in Charts.cpp; they move to
// categoryColor as each page is rebuilt, so the old palette can then be removed.

#include <QColor>
#include <QLabel>
#include <QString>
#include <QStringList>

#include <array>

namespace Theme {

// The page background and the cards on it. Theme.cpp's applyAppearance uses these too.
inline QColor canvasColor(bool dark) { return QColor(dark ? "#151518" : "#f2f2f7"); }
inline QColor cardColor(bool dark) { return QColor(dark ? "#222226" : "#ffffff"); }

// Whether a budget is fine, close to its limit, or over it. Each state has an icon and a
// word, so the status never depends on color alone.
enum class Status { OnTrack, Watch, Over };

inline QColor statusColor(Status status, bool dark) {
    switch (status) {
    case Status::OnTrack: return QColor(dark ? "#34D399" : "#047857");
    case Status::Watch: return QColor(dark ? "#FBBF24" : "#B45309");
    case Status::Over: break;
    }
    // A magenta-crimson rather than pure red, so it stays apart from the green for
    // red-green colorblind readers.
    return QColor(dark ? "#F472B6" : "#BE185D");
}

// "On track", "Watch", "Over": what a screen reader says.
inline QString statusWord(Status status) {
    switch (status) {
    case Status::OnTrack: return QStringLiteral("On track");
    case Status::Watch: return QStringLiteral("Watch");
    case Status::Over: break;
    }
    return QStringLiteral("Over");
}

// "✓ On track", "▲ Watch", "! Over".
inline QString statusText(Status status) {
    switch (status) {
    case Status::OnTrack: return QStringLiteral("✓ ") + statusWord(status);
    case Status::Watch: return QStringLiteral("▲ ") + statusWord(status);
    case Status::Over: break;
    }
    return QStringLiteral("! ") + statusWord(status);
}

// The stylesheet value the badge carries; Theme.cpp colors each one for light and dark.
inline QString statusKey(Status status) {
    switch (status) {
    case Status::OnTrack: return QStringLiteral("onTrack");
    case Status::Watch: return QStringLiteral("watch");
    case Status::Over: break;
    }
    return QStringLiteral("over");
}

// A small outlined label such as "✓ On track". The app stylesheet colors it, so it follows
// a switch between light and dark mode without being rebuilt.
inline QLabel *statusBadge(Status status) {
    auto *badge = new QLabel(statusText(status));
    badge->setObjectName(QStringLiteral("statusBadge"));
    badge->setProperty("status", statusKey(status));
    badge->setTextFormat(Qt::PlainText);
    badge->setAccessibleName(QStringLiteral("Status: %1").arg(statusWord(status)));
    badge->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    return badge;
}

// The picker's categories, then Bills. Every other category, "Other" and "Uncategorized"
// share the gray.
inline const QStringList &paletteCategories() {
    static const QStringList categories{
        QStringLiteral("Meal plan"), QStringLiteral("Groceries"), QStringLiteral("Dining out"),
        QStringLiteral("Transport"), QStringLiteral("School supplies"), QStringLiteral("Bills"),
    };
    return categories;
}

// The Okabe-Ito colors, made for colorblind readers. In light mode the orange, pink, sky
// blue and gray are darkened just enough to reach 3:1 on white and on the canvas; dark
// mode uses the same hues lightened.
inline QColor categoryColor(const QString &category, bool dark) {
    static const std::array<const char *, 6> light{"#0072B2", "#BB8100", "#009E73",
                                                   "#C86EA0", "#1C93D7", "#D55E00"};
    static const std::array<const char *, 6> darkHues{"#3B9AD9", "#F0B84D", "#33C29A",
                                                      "#DDA0C4", "#8CCDF2", "#F08A3E"};
    const int slot = int(paletteCategories().indexOf(category));
    if (slot < 0) return QColor(dark ? "#64748B" : "#7A8DA7");
    return QColor(dark ? darkHues.at(slot) : light.at(slot));
}

}  // namespace Theme
