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
#include <QHash>
#include <QLabel>
#include <QPalette>
#include <QString>
#include <QStringList>

#include <array>
#include <cmath>

namespace Theme {

// Whether a palette is a dark appearance: the one test every view uses.
inline bool isDark(const QPalette &palette) { return palette.color(QPalette::Window).lightness() < 128; }

// The page background and the cards on it. Theme.cpp's applyAppearance uses these too.
inline QColor canvasColor(bool dark) { return QColor(dark ? "#151518" : "#f2f2f7"); }
inline QColor cardColor(bool dark) { return QColor(dark ? "#222226" : "#ffffff"); }

// Text on a card, quieter text, the gray of buttons and fields, and hairlines.
inline QColor textColor(bool dark) { return QColor(dark ? "#f5f5f7" : "#1d1d1f"); }
inline QColor mutedColor(bool dark) { return QColor(dark ? "#b5b5bf" : "#60606b"); }
inline QColor fillColor(bool dark) { return QColor(dark ? "#323237" : "#ededf2"); }
inline QColor gridColor(bool dark) { return QColor(dark ? "#414148" : "#dcdce3"); }
inline QColor scrollThumbColor(bool dark) { return QColor(dark ? "#67676f" : "#aaaab3"); }
// Errors and destructive actions, such as a Delete button's text.
inline QColor negativeColor(bool dark) { return QColor(dark ? "#ff8a80" : "#b3261e"); }

// The corner radius of every sheet that slides up over the window.
constexpr int kSheetRadius = 20;

// The system accent the student picked; Qt before 6.6 reports it as the highlight.
inline QColor accentColor(const QPalette &palette) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    return palette.color(QPalette::Active, QPalette::Accent);
#else
    return palette.color(QPalette::Active, QPalette::Highlight);
#endif
}

// Black or white, whichever reads better on the accent.
inline QString textOnAccent(const QColor &accent) {
    const auto linear = [](qreal channel) {
        return channel <= 0.04045 ? channel / 12.92
                                  : std::pow((channel + 0.055) / 1.055, 2.4);
    };
    const qreal luminance = 0.2126 * linear(accent.redF()) +
                            0.7152 * linear(accent.greenF()) +
                            0.0722 * linear(accent.blueF());
    // Choose the stronger contrast for the user's accent, including pale colors.
    return luminance > 0.179 ? QStringLiteral("#000000") : QStringLiteral("#ffffff");
}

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

// The categories the pickers offer, in picker order. The view may not include the model, so
// this repeats ruleCategories(); a view test compares the two.
inline const QStringList &pickerCategories() {
    static const QStringList categories{
        QStringLiteral("Dining points"),         QStringLiteral("Groceries"),
        QStringLiteral("Dining out"),        QStringLiteral("Rent & utilities"),
        QStringLiteral("Transport"),         QStringLiteral("Travel"),
        QStringLiteral("School supplies"),   QStringLiteral("Shopping"),
        QStringLiteral("Subscriptions"),     QStringLiteral("Entertainment"),
        QStringLiteral("Health & wellness"), QStringLiteral("Other"),
    };
    return categories;
}

// The SF Symbol a category shows next to its name; "tag" for Other and any unknown name.
inline QString categoryIconName(const QString &category) {
    static const QHash<QString, QString> icons{
        {QStringLiteral("Dining points"), QStringLiteral("fork.knife")},
        {QStringLiteral("Groceries"), QStringLiteral("basket")},
        {QStringLiteral("Dining out"), QStringLiteral("takeoutbag.and.cup.and.straw")},
        {QStringLiteral("Rent & utilities"), QStringLiteral("house")},
        {QStringLiteral("Transport"), QStringLiteral("bus")},
        {QStringLiteral("Travel"), QStringLiteral("airplane")},
        {QStringLiteral("School supplies"), QStringLiteral("pencil.and.ruler")},
        {QStringLiteral("Shopping"), QStringLiteral("bag")},
        {QStringLiteral("Subscriptions"), QStringLiteral("repeat")},
        {QStringLiteral("Entertainment"), QStringLiteral("film")},
        {QStringLiteral("Health & wellness"), QStringLiteral("heart")},
    };
    return icons.value(category, QStringLiteral("tag"));
}

// The categories with a color of their own: the picker's named ones, then Bills. "Other",
// "Uncategorized" and any unknown name share the gray.
inline const QStringList &paletteCategories() {
    static const QStringList categories{
        QStringLiteral("Dining points"),         QStringLiteral("Groceries"),
        QStringLiteral("Dining out"),        QStringLiteral("Rent & utilities"),
        QStringLiteral("Transport"),         QStringLiteral("Travel"),
        QStringLiteral("School supplies"),   QStringLiteral("Shopping"),
        QStringLiteral("Subscriptions"),     QStringLiteral("Entertainment"),
        QStringLiteral("Health & wellness"), QStringLiteral("Bills"),
    };
    return categories;
}

// The first six colors are the Okabe-Ito set, made for colorblind readers; the new ones were
// picked to stay at least 12 apart from every other color in Lab distance. In light mode each
// reaches 3:1 on white and on the canvas; dark mode uses the same hues lightened. Names and
// icons stay next to the colors, so color is never the only cue.
inline QColor categoryColor(const QString &category, bool dark) {
    static const std::array<const char *, 12> light{
        "#0072B2", "#BB8100", "#009E73", "#8B5E3C", "#C86EA0", "#00838F",
        "#1C93D7", "#7B4FD6", "#B0305C", "#A1309B", "#5E8C00", "#D55E00"};
    static const std::array<const char *, 12> darkHues{
        "#3B9AD9", "#F0B84D", "#33C29A", "#C49A6C", "#DDA0C4", "#4DC3CC",
        "#8CCDF2", "#A98BF0", "#F07098", "#E27AD8", "#9CCB3C", "#F08A3E"};
    const int slot = int(paletteCategories().indexOf(category));
    if (slot < 0) return QColor(dark ? "#64748B" : "#7A8DA7");
    return QColor(dark ? darkHues.at(slot) : light.at(slot));
}

}  // namespace Theme
