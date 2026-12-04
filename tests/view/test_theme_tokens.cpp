// The shared status and category colors: contrast against the app's real card and canvas
// colors in both themes, the badge's icon and word, and a fixed color per category.
#include "doctest.h"

#include "ThemeTokens.h"

#include <QSet>

#include <algorithm>
#include <cmath>

namespace {
// WCAG 2 relative luminance and contrast ratio.
double channel(int value) {
    const double c = value / 255.0;
    return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

double luminance(const QColor &color) {
    return 0.2126 * channel(color.red()) + 0.7152 * channel(color.green())
         + 0.0722 * channel(color.blue());
}

double contrast(const QColor &a, const QColor &b) {
    const double x = luminance(a);
    const double y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

// The surfaces Theme.cpp's applyAppearance paints: the card, then the canvas.
QVector<QColor> surfaces(bool dark) { return {Theme::cardColor(dark), Theme::canvasColor(dark)}; }

const QVector<Theme::Status> kStatuses{Theme::Status::OnTrack, Theme::Status::Watch,
                                       Theme::Status::Over};
}  // namespace

TEST_CASE("Theme status colors reach 4.5:1 on cards and the canvas, light and dark") {
    for (const bool dark : {false, true}) {
        for (const Theme::Status status : kStatuses) {
            for (const QColor &surface : surfaces(dark)) {
                CAPTURE(dark);
                CAPTURE(Theme::statusText(status).toStdString());
                CAPTURE(surface.name().toStdString());
                CHECK(contrast(Theme::statusColor(status, dark), surface) >= 4.5);
            }
        }
    }
}

TEST_CASE("Theme status colors use the research hues") {
    CHECK(Theme::statusColor(Theme::Status::OnTrack, false) == QColor("#047857"));
    CHECK(Theme::statusColor(Theme::Status::Watch, false) == QColor("#B45309"));
    CHECK(Theme::statusColor(Theme::Status::Over, false) == QColor("#BE185D"));
    CHECK(Theme::statusColor(Theme::Status::OnTrack, true) == QColor("#34D399"));
    CHECK(Theme::statusColor(Theme::Status::Watch, true) == QColor("#FBBF24"));
    CHECK(Theme::statusColor(Theme::Status::Over, true) == QColor("#F472B6"));
}

TEST_CASE("Theme status badge shows an icon and a word, not color alone") {
    const QStringList expected{QStringLiteral("✓ On track"), QStringLiteral("▲ Watch"),
                               QStringLiteral("! Over")};
    const QStringList keys{QStringLiteral("onTrack"), QStringLiteral("watch"), QStringLiteral("over")};
    const QStringList spoken{QStringLiteral("Status: On track"), QStringLiteral("Status: Watch"),
                             QStringLiteral("Status: Over")};
    for (int i = 0; i < kStatuses.size(); ++i) {
        QLabel *badge = Theme::statusBadge(kStatuses.at(i));
        CHECK(badge->text() == expected.at(i));
        CHECK(badge->objectName() == QStringLiteral("statusBadge"));
        CHECK(badge->property("status").toString() == keys.at(i));
        CHECK(badge->accessibleName() == spoken.at(i));
        delete badge;
    }
}

TEST_CASE("Theme surfaces are the app's real card and canvas colors") {
    CHECK(Theme::cardColor(false) == QColor("#ffffff"));
    CHECK(Theme::canvasColor(false) == QColor("#f2f2f7"));
    CHECK(Theme::cardColor(true) == QColor("#222226"));
    CHECK(Theme::canvasColor(true) == QColor("#151518"));
}

TEST_CASE("Theme category colors reach 3:1 on cards and the canvas, light and dark") {
    QStringList categories = Theme::paletteCategories();
    categories << QStringLiteral("Other") << QStringLiteral("Uncategorized");
    for (const bool dark : {false, true}) {
        for (const QString &category : categories) {
            for (const QColor &surface : surfaces(dark)) {
                CAPTURE(dark);
                CAPTURE(category.toStdString());
                CAPTURE(surface.name().toStdString());
                CHECK(contrast(Theme::categoryColor(category, dark), surface) >= 3.0);
            }
        }
    }
}

TEST_CASE("Theme category colors: twelve distinct hues, a shared gray for the rest") {
    for (const bool dark : {false, true}) {
        QSet<QRgb> seen;
        for (const QString &category : Theme::paletteCategories())
            seen.insert(Theme::categoryColor(category, dark).rgb());
        const QColor other = Theme::categoryColor(QStringLiteral("Other"), dark);
        CHECK(seen.size() == 12);
        CHECK_FALSE(seen.contains(other.rgb()));
        CHECK(Theme::categoryColor(QStringLiteral("Uncategorized"), dark) == other);
        CHECK(Theme::categoryColor(QStringLiteral("Textbooks"), dark) == other);
        // The same category gets the same color every time it's asked for.
        CHECK(Theme::categoryColor(QStringLiteral("Groceries"), dark)
              == Theme::categoryColor(QStringLiteral("Groceries"), dark));
    }
    CHECK(Theme::categoryColor(QStringLiteral("Dining points"), false) == QColor("#0072B2"));
    CHECK(Theme::categoryColor(QStringLiteral("Dining points"), true) == QColor("#3B9AD9"));
}
