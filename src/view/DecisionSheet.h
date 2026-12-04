#pragma once

// The decision sheet's form: what a change would cost, said before it is saved, with two
// choices. BudgetView docks it in an ExpenseSheet. It needs only QtWidgets and the display
// types, so the view tests can check it without the app.

#include "BudgetDisplay.h"

#include <QWidget>

#include <functional>

class QLabel;
class QPushButton;

class DecisionSheet : public QWidget {
public:
    explicit DecisionSheet(QWidget *parent = nullptr);

    void setPrompt(const DecisionPrompt &prompt);
    // The app passes its current appearance; the sheet draws its own card and text colors.
    void setDark(bool dark);

    // Left, Right, or Dismiss for ✕.
    std::function<void(DecisionChoice)> onChoice;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void showChange();
    void choose(DecisionChoice choice);

    DecisionPrompt prompt_;
    bool dark_ = false;
    QLabel *title_;
    QLabel *beforeLabel_;
    QLabel *change_;
    QLabel *reason_;
    QPushButton *left_;
    QPushButton *right_;
    QPushButton *close_;
};
