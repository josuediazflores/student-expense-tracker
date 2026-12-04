#pragma once

// A question the app asks and waits for, shown as a rounded card at the bottom of the window
// over a dimmed background, in place of a native message box. It needs only QtWidgets, so
// the view tests can check it without the app.

#include <QDialog>
#include <QVariantAnimation>
#include <QVector>

#include <functional>

class QBoxLayout;
class QLabel;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

class AskSheet : public QDialog {
public:
    // Cancel closes without an answer; Primary is the accent button; Destructive is red text.
    enum class Role { Cancel, Plain, Primary, Destructive };

    AskSheet(QWidget *parent, const QString &title, const QString &message = {},
             const QString &detail = {});

    QPushButton *addChoice(const QString &label, Role role);
    // Sits between the message and the choices, such as a text field.
    void addContent(QWidget *widget);
    // Asked before a non-Cancel choice closes the sheet; false keeps it open, such as for a
    // name that fails validation.
    void setAcceptCheck(std::function<bool(QPushButton *)> check);
    // Focused when the sheet opens, and clicked by Enter or Return.
    void setDefaultChoice(QPushButton *choice);
    void setDark(bool dark);
    // Slides the card up like the expense sheet. Off by default.
    void setAnimated(bool animated);
    // nullptr after Escape, a click on the dimmed area, or reject().
    QPushButton *clickedChoice() const { return clicked_; }
    QPushButton *ask();

    void done(int result) override;
    QSize sizeHint() const override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    struct Choice {
        QPushButton *button;
        Role role;
    };

    void choose(QPushButton *button, Role role);
    void paintCard();
    void coverParentWindow();
    void arrangeChoices();
    void moveChoices(bool intoScroll);
    void positionCard();
    QRect cardRect() const;
    int cardHeightFor(int width) const;

    QWidget *card_;
    QScrollArea *scroll_;
    QWidget *body_;
    QLabel *title_;
    QLabel *message_;
    QLabel *detail_;
    QVBoxLayout *cardLayout_;
    QVBoxLayout *bodyLayout_;
    QVBoxLayout *content_;
    QBoxLayout *choiceLayout_;
    QVector<Choice> choices_;
    QPushButton *clicked_ = nullptr;
    QPushButton *default_ = nullptr;
    std::function<bool(QPushButton *)> acceptCheck_;
    QVariantAnimation slide_;
    qreal progress_ = 1;
    int closingResult_ = Rejected;
    bool dark_ = false;
    bool appDark_ = false;  // the app's appearance when last seen, to notice a switch
    bool animated_ = false;
    bool closing_ = false;
    bool stacked_ = false;
    bool choicesScroll_ = false;  // the choices sit in the scroll area under the question
    int arrangedChoices_ = 0;
};
