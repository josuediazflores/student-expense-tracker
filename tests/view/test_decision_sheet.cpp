// The decision sheet: the form that explains a change before it is saved. Checked offscreen
// through the child objectNames the widget promises.
#include "doctest.h"

#include "view/DecisionSheet.h"

#include <QAbstractButton>
#include <QApplication>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QPushButton>

#include <memory>
#include <vector>

namespace {
DecisionPrompt makePrompt(bool negative = false) {
    DecisionPrompt p;
    p.title = "This goes over your monthly budget";
    p.beforeLabel = "Monthly savings";
    p.before = "$300.00";
    p.after = "$250.00";
    p.reason = "Groceries would be $50 more than your $700 monthly budget has room for.";
    p.leftLabel = "Keep my savings";
    p.rightLabel = "Save less";
    p.afterIsNegative = negative;
    return p;
}

template <class T> T *child(QWidget &w, const char *name) {
    T *c = w.findChild<T *>(name);
    REQUIRE(c != nullptr);
    return c;
}

std::unique_ptr<DecisionSheet> makeSheet(const DecisionPrompt &p, bool dark = false) {
    auto sheet = std::make_unique<DecisionSheet>();
    sheet->setDark(dark);
    sheet->setPrompt(p);
    return sheet;
}

// Resize to the phone sheet width (375 window - 2 x 14 inset) and let the layout settle.
void layoutAt347(DecisionSheet &sheet) {
    const int w = 347;
    int h = sheet.hasHeightForWidth() ? sheet.heightForWidth(w) : sheet.sizeHint().height();
    if (h <= 0) h = sheet.sizeHint().height();
    sheet.resize(w, h);
    if (sheet.layout()) sheet.layout()->activate();
    sheet.show();
    QApplication::processEvents();
}

int yIn(QWidget &sheet, QWidget *w) { return w->mapTo(&sheet, QPoint(0, 0)).y(); }
}  // namespace

TEST_CASE("the prompt texts land in the right labels") {
    auto sheet = makeSheet(makePrompt());
    CHECK(child<QLabel>(*sheet, "decisionTitle")->text() == "This goes over your monthly budget");
    CHECK(child<QLabel>(*sheet, "decisionBeforeLabel")->text() == "Monthly savings");
    const QString change = child<QLabel>(*sheet, "decisionChange")->text();
    CHECK(change.contains("$300.00"));
    CHECK(change.contains("→"));
    CHECK(change.contains("$250.00"));
    CHECK(change.indexOf("$300.00") < change.indexOf("→"));
    CHECK(change.indexOf("→") < change.indexOf("$250.00"));
    CHECK(child<QLabel>(*sheet, "decisionReason")->text().contains("$700 monthly budget"));
}

TEST_CASE("setPrompt replaces the previous prompt's texts") {
    auto sheet = makeSheet(makePrompt());
    DecisionPrompt next = makePrompt();
    next.title = "Groceries is $12.40 over";
    next.after = "-$12.40";
    next.leftLabel = "Leave it over";
    sheet->setPrompt(next);
    CHECK(child<QLabel>(*sheet, "decisionTitle")->text() == "Groceries is $12.40 over");
    CHECK(child<QLabel>(*sheet, "decisionChange")->text().contains("-$12.40"));
    CHECK_FALSE(child<QLabel>(*sheet, "decisionChange")->text().contains("$250.00"));
    CHECK(child<QPushButton>(*sheet, "decisionLeft")->text() == "Leave it over");
}

TEST_CASE("the buttons carry the left and right labels") {
    auto sheet = makeSheet(makePrompt());
    CHECK(child<QPushButton>(*sheet, "decisionLeft")->text() == "Keep my savings");
    CHECK(child<QPushButton>(*sheet, "decisionRight")->text() == "Save less");
}

// Qt reads a lone "&" in a button's text as a hidden shortcut marker and drops it from the
// display ("&&" shows as one "&"). The same text is what VoiceOver reads.
namespace {
QString asQtDisplays(QString text) {
    text.replace(QStringLiteral("&&"), QStringLiteral("\x01"));  // an escaped ampersand
    text.remove(QLatin1Char('&'));                              // a lone one is swallowed
    text.replace(QLatin1Char('\x01'), QLatin1Char('&'));
    return text;
}
}  // namespace

TEST_CASE("button labels containing an ampersand display and read exactly as given") {
    DecisionPrompt p = makePrompt();
    p.leftLabel = "Raise Rent & utilities";
    p.rightLabel = "Raise Health & wellness";
    auto sheet = makeSheet(p);
    QPushButton *left = child<QPushButton>(*sheet, "decisionLeft");
    QPushButton *right = child<QPushButton>(*sheet, "decisionRight");
    CHECK(asQtDisplays(left->text()) == p.leftLabel);
    CHECK(asQtDisplays(right->text()) == p.rightLabel);
    CHECK(left->accessibleName() == p.leftLabel);
    CHECK(right->accessibleName() == p.rightLabel);
}

TEST_CASE("clicking each button reports its choice exactly once") {
    auto sheet = makeSheet(makePrompt());
    std::vector<DecisionChoice> got;
    sheet->onChoice = [&](DecisionChoice c) { got.push_back(c); };

    child<QPushButton>(*sheet, "decisionLeft")->click();
    REQUIRE(got.size() == 1);
    CHECK(got[0] == DecisionChoice::Left);

    child<QPushButton>(*sheet, "decisionRight")->click();
    REQUIRE(got.size() == 2);
    CHECK(got[1] == DecisionChoice::Right);

    child<QAbstractButton>(*sheet, "decisionClose")->click();
    REQUIRE(got.size() == 3);
    CHECK(got[2] == DecisionChoice::Dismiss);
}

TEST_CASE("the change line is marked negative only when the after amount is negative") {
    auto positive = makeSheet(makePrompt(false));
    auto negative = makeSheet(makePrompt(true));
    CHECK_FALSE(child<QLabel>(*positive, "decisionChange")->property("negative").toBool());
    CHECK(child<QLabel>(*negative, "decisionChange")->property("negative").toBool());
}

TEST_CASE("the negative change line is drawn in a different color") {
    for (bool dark : {false, true}) {
        CAPTURE(dark);
        auto positive = makeSheet(makePrompt(false), dark);
        auto negative = makeSheet(makePrompt(true), dark);
        positive->resize(347, 200);
        negative->resize(347, 200);
        QLabel *a = child<QLabel>(*positive, "decisionChange");
        QLabel *b = child<QLabel>(*negative, "decisionChange");
        // Same text, same size; only the flag differs, so any pixel difference is color.
        const QImage ia = a->grab().toImage();
        const QImage ib = b->grab().toImage();
        REQUIRE(ia.size() == ib.size());
        CHECK(ia != ib);
    }
}

TEST_CASE("both choice buttons are at least 44 px tall") {
    auto sheet = makeSheet(makePrompt());
    layoutAt347(*sheet);
    CHECK(child<QPushButton>(*sheet, "decisionLeft")->height() >= 44);
    CHECK(child<QPushButton>(*sheet, "decisionRight")->height() >= 44);
}

TEST_CASE("the longest labels fit unclipped on one row at 347 px") {
    const std::vector<std::pair<QString, QString>> pairs = {
        {"Cover from savings", "Leave it over"},
        {"Keep my savings", "Save less"},
        {"Raise Rent & utilities", "Raise Health & wellness"}};
    for (const auto &pair : pairs) {
        const QString left = pair.first;
        const QString right = pair.second;
        CAPTURE(left.toStdString());
        DecisionPrompt p = makePrompt();
        p.leftLabel = left;
        p.rightLabel = right;
        auto sheet = makeSheet(p);
        layoutAt347(*sheet);
        QPushButton *l = child<QPushButton>(*sheet, "decisionLeft");
        QPushButton *r = child<QPushButton>(*sheet, "decisionRight");
        CHECK(l->width() >= l->sizeHint().width());
        CHECK(r->width() >= r->sizeHint().width());
        CHECK(yIn(*sheet, l) == yIn(*sheet, r));
    }
}

TEST_CASE("the title, the change and the reason are readable in that order") {
    auto sheet = makeSheet(makePrompt());
    layoutAt347(*sheet);
    QLabel *title = child<QLabel>(*sheet, "decisionTitle");
    QLabel *change = child<QLabel>(*sheet, "decisionChange");
    QLabel *reason = child<QLabel>(*sheet, "decisionReason");
    for (QLabel *label : {title, change, reason})
        CHECK((!label->accessibleName().isEmpty() || !label->text().isEmpty()));
    CHECK(yIn(*sheet, title) < yIn(*sheet, change));
    CHECK(yIn(*sheet, change) < yIn(*sheet, reason));
}

TEST_CASE("dark mode changes how the sheet is drawn") {
    auto light = makeSheet(makePrompt(), false);
    auto dark = makeSheet(makePrompt(), true);
    light->resize(347, 220);
    dark->resize(347, 220);
    CHECK(light->grab().toImage() != dark->grab().toImage());
    // The background specifically: a pixel in the margin corner.
    CHECK(light->grab().toImage().pixelColor(2, 2) != dark->grab().toImage().pixelColor(2, 2));
}
