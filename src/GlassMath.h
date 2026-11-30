// Author: Huy Tran
#pragma once

#include <QPointF>
#include <QRectF>
#include <QVector>

// Colour and shape maths for the glass sheets. Qt6::Core only, so the unit tests can
// check the numbers the design brief relies on (docs/design-briefs/rounded-glass-ui).
namespace GlassMath {

struct Rgb {
    int r = 0;
    int g = 0;
    int b = 0;
};

// The lowest alpha a surface with text on it may use. At this alpha the app's muted text
// still measures 4.5:1 over a pure black (light sheet) or pure white (dark sheet) backdrop.
constexpr double kMinTextSurfaceAlpha = 0.88;

// A continuous corner starts this many radii from the corner, so it eases into the
// straight edge instead of meeting it with a circular arc.
constexpr double kCornerExtent = 1.28;

enum CornerMask {
    TopLeft = 1,
    TopRight = 2,
    BottomRight = 4,
    BottomLeft = 8,
    TopCorners = TopLeft | TopRight,
    AllCorners = TopCorners | BottomRight | BottomLeft,
};

// WCAG 2 contrast ratio, from 1 to 21.
double contrastRatio(Rgb a, Rgb b);

// `fg` at `alpha` (0 to 1) painted over an opaque `bg`.
Rgb composite(Rgb fg, double alpha, Rgb bg);

// Outline of `rect` with continuous (superellipse) corners on the corners in `corners`,
// clockwise from the top edge. Unrounded corners are single points.
QVector<QPointF> continuousRect(const QRectF &rect, double radius, int corners);

}  // namespace GlassMath
