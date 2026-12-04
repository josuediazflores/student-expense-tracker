// The category picker list, icons and colors for the 12 student categories (feature CATS).
// The expected names, icons and hex colors are copied from the plan
// (docs/plans/more-categories.md), not read from the code. The color checks implement WCAG
// contrast and CIE76 Lab distance here, so they do not lean on any helper in the view.
#include "doctest.h"

#include "CategoryRules.h"
#include "ThemeTokens.h"

#include <QColor>
#include <QStringList>
#include <QVector>

#include <algorithm>
#include <cmath>

namespace {
struct Entry {
    const char *name;
    const char *icon;
    const char *light;
    const char *dark;
};

// The plan's table, in picker order.
const QVector<Entry> &planEntries() {
    static const QVector<Entry> entries = {
        {"Dining points", "fork.knife", "#0072B2", "#3B9AD9"},
        {"Groceries", "basket", "#BB8100", "#F0B84D"},
        {"Dining out", "takeoutbag.and.cup.and.straw", "#009E73", "#33C29A"},
        {"Rent & utilities", "house", "#8B5E3C", "#C49A6C"},
        {"Transport", "bus", "#C86EA0", "#DDA0C4"},
        {"Travel", "airplane", "#00838F", "#4DC3CC"},
        {"School supplies", "pencil.and.ruler", "#1C93D7", "#8CCDF2"},
        {"Shopping", "bag", "#7B4FD6", "#A98BF0"},
        {"Subscriptions", "repeat", "#B0305C", "#F07098"},
        {"Entertainment", "film", "#A1309B", "#E27AD8"},
        {"Health & wellness", "heart", "#5E8C00", "#9CCB3C"},
        {"Other", "tag", "#7A8DA7", "#64748B"},
    };
    return entries;
}

const char *kBillsLight = "#D55E00";
const char *kBillsDark = "#F08A3E";
const char *kGrayLight = "#7A8DA7";
const char *kGrayDark = "#64748B";

QStringList planNames() {
    QStringList names;
    for (const Entry &e : planEntries()) names << QString::fromLatin1(e.name);
    return names;
}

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

// sRGB -> linear -> XYZ (D65) -> CIE L*a*b*.
struct Lab {
    double l, a, b;
};

double linearChannel(int value) {
    const double c = value / 255.0;
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

double labF(double t) {
    const double epsilon = 216.0 / 24389.0;
    const double kappa = 24389.0 / 27.0;
    return t > epsilon ? std::cbrt(t) : (kappa * t + 16.0) / 116.0;
}

Lab toLab(const QColor &color) {
    const double r = linearChannel(color.red());
    const double g = linearChannel(color.green());
    const double b = linearChannel(color.blue());
    const double x = 0.4124564 * r + 0.3575761 * g + 0.1804375 * b;
    const double y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b;
    const double z = 0.0193339 * r + 0.1191920 * g + 0.9503041 * b;
    const double fx = labF(x / 0.95047);
    const double fy = labF(y / 1.0);
    const double fz = labF(z / 1.08883);
    return {116.0 * fy - 16.0, 500.0 * (fx - fy), 200.0 * (fy - fz)};
}

double distance(const QColor &p, const QColor &q) {
    const Lab a = toLab(p);
    const Lab b = toLab(q);
    return std::sqrt((a.l - b.l) * (a.l - b.l) + (a.a - b.a) * (a.a - b.a)
                     + (a.b - b.b) * (a.b - b.b));
}

// The named palette categories plus the shared gray, as (label, color) pairs for one mode.
struct Swatch {
    QString label;
    QColor color;
};

QVector<Swatch> swatches(bool dark) {
    QVector<Swatch> list;
    for (const QString &name : Theme::paletteCategories())
        list.append({name, Theme::categoryColor(name, dark)});
    list.append({QStringLiteral("(gray)"), Theme::categoryColor(QStringLiteral("Other"), dark)});
    return list;
}
}  // namespace

TEST_CASE("Category palette: the picker list is the model's list, the 12 plan categories in order") {
    CHECK(Theme::pickerCategories() == planNames());
    CHECK(Theme::pickerCategories() == ruleCategories());
    CHECK(Theme::pickerCategories().size() == 12);
}

TEST_CASE("Category palette: the palette is the picker list without Other, then Bills") {
    QStringList expected = Theme::pickerCategories();
    expected.removeAll(QStringLiteral("Other"));
    expected << QStringLiteral("Bills");
    CHECK(Theme::paletteCategories() == expected);
    CHECK(Theme::paletteCategories().size() == 12);
    CHECK(Theme::paletteCategories().at(0) == QStringLiteral("Dining points"));
    CHECK(Theme::paletteCategories().at(10) == QStringLiteral("Health & wellness"));
    CHECK(Theme::paletteCategories().last() == QStringLiteral("Bills"));
    CHECK_FALSE(Theme::paletteCategories().contains(QStringLiteral("Other")));
}

TEST_CASE("Category palette: every picker category has its own icon name, and Other and unknown names get tag") {
    QStringList seen;
    for (const Entry &e : planEntries()) {
        INFO(e.name);
        const QString icon = Theme::categoryIconName(QString::fromLatin1(e.name));
        CHECK_FALSE(icon.isEmpty());
        CHECK(icon == QString::fromLatin1(e.icon));
        seen << icon;
    }
    CHECK(Theme::categoryIconName(QStringLiteral("Rent & utilities")) == QStringLiteral("house"));
    CHECK(Theme::categoryIconName(QStringLiteral("Travel")) == QStringLiteral("airplane"));
    CHECK(Theme::categoryIconName(QStringLiteral("Shopping")) == QStringLiteral("bag"));
    CHECK(Theme::categoryIconName(QStringLiteral("Subscriptions")) == QStringLiteral("repeat"));
    CHECK(Theme::categoryIconName(QStringLiteral("Entertainment")) == QStringLiteral("film"));
    CHECK(Theme::categoryIconName(QStringLiteral("Health & wellness")) == QStringLiteral("heart"));
    CHECK(Theme::categoryIconName(QStringLiteral("Other")) == QStringLiteral("tag"));
    CHECK(Theme::categoryIconName(QStringLiteral("Textbooks")) == QStringLiteral("tag"));
    CHECK(Theme::categoryIconName(QStringLiteral("Uncategorized")) == QStringLiteral("tag"));
    CHECK(Theme::categoryIconName(QStringLiteral("not a category")) == QStringLiteral("tag"));
    // Only Other shares the tag icon among the picker's 12: the rest are all different.
    seen.removeAll(QStringLiteral("tag"));
    CHECK(seen.size() == 11);
    CHECK(seen.removeDuplicates() == 0);
}

TEST_CASE("Category palette: every category color is the plan's, in light and dark") {
    for (const Entry &e : planEntries()) {
        INFO(e.name);
        const QString name = QString::fromLatin1(e.name);
        CHECK(Theme::categoryColor(name, false) == QColor(e.light));
        CHECK(Theme::categoryColor(name, true) == QColor(e.dark));
    }
    CHECK(Theme::categoryColor(QStringLiteral("Bills"), false) == QColor(kBillsLight));
    CHECK(Theme::categoryColor(QStringLiteral("Bills"), true) == QColor(kBillsDark));
}

TEST_CASE("Category palette: every color reaches 3:1 on the card and the canvas, light and dark") {
    for (const bool dark : {false, true}) {
        for (const Swatch &swatch : swatches(dark)) {
            for (const QColor &surface : {Theme::cardColor(dark), Theme::canvasColor(dark)}) {
                CAPTURE(dark);
                CAPTURE(swatch.label.toStdString());
                CAPTURE(surface.name().toStdString());
                CHECK(contrast(swatch.color, surface) >= 3.0);
            }
        }
    }
}

TEST_CASE("Category palette: every pair of colors, the gray included, is at least 12 apart in Lab") {
    for (const bool dark : {false, true}) {
        const QVector<Swatch> list = swatches(dark);
        REQUIRE(list.size() == 13);
        for (int i = 0; i < list.size(); ++i) {
            for (int j = i + 1; j < list.size(); ++j) {
                INFO((dark ? "dark: " : "light: ") << list.at(i).label.toStdString() << " vs "
                                                    << list.at(j).label.toStdString());
                CHECK(distance(list.at(i).color, list.at(j).color) >= 12.0);
            }
        }
    }
}

TEST_CASE("Category palette: unknown names, Other and Uncategorized get the shared gray") {
    for (const bool dark : {false, true}) {
        const QColor gray(dark ? kGrayDark : kGrayLight);
        CHECK(Theme::categoryColor(QStringLiteral("Other"), dark) == gray);
        CHECK(Theme::categoryColor(QStringLiteral("Uncategorized"), dark) == gray);
        CHECK(Theme::categoryColor(QStringLiteral("Textbooks"), dark) == gray);
        CHECK(Theme::categoryColor(QStringLiteral("not a category"), dark) == gray);
        CHECK(Theme::categoryColor(QString(), dark) == gray);
        // No named category shares the gray.
        for (const QString &name : Theme::paletteCategories())
            CHECK(Theme::categoryColor(name, dark) != gray);
    }
}

TEST_CASE("Category palette: the 12 named colors are all different in each mode") {
    for (const bool dark : {false, true}) {
        QVector<QRgb> seen;
        for (const QString &name : Theme::paletteCategories())
            seen.append(Theme::categoryColor(name, dark).rgb());
        std::sort(seen.begin(), seen.end());
        CHECK(std::unique(seen.begin(), seen.end()) == seen.end());
        CHECK(seen.size() == 12);
    }
}
