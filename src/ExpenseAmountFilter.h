#pragma once

#include <QString>

#include <optional>

namespace ExpenseAmountFilter {
inline std::optional<QString> normalize(const QString &input) {
    const QString text = input.trimmed();
    if (text.isEmpty()) return std::nullopt;

    const qsizetype decimalPoint = text.indexOf(QLatin1Char('.'));
    if (decimalPoint == 0 || decimalPoint == text.size() - 1 ||
        (decimalPoint >= 0 && text.indexOf(QLatin1Char('.'), decimalPoint + 1) >= 0))
        return std::nullopt;

    const QString whole = decimalPoint < 0 ? text : text.left(decimalPoint);
    const QString fraction = decimalPoint < 0 ? QString() : text.mid(decimalPoint + 1);
    for (QChar ch : whole)
        if (ch < QLatin1Char('0') || ch > QLatin1Char('9')) return std::nullopt;
    for (QChar ch : fraction)
        if (ch < QLatin1Char('0') || ch > QLatin1Char('9')) return std::nullopt;

    qsizetype firstNonZero = 0;
    while (firstNonZero + 1 < whole.size() && whole.at(firstNonZero) == QLatin1Char('0'))
        ++firstNonZero;
    QString normalizedWhole = whole.mid(firstNonZero);
    QString normalizedFraction = fraction;
    while (normalizedFraction.endsWith(QLatin1Char('0'))) normalizedFraction.chop(1);
    if (normalizedFraction.isEmpty()) return normalizedWhole;
    return normalizedWhole + QLatin1Char('.') + normalizedFraction;
}

inline int compare(const QString &left, const QString &right) {
    const qsizetype leftPoint = left.indexOf(QLatin1Char('.'));
    const qsizetype rightPoint = right.indexOf(QLatin1Char('.'));
    const QString leftWhole = leftPoint < 0 ? left : left.left(leftPoint);
    const QString rightWhole = rightPoint < 0 ? right : right.left(rightPoint);
    if (leftWhole.size() != rightWhole.size())
        return leftWhole.size() < rightWhole.size() ? -1 : 1;
    const int wholeOrder = QString::compare(leftWhole, rightWhole, Qt::CaseSensitive);
    if (wholeOrder != 0) return wholeOrder < 0 ? -1 : 1;

    const QString leftFraction = leftPoint < 0 ? QString() : left.mid(leftPoint + 1);
    const QString rightFraction = rightPoint < 0 ? QString() : right.mid(rightPoint + 1);
    const qsizetype fractionLength = qMax(leftFraction.size(), rightFraction.size());
    for (qsizetype index = 0; index < fractionLength; ++index) {
        const QChar leftDigit = index < leftFraction.size() ? leftFraction.at(index) : QLatin1Char('0');
        const QChar rightDigit = index < rightFraction.size() ? rightFraction.at(index) : QLatin1Char('0');
        if (leftDigit != rightDigit) return leftDigit < rightDigit ? -1 : 1;
    }
    return 0;
}
}
