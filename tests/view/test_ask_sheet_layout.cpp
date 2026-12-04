// The question sheet's choices must stay readable at every window size: no two choices overlap, each
// keeps the 44 px tap height, and each stays inside the card or can be reached by scrolling.
// Driven offscreen through show()/processEvents; never exec()/ask() (they block).
#include "doctest.h"

#include "view/AskSheet.h"
#include "view/PlaidSheets.h"

#include <QApplication>
#include <QDir>
#include <QImage>
#include <QList>
#include <QPixmap>
#include <QProxyStyle>
#include <QPushButton>
#include <QScrollArea>
#include <QString>
#include <QStringList>
#include <QStyleFactory>
#include <QStyleOption>
#include <QWidget>

#include <memory>

namespace {
using Role = AskSheet::Role;

constexpr int kMinChoiceHeight = 44;
constexpr int kMinChoiceGap = 8;  // the sheet's own spacing between choices is 10

QString longMessage() {
    QString text;
    while (text.size() < 600)
        text += QStringLiteral("Importing adds every row it can read, and each one can be undone afterwards. ");
    return text;
}

void settle() {
    QApplication::processEvents();
    QApplication::processEvents();
}

// The choices are the card's buttons, at any depth: in a short window they move into the scroll
// area. Some sheets rename them (importFromCsv and so on).
QList<QPushButton *> visibleChoices(AskSheet &sheet) {
    QList<QPushButton *> found;
    QWidget *card = sheet.findChild<QWidget *>(QStringLiteral("askSheetCard"));
    if (!card) return found;
    for (QPushButton *button : card->findChildren<QPushButton *>())
        if (button->isVisible()) found.append(button);
    return found;
}

QRect rectIn(QWidget *ancestor, QWidget *w) { return QRect(w->mapTo(ancestor, QPoint(0, 0)), w->size()); }

bool insideScrollArea(QWidget *w) {
    for (QWidget *p = w->parentWidget(); p; p = p->parentWidget())
        if (qobject_cast<QScrollArea *>(p)) return true;
    return false;
}

// The promises, as checks. Callers CAPTURE the combination first.
void checkChoices(AskSheet &sheet, int expectedChoices) {
    QWidget *card = sheet.findChild<QWidget *>(QStringLiteral("askSheetCard"));
    REQUIRE(card != nullptr);
    const QList<QPushButton *> choices = visibleChoices(sheet);
    CHECK(int(choices.size()) == expectedChoices);
    for (qsizetype i = 0; i < choices.size(); ++i) {
        const QRect a = rectIn(card, choices.at(i));
        CAPTURE(choices.at(i)->text());
        CAPTURE(a);
        CHECK_MESSAGE(a.height() >= kMinChoiceHeight, "a choice is shorter than 44 px");
        const bool reachable = card->rect().contains(a) || insideScrollArea(choices.at(i));
        CHECK_MESSAGE(reachable, "a choice sticks out of the card and cannot be scrolled to");
        for (qsizetype j = i + 1; j < choices.size(); ++j) {
            const QRect b = rectIn(card, choices.at(j));
            CAPTURE(choices.at(j)->text());
            CAPTURE(b);
            CHECK_MESSAGE(!a.intersects(b), "two choices overlap");
            const QMargins gap(kMinChoiceGap, kMinChoiceGap, kMinChoiceGap, kMinChoiceGap);
            CHECK_MESSAGE(!a.marginsAdded(gap).intersects(b), "two choices are less than 8 px apart");
        }
    }
}

// Emulates the macOS style, which gives a QPushButton layout-item margins (4 px above, 8 px below).
// Fusion, the offscreen style, reports none, so the margins never showed up in these tests.
class MacButtonMarginsStyle : public QProxyStyle {
public:
    explicit MacButtonMarginsStyle(const QString &baseKey) : QProxyStyle(baseKey) {}
    QRect subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const override {
        if (element == SE_PushButtonLayoutItem) {
            ++layoutItemCalls;
            return option->rect.adjusted(0, 4, 0, -8);
        }
        return QProxyStyle::subElementRect(element, option, widget);
    }
    mutable int layoutItemCalls = 0;
};
}  // namespace

TEST_CASE("choices never overlap at any window size, theme, choice count or message length") {
    const QStringList labels{QStringLiteral("From a CSV file"), QStringLiteral("From your bank (Plaid sandbox)"),
                             QStringLiteral("Disconnect bank")};
    for (const int width : {390, 900})
        for (const int height : {844, 300, 200, 150})
            for (const bool dark : {false, true})
                for (const int count : {2, 3, 4})
                    for (const bool longText : {false, true}) {
                        CAPTURE(width);
                        CAPTURE(height);
                        CAPTURE(dark);
                        CAPTURE(count);
                        CAPTURE(longText);
                        QWidget parent;
                        parent.resize(width, height);
                        parent.show();
                        AskSheet sheet(&parent, QStringLiteral("Import expenses"),
                                       longText ? longMessage() : QStringLiteral("Where from?"));
                        sheet.setDark(dark);
                        for (int i = 0; i < count - 1; ++i) sheet.addChoice(labels.at(i), Role::Plain);
                        sheet.addChoice(QStringLiteral("Cancel"), Role::Cancel);
                        sheet.show();
                        settle();
                        checkChoices(sheet, count);
                    }
}

TEST_CASE("choices never overlap in the real import sheet, light and dark") {
    QDir().mkpath(QStringLiteral("/tmp/uifix-shots"));
    for (const bool dark : {false, true}) {
        CAPTURE(dark);
        QWidget parent;
        parent.resize(390, 844);
        parent.show();
        std::unique_ptr<AskSheet> sheet = makeImportChoiceSheet(&parent, false, false);
        REQUIRE(sheet != nullptr);
        sheet->setDark(dark);
        sheet->show();
        settle();
        QWidget *card = sheet->findChild<QWidget *>(QStringLiteral("askSheetCard"));
        REQUIRE(card != nullptr);
        const QPixmap shot = card->grab();
        CHECK(shot.save(QStringLiteral("/tmp/uifix-shots/import-sheet-%1.png").arg(dark ? "dark" : "light")));
        CHECK(visibleChoices(*sheet).size() >= 2);
        checkChoices(*sheet, int(visibleChoices(*sheet).size()));
    }
}

TEST_CASE("choices keep their gap when the style gives buttons layout-item margins, as macOS does") {
    const QString previousStyle = QApplication::style()->name();
    auto *macLike = new MacButtonMarginsStyle(previousStyle);  // the application takes ownership
    QApplication::setStyle(macLike);

    int failures = 0;
    int firstFailingWidth = -1;
    int firstFailingHeight = -1;
    QString firstFailure;
    int sheetsChecked = 0;
    for (const int height : {633, 815}) {
        QWidget parent;
        QFont font = parent.font();
        font.setPointSize(12);
        parent.setFont(font);
        for (int width = 360; width <= 560; ++width) {
            parent.resize(width, height);
            parent.show();
            std::unique_ptr<AskSheet> sheet = makeImportChoiceSheet(&parent, false, false);
            sheet->show();
            settle();
            ++sheetsChecked;
            QWidget *card = sheet->findChild<QWidget *>(QStringLiteral("askSheetCard"));
            const QList<QPushButton *> choices = visibleChoices(*sheet);
            QString problem;
            if (!card || choices.size() != 3) {
                problem = QStringLiteral("expected 3 choices");
            } else {
                for (qsizetype i = 0; i < choices.size() && problem.isEmpty(); ++i) {
                    const QRect a = rectIn(card, choices.at(i));
                    if (a.height() < kMinChoiceHeight)
                        problem = QStringLiteral("choice %1 is %2 px tall").arg(i).arg(a.height());
                    for (qsizetype j = i + 1; j < choices.size() && problem.isEmpty(); ++j) {
                        const QRect b = rectIn(card, choices.at(j));
                        const int gap = b.top() - a.bottom() - 1;
                        if (a.intersects(b))
                            problem = QStringLiteral("choices %1 and %2 overlap (gap %3)").arg(i).arg(j).arg(gap);
                        else if (gap < kMinChoiceGap && j == i + 1)
                            problem = QStringLiteral("choices %1 and %2 are %3 px apart").arg(i).arg(j).arg(gap);
                    }
                }
            }
            if (!problem.isEmpty() && ++failures == 1) {
                firstFailingWidth = width;
                firstFailingHeight = height;
                firstFailure = problem;
            }
        }
    }

    const int styleCalls = macLike->layoutItemCalls;
    QApplication::setStyle(QStyleFactory::create(previousStyle));  // deletes the proxy

    // The emulation must have been consulted, or this test would pass without testing anything.
    REQUIRE_MESSAGE(styleCalls > 0, "the emulated macOS button margins were never asked for");
    CHECK(sheetsChecked == 2 * 201);
    CAPTURE(firstFailingWidth);
    CAPTURE(firstFailingHeight);
    CAPTURE(firstFailure.toStdString());
    CAPTURE(failures);
    REQUIRE_MESSAGE(failures == 0, "the import sheet's choices collide when buttons have layout-item margins");
}
