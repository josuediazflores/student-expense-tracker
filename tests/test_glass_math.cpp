// Author: Huy Tran
// Checks the colour and corner maths behind the glass sheets
// (docs/design-briefs/rounded-glass-ui/brief.md, items A2 and E3).
#include "doctest.h"

#include "GlassMath.h"

#include <QRectF>

using GlassMath::Rgb;

namespace {
constexpr Rgb kBlack{0, 0, 0};
constexpr Rgb kWhite{255, 255, 255};
constexpr Rgb kLightSheet{250, 250, 252};
constexpr Rgb kDarkSheet{42, 42, 44};
constexpr Rgb kMutedLight{0x5b, 0x61, 0x69};
constexpr Rgb kMutedDark{0xaf, 0xb3, 0xba};
}  // namespace

TEST_CASE("contrast ratio follows WCAG 2") {
    CHECK(GlassMath::contrastRatio(kBlack, kWhite) == doctest::Approx(21.0));
    CHECK(GlassMath::contrastRatio(kWhite, kWhite) == doctest::Approx(1.0));
    // Order does not matter.
    CHECK(GlassMath::contrastRatio(kMutedLight, kWhite) ==
          doctest::Approx(GlassMath::contrastRatio(kWhite, kMutedLight)));
}

TEST_CASE("composite blends a translucent colour over its background") {
    const Rgb half = GlassMath::composite(kWhite, 0.5, kBlack);
    CHECK(half.r == 128);
    CHECK(half.g == 128);
    CHECK(half.b == 128);
    const Rgb opaque = GlassMath::composite(kLightSheet, 1.0, kBlack);
    CHECK(opaque.r == kLightSheet.r);
    CHECK(opaque.b == kLightSheet.b);
}

TEST_CASE("an 88% sheet keeps muted text readable even over the worst background") {
    const double light =
        GlassMath::contrastRatio(kMutedLight, GlassMath::composite(kLightSheet, 0.88, kBlack));
    const double dark =
        GlassMath::contrastRatio(kMutedDark, GlassMath::composite(kDarkSheet, 0.88, kWhite));
    CHECK(light >= 4.5);
    CHECK(dark >= 4.5);
    CHECK(GlassMath::kMinTextSurfaceAlpha == doctest::Approx(0.88));
}

TEST_CASE("an 80% sheet would not keep muted text readable") {
    CHECK(GlassMath::contrastRatio(kMutedLight, GlassMath::composite(kLightSheet, 0.80, kBlack)) <
          4.5);
    CHECK(GlassMath::contrastRatio(kMutedDark, GlassMath::composite(kDarkSheet, 0.80, kWhite)) <
          4.5);
}

TEST_CASE("muted text stays readable on the new Apple greys") {
    CHECK(GlassMath::contrastRatio(kMutedLight, {0xf5, 0xf5, 0xf7}) >= 4.5);
    CHECK(GlassMath::contrastRatio(kMutedDark, {0x25, 0x25, 0x27}) >= 4.5);
    CHECK(GlassMath::contrastRatio(kMutedDark, {0x2a, 0x2a, 0x2c}) >= 4.5);
}

TEST_CASE("continuous rect stays inside its bounds and is symmetric") {
    const QRectF rect(0, 0, 200, 100);
    const auto points = GlassMath::continuousRect(rect, 20, GlassMath::AllCorners);
    REQUIRE(points.size() > 8);
    for (const QPointF &p : points) {
        CHECK(p.x() >= rect.left() - 1e-9);
        CHECK(p.x() <= rect.right() + 1e-9);
        CHECK(p.y() >= rect.top() - 1e-9);
        CHECK(p.y() <= rect.bottom() + 1e-9);
    }
    // Every point has a mirror image across the vertical centre line.
    for (const QPointF &p : points) {
        const QPointF mirror(rect.width() - p.x(), p.y());
        bool found = false;
        for (const QPointF &q : points)
            if (qAbs(q.x() - mirror.x()) < 1e-6 && qAbs(q.y() - mirror.y()) < 1e-6) found = true;
        CHECK(found);
    }
}

TEST_CASE("a continuous corner starts 1.28 times the radius from the corner") {
    const QRectF rect(0, 0, 200, 100);
    const auto points = GlassMath::continuousRect(rect, 20, GlassMath::AllCorners);
    // No point on the top edge is closer to the top-left corner than 1.28 * radius,
    // and the curve touches the edge exactly there.
    double nearestOnTop = 1e9;
    for (const QPointF &p : points)
        if (qAbs(p.y()) < 1e-9 && p.x() < rect.width() / 2) nearestOnTop = qMin(nearestOnTop, p.x());
    CHECK(nearestOnTop == doctest::Approx(20 * GlassMath::kCornerExtent));
    // The corner is cut: the rect's own corner point is not on the path.
    for (const QPointF &p : points) CHECK_FALSE((p.x() < 1e-9 && p.y() < 1e-9));
}

TEST_CASE("each corner curve moves one way, so the outline never doubles back") {
    const QRectF rect(0, 0, 200, 100);
    const auto points = GlassMath::continuousRect(rect, 20, GlassMath::AllCorners);
    // The top-left corner comes first: from the left edge up to the top edge, x never
    // decreases and y never increases.
    const int perCorner = points.size() / 4;
    for (int i = 1; i < perCorner; ++i) {
        CHECK(points[i].x() >= points[i - 1].x() - 1e-9);
        CHECK(points[i].y() <= points[i - 1].y() + 1e-9);
    }
    // And the curve bulges toward the corner: its middle point is inside the corner square.
    const QPointF middle = points[perCorner / 2];
    CHECK(middle.x() < 20 * GlassMath::kCornerExtent / 2);
    CHECK(middle.y() < 20 * GlassMath::kCornerExtent / 2);
}

TEST_CASE("a top-only mask leaves the bottom corners square") {
    const QRectF rect(0, 0, 200, 100);
    const auto points = GlassMath::continuousRect(rect, 20, GlassMath::TopCorners);
    bool bottomLeft = false;
    bool bottomRight = false;
    bool topLeft = false;
    for (const QPointF &p : points) {
        if (qAbs(p.x()) < 1e-9 && qAbs(p.y() - 100) < 1e-9) bottomLeft = true;
        if (qAbs(p.x() - 200) < 1e-9 && qAbs(p.y() - 100) < 1e-9) bottomRight = true;
        if (qAbs(p.x()) < 1e-9 && qAbs(p.y()) < 1e-9) topLeft = true;
    }
    CHECK(bottomLeft);
    CHECK(bottomRight);
    CHECK_FALSE(topLeft);
}

TEST_CASE("a radius larger than the rect is clamped") {
    const QRectF rect(0, 0, 40, 30);
    const auto points = GlassMath::continuousRect(rect, 100, GlassMath::AllCorners);
    for (const QPointF &p : points) {
        CHECK(p.x() >= -1e-9);
        CHECK(p.x() <= 40 + 1e-9);
        CHECK(p.y() >= -1e-9);
        CHECK(p.y() <= 30 + 1e-9);
    }
}
