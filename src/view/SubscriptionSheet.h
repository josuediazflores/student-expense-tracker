#pragma once

// The sheet that adds a subscription or edits one from the Budgets tab's Subscriptions card.
// It passes the text exactly as typed; the controller parses and checks it. It docks like the
// expense sheet and uses only the app's rounded controls.

#include "Theme.h"

class BudgetView;
class ExpenseSheet;

class SubscriptionSheet : public QObject {
public:
    // The sheet covers background below the window's header. A save that worked sends its
    // message to pageMessage.
    SubscriptionSheet(BudgetController &controller, QWidget *background, BudgetView *host,
                      std::function<void(const QString &text, bool isError)> pageMessage);

    void openAdd(QWidget *source);
    // row counts as the Subscriptions card lists them.
    void openEdit(QWidget *source, int row);
    // Shows a controller message in the open sheet; false when none is open.
    bool showMessage(const QString &text, bool isError);
    QList<ExpenseSheet *> sheets() const;
    // The card's row for the subscription named like this (ignoring case), or -1. Rows reorder
    // when a charge posts, so a row number held across a question can point at another one.
    static int rowNamed(const BudgetController &controller, const QString &name);

private:
    QWidget *buildForm();
    void open(QWidget *source, int row);
    void save();
    void askCancel();
    // The message for a subscription that is no longer where the sheet found it.
    void showChanged();
    // A call that worked closes the sheet and moves its message to the page; otherwise the
    // sheet stays open with the message.
    void closeIfDone(bool done);

    BudgetController &controller_;
    BudgetView *host_;
    std::function<void(const QString &, bool)> pageMessage_;

    ExpenseSheet *sheet_ = nullptr;
    QLabel *title_ = nullptr;
    QLineEdit *name_ = nullptr;
    QLineEdit *amount_ = nullptr;
    QLineEdit *day_ = nullptr;
    QComboBox *category_ = nullptr;
    QLabel *feedback_ = nullptr;
    QPushButton *cancelSubscription_ = nullptr;
    int editing_ = -1;  // the card's row being edited, or -1 for a new subscription
    QString editingName_;  // the saved name, for the question; the field may have changed
};
