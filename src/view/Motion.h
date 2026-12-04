#pragma once

// Whether the app animates: the student's setting and the system's reduced motion. Its own
// header so ExpenseTagStrip.h, which Theme.h includes, can use it too.

#include <QSettings>
#include <QStyle>
#include <QWidget>

#ifdef Q_OS_MACOS
bool macOSPrefersReducedMotion();
#endif

const QString kAnimateTabChanges = QStringLiteral("navigation/animateTabChanges");

inline QSettings navigationSettings() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope,
                     QStringLiteral("SCU"), QStringLiteral("Student Budget"));
}

inline bool allowsNavigationAnimation(const QWidget &widget) {
#ifdef Q_OS_MACOS
    if (macOSPrefersReducedMotion()) return false;
#endif
    return widget.style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, &widget) > 0;
}

// Whether a sheet slides into place.
inline bool sheetsAnimate(const QWidget &widget) {
    return navigationSettings().value(kAnimateTabChanges, true).toBool() &&
           allowsNavigationAnimation(widget);
}
