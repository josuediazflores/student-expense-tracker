#pragma once

// The Dining page's bottom sheets: Set up quarter, Update balance, Log purchase (which also
// edits an entry) and Add money. Each passes the text exactly as typed; the controller parses and
// checks it. They dock like the expense sheet and use only the app's rounded controls.

#include "Theme.h"

#include <QButtonGroup>

class BudgetView;
class ExpenseSheet;
class QGridLayout;

class DiningSheets : public QObject {
public:
    // The sheets cover background below the window's header; host is the window, which also
    // shows any decision a save asks. A save that worked sends its message to pageMessage.
    DiningSheets(BudgetController &controller, QWidget *background, BudgetView *host,
                 std::function<void(const QString &text, bool isError)> pageMessage);

    // editCurrent fills the form from the current quarter; otherwise from today's preset.
    void openSetup(QWidget *source, bool editCurrent);
    void openBalance(QWidget *source);
    void openPurchase(QWidget *source);
    // Edits the entry shown at row of the Recent card: a purchase, balance update or top-up.
    void openEntry(QWidget *source, int row);
    void openAddMoney(QWidget *source);
    // Shows a controller message in the open sheet; false when none is open.
    bool showMessage(const QString &text, bool isError);
    QList<ExpenseSheet *> sheets() const;

private:
    // One sheet and the line its messages show on.
    struct Sheet {
        ExpenseSheet *sheet = nullptr;
        QLabel *feedback = nullptr;
    };
    // The Resident and Dining Plus pills of a sheet.
    struct WalletPills {
        QWidget *row;
        QPushButton *resident;
        QPushButton *diningPlus;
    };

    QWidget *makeSetupForm();
    QWidget *makeBalanceForm();
    QWidget *makePurchaseForm();
    QWidget *makeAddMoneyForm();
    WalletPills makeWalletPills(const QString &prefix);
    void showPlans(const DiningSetupForm &form);
    void showPurchase(QWidget *source, int row);
    void showLoggedBalance();
    void syncPlaceChips();
    // Runs a controller call from a sheet: a save that worked closes the sheet and moves its
    // message to the page; otherwise the focus returns to field. With mayAsk, a decision the
    // call raises is answered the same way.
    void save(const Sheet &sheet, QWidget *field, bool mayAsk, const std::function<bool()> &call);
    void closeSaved(const Sheet &sheet);

    BudgetController &controller_;
    BudgetView *host_;
    std::function<void(const QString &, bool)> pageMessage_;

    Sheet setup_;
    QLabel *setupTitle_;
    QWidget *plansBox_;
    QGridLayout *plansLayout_;
    QButtonGroup *plans_;
    QLineEdit *name_;
    QDateEdit *start_;
    QDateEdit *end_;
    QLineEdit *points_;
    QLineEdit *carried_;
    QLineEdit *setAside_;
    int setupEditing_ = -1;
    QString plan_;

    Sheet balance_;
    QLineEdit *balanceAmount_;
    QDateEdit *balanceDate_;
    QLabel *balanceLogged_;
    WalletPills balanceWallet_;
    QString residentBalance_;
    QString diningPlusBalance_;

    Sheet purchase_;
    QLabel *purchaseTitle_;
    QLabel *purchaseAmountLabel_;
    QLineEdit *purchaseAmount_;
    QDateEdit *purchaseDate_;
    QWidget *placeBox_;
    QList<QPushButton *> placeChips_;
    QLineEdit *purchasePlace_;
    WalletPills purchaseWallet_;
    QPushButton *purchaseDelete_;
    int entryRow_ = -1;  // the Recent row being edited, or -1 for a new purchase
    DiningEntryType entryType_ = DiningEntryType::Purchase;

    Sheet addMoney_;
    QLineEdit *addMoneyAmount_;
    QDateEdit *addMoneyDate_;
};
