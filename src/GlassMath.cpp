// Author: Huy Tran
#include "GlassMath.h"

#include <QtMath>

#include <algorithm>
#include <cmath>

namespace GlassMath {
namespace {

double linear(int channel) {
    const double value = channel / 255.0;
    return value <= 0.03928 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

double luminance(Rgb colour) {
    return 0.2126 * linear(colour.r) + 0.7152 * linear(colour.g) + 0.0722 * linear(colour.b);
}

// Superellipse exponent. 2 would be a circle; around 4 to 5 matches Apple's corners.
constexpr double kExponent = 4.5;
constexpr int kPointsPerCorner = 24;

// 0 at one edge of the corner and 1 at the other.
double curve(double angle) {
    return 1.0 - std::pow(std::cos(angle), 2.0 / kExponent);
}

}  // namespace

double contrastRatio(Rgb a, Rgb b) {
    const double la = luminance(a);
    const double lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

Rgb composite(Rgb fg, double alpha, Rgb bg) {
    const auto mix = [alpha](int top, int bottom) {
        return static_cast<int>(std::lround(alpha * top + (1.0 - alpha) * bottom));
    };
    return {mix(fg.r, bg.r), mix(fg.g, bg.g), mix(fg.b, bg.b)};
}

QVector<QPointF> continuousRect(const QRectF &rect, double radius, int corners) {
    const double extent =
        std::min({radius * kCornerExtent, rect.width() / 2.0, rect.height() / 2.0});
    const double left = rect.left();
    const double top = rect.top();
    const double right = rect.left() + rect.width();
    const double bottom = rect.top() + rect.height();

    // One quarter, measured inwards from the corner: from the vertical edge
    // (0, extent) to the horizontal edge (extent, 0).
    QVector<QPointF> quarter;
    quarter.reserve(kPointsPerCorner);
    for (int i = 0; i < kPointsPerCorner; ++i) {
        const double t = (M_PI / 2.0) * i / (kPointsPerCorner - 1);
        quarter.append({extent * curve(t), extent * curve(M_PI / 2.0 - t)});
    }
    // Exact end points, so the curve meets each edge precisely.
    quarter.first() = {0.0, extent};
    quarter.last() = {extent, 0.0};

    QVector<QPointF> points;
    points.reserve(4 * kPointsPerCorner);
    // Clockwise, starting at the top-left corner.
    if (corners & TopLeft) {
        for (const QPointF &q : quarter) points.append({left + q.x(), top + q.y()});
    } else {
        points.append({left, top});
    }
    if (corners & TopRight) {
        for (auto it = quarter.crbegin(); it != quarter.crend(); ++it)
            points.append({right - it->x(), top + it->y()});
    } else {
        points.append({right, top});
    }
    if (corners & BottomRight) {
        for (const QPointF &q : quarter) points.append({right - q.x(), bottom - q.y()});
    } else {
        points.append({right, bottom});
    }
    if (corners & BottomLeft) {
        for (auto it = quarter.crbegin(); it != quarter.crend(); ++it)
            points.append({left + it->x(), bottom - it->y()});
    } else {
        points.append({left, bottom});
    }
    return points;
}

}  // namespace GlassMath
