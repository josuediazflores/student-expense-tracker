// The in-app question sheet that replaces QMessageBox. Checked offscreen through the objectNames
// the widget promises; never exec()/ask() (they block), only show()/click()/processEvents.
#include "doctest.h"

#include "view/AskSheet.h"
#include "view/ThemeTokens.h"

#include <QApplication>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QVariant>
#include <QWidget>

#include <memory>

namespace {
using Role = AskSheet::Role;

struct Fixture {
    QWidget parent;
    std::unique_ptr<AskSheet> sheet;
    Fixture(const QString &title = "Delete this budget?", const QString &message = "It cannot be undone.",
            const QString &detail = {}, bool dark = false) {
        parent.resize(375, 812);
        parent.show();
        sheet = std::make_unique<AskSheet>(&parent, title, message, detail);
        sheet->setDark(dark);
    }
    void open() {
        sheet->show();
        QApplication::processEvents();
    }
    template <class T> T *child(const char *name) {
        T *c = sheet->findChild<T *>(name);
        REQUIRE(c != nullptr);
        return c;
    }
};

int yIn(QWidget &sheet, QWidget *w) { return w->mapTo(&sheet, QPoint(0, 0)).y(); }
int xIn(QWidget &sheet, QWidget *w) { return w->mapTo(&sheet, QPoint(0, 0)).x(); }

void clickAt(QWidget *w, QPoint pos) {
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(pos), QPointF(w->mapToGlobal(pos)),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(pos), QPointF(w->mapToGlobal(pos)),
                        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w, &release);
    QApplication::processEvents();
}

void pressKey(QWidget *w, int key) {
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
    QApplication::sendEvent(w, &press);
    QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier);
    QApplication::sendEvent(w, &release);
    QApplication::processEvents();
}
}  // namespace

TEST_CASE("the sheet shows the title and hides empty message and detail labels") {
    Fixture f("Delete Groceries?", {}, {});
    f.open();
    CHECK(f.sheet->objectName() == "askSheet");
    CHECK(f.child<QLabel>("askSheetTitle")->text() == "Delete Groceries?");
    CHECK_FALSE(f.child<QLabel>("askSheetMessage")->isVisible());
    CHECK_FALSE(f.child<QLabel>("askSheetDetail")->isVisible());

    Fixture g("Title", "Some message", "Some detail");
    g.open();
    CHECK(g.child<QLabel>("askSheetMessage")->text() == "Some message");
    CHECK(g.child<QLabel>("askSheetDetail")->text() == "Some detail");
    CHECK(g.child<QLabel>("askSheetMessage")->isVisible());
    CHECK(g.child<QLabel>("askSheetDetail")->isVisible());
}

TEST_CASE("the sheet is a frameless translucent window covering the parent window") {
    Fixture f;
    f.open();
    CHECK(f.sheet->windowFlags().testFlag(Qt::FramelessWindowHint));
    CHECK(f.sheet->testAttribute(Qt::WA_TranslucentBackground));
    CHECK(f.sheet->size() == f.parent.window()->size());
}

TEST_CASE("the card sits at the bottom, inset 14 px at 375 px wide") {
    Fixture f;
    f.sheet->addChoice("Cancel", Role::Cancel);
    f.sheet->addChoice("Delete", Role::Destructive);
    f.open();
    QWidget *card = f.child<QWidget>("askSheetCard");
    const QPoint topLeft = card->mapTo(f.sheet.get(), QPoint(0, 0));
    CHECK(topLeft.x() == 14);
    CHECK(card->width() == f.sheet->width() - 28);
    CHECK(card->width() <= 460);
    CHECK(f.sheet->height() - (topLeft.y() + card->height()) == 14);
}

TEST_CASE("the card is painted in the theme card color, light and dark") {
    QColor seen[2];
    for (bool dark : {false, true}) {
        CAPTURE(dark);
        Fixture f("Title", "Message", {}, dark);
        f.sheet->addChoice("OK", Role::Primary);
        f.open();
        QWidget *card = f.child<QWidget>("askSheetCard");
        const QImage img = card->grab().toImage();
        REQUIRE(img.height() > 0);
        const QColor px = img.pixelColor(6, card->height() / 2);
        CHECK(px == Theme::cardColor(dark));
        seen[dark ? 1 : 0] = px;
    }
    CHECK(seen[0] != seen[1]);
}

TEST_CASE("every choice is at least 44 px tall and carries its role property") {
    Fixture f;
    QPushButton *cancel = f.sheet->addChoice("Cancel", Role::Cancel);
    QPushButton *plain = f.sheet->addChoice("Later", Role::Plain);
    QPushButton *primary = f.sheet->addChoice("Save", Role::Primary);
    QPushButton *destructive = f.sheet->addChoice("Delete", Role::Destructive);
    f.open();
    for (QPushButton *b : {cancel, plain, primary, destructive}) {
        CHECK(b->objectName() == "askChoice");
        CHECK(b->minimumHeight() >= 44);
        CHECK(b->height() >= 44);
    }
    CHECK(primary->property("primary").toBool());
    CHECK(destructive->property("destructive").toBool());
    CHECK_FALSE(cancel->property("primary").toBool());
    CHECK_FALSE(cancel->property("destructive").toBool());
    CHECK_FALSE(plain->property("primary").toBool());
    CHECK_FALSE(plain->property("destructive").toBool());
}

TEST_CASE("two choices share a row with Cancel on the left") {
    Fixture f;
    // Added in the opposite order on purpose: the Cancel-role choice still goes left.
    QPushButton *ok = f.sheet->addChoice("Delete", Role::Destructive);
    QPushButton *cancel = f.sheet->addChoice("Cancel", Role::Cancel);
    f.open();
    CHECK(yIn(*f.sheet, ok) == yIn(*f.sheet, cancel));
    CHECK(xIn(*f.sheet, cancel) < xIn(*f.sheet, ok));
}

TEST_CASE("three choices stack full width with Cancel last") {
    Fixture f;
    QPushButton *cancel = f.sheet->addChoice("Cancel", Role::Cancel);
    QPushButton *a = f.sheet->addChoice("Keep both", Role::Plain);
    QPushButton *b = f.sheet->addChoice("Replace", Role::Primary);
    f.open();
    CHECK(yIn(*f.sheet, a) != yIn(*f.sheet, b));
    CHECK(yIn(*f.sheet, a) < yIn(*f.sheet, cancel));
    CHECK(yIn(*f.sheet, b) < yIn(*f.sheet, cancel));
    CHECK(a->width() == b->width());
    CHECK(a->width() == cancel->width());
}

TEST_CASE("clicking a non-cancel choice accepts and reports that choice") {
    Fixture f;
    f.sheet->addChoice("Cancel", Role::Cancel);
    QPushButton *del = f.sheet->addChoice("Delete", Role::Destructive);
    f.open();
    del->click();
    QApplication::processEvents();
    CHECK(f.sheet->result() == QDialog::Accepted);
    CHECK(f.sheet->clickedChoice() == del);
    CHECK_FALSE(f.sheet->isVisible());
}

TEST_CASE("clicking the cancel choice rejects and still reports that choice") {
    Fixture f;
    QPushButton *cancel = f.sheet->addChoice("Cancel", Role::Cancel);
    f.sheet->addChoice("Delete", Role::Destructive);
    f.open();
    cancel->click();
    QApplication::processEvents();
    CHECK(f.sheet->result() == QDialog::Rejected);
    CHECK(f.sheet->clickedChoice() == cancel);
    CHECK_FALSE(f.sheet->isVisible());
}

TEST_CASE("Escape rejects with no clicked choice") {
    Fixture f;
    f.sheet->addChoice("Cancel", Role::Cancel);
    f.sheet->addChoice("Delete", Role::Destructive);
    f.open();
    pressKey(f.sheet.get(), Qt::Key_Escape);
    CHECK(f.sheet->result() == QDialog::Rejected);
    CHECK(f.sheet->clickedChoice() == nullptr);
    CHECK_FALSE(f.sheet->isVisible());
}

TEST_CASE("a click on the dimmed area rejects with no clicked choice") {
    Fixture f;
    f.sheet->addChoice("Cancel", Role::Cancel);
    f.sheet->addChoice("Delete", Role::Destructive);
    f.open();
    clickAt(f.sheet.get(), QPoint(5, 5));
    CHECK(f.sheet->result() == QDialog::Rejected);
    CHECK(f.sheet->clickedChoice() == nullptr);
    CHECK_FALSE(f.sheet->isVisible());
}

TEST_CASE("a click inside the card does not dismiss the sheet") {
    Fixture f("Title", "Message");
    f.sheet->addChoice("OK", Role::Primary);
    f.open();
    QWidget *card = f.child<QWidget>("askSheetCard");
    clickAt(f.sheet.get(), card->mapTo(f.sheet.get(), QPoint(6, 6)));
    CHECK(f.sheet->isVisible());
}

TEST_CASE("the default choice has focus and Return clicks it") {
    Fixture f;
    f.sheet->addChoice("Cancel", Role::Cancel);
    QPushButton *save = f.sheet->addChoice("Save", Role::Primary);
    f.sheet->setDefaultChoice(save);
    f.open();
    CHECK(save->hasFocus());
    pressKey(save, Qt::Key_Return);
    CHECK(f.sheet->result() == QDialog::Accepted);
    CHECK(f.sheet->clickedChoice() == save);
}

TEST_CASE("added content sits between the message and the first choice") {
    Fixture f("Tag this expense", "Pick a name for the tag.");
    auto *edit = new QLineEdit;
    f.sheet->addContent(edit);
    QPushButton *cancel = f.sheet->addChoice("Cancel", Role::Cancel);
    QPushButton *save = f.sheet->addChoice("Save", Role::Primary);
    f.open();
    QLabel *message = f.child<QLabel>("askSheetMessage");
    CHECK(edit->isVisible());
    CHECK(yIn(*f.sheet, message) < yIn(*f.sheet, edit));
    CHECK(yIn(*f.sheet, edit) < yIn(*f.sheet, save));
    CHECK(yIn(*f.sheet, edit) < yIn(*f.sheet, cancel));
    CHECK(f.child<QWidget>("askSheetCard")->isAncestorOf(edit));
}

TEST_CASE("a 300 character message wraps and keeps the card and choices intact") {
    const QString longText = QString("word ").repeated(60).trimmed();  // 299 chars
    REQUIRE(longText.size() >= 290);
    Fixture shortF("Title", "One line.");
    shortF.sheet->addChoice("Cancel", Role::Cancel);
    shortF.sheet->addChoice("Delete", Role::Destructive);
    shortF.open();
    const int shortCardWidth = shortF.child<QWidget>("askSheetCard")->width();
    const int oneLine = shortF.child<QLabel>("askSheetMessage")->height();

    Fixture f("Title", longText);
    QPushButton *a = f.sheet->addChoice("Cancel", Role::Cancel);
    QPushButton *b = f.sheet->addChoice("Delete everything", Role::Destructive);
    f.open();
    CHECK(f.child<QLabel>("askSheetMessage")->height() > oneLine);
    CHECK(f.child<QWidget>("askSheetCard")->width() == shortCardWidth);
    for (QPushButton *btn : {a, b}) CHECK(btn->width() >= btn->sizeHint().width());
}
