#pragma once

// One expense: its name and amount, category, tags and note, with Rename, Edit, Create rule
// and Delete. It replaces the old expense editor.

#include "Theme.h"

#include <QPlainTextEdit>

class BudgetPageStack;
class ExpenseSheet;
class RulesPage;

class TransactionDetailPage : public QWidget {
public:
    // listFocus names the control on the list to focus when the page closes: the rebuilt
    // row with that shownRow, or the list itself.
    TransactionDetailPage(BudgetController &controller, BudgetPageStack *pages, QWidget *mainPage,
                          BudgetView *sheetHost, RulesPage *rules,
                          std::function<QWidget *(int shownRow)> listFocus);

    // Back returns to the Transactions list, or to returnTo when another page opened this one.
    void open(const TransactionRow &row, QWidget *returnTo = nullptr);
    // The screen was refreshed. Unless this page's own save did it, a delete or another
    // change may have moved the rows, so the page goes back to the list.
    void screenChanged();
    // True when the page or one of its sheets is showing and took the message.
    bool showMessage(const QString &text, bool isError);
    QList<ExpenseSheet *> sheets() const;

private:
    void goBack();
    // Fills the page from the expense at row.shownRow; false when there is none.
    bool load(const TransactionRow &row, bool freshNote);
    // Runs one of the page's own saves. Its refresh keeps the page open, and the page then
    // shows the saved expense.
    bool saveOwn(const std::function<bool()> &change);
    // afterDecision runs instead of focusing the category when a decision saves the change.
    bool saveFields(QString category, QStringList tags, QString name, QString note,
                    std::function<void()> afterDecision = {});
    void fillCategoryPicker();
    void changeCategory();
    void rebuildTags();
    QWidget *makeTagPill(const QString &tag);
    void startRename();
    void finishRename(bool save);
    QWidget *makeEditForm();
    QWidget *makeOfferForm();
    void openEditSheet(QWidget *source);
    void saveEdit();
    void addRuleFromOffer();

    BudgetController &controller_;
    // sheetHost: the window, which also shows any decision an update asks.
    BudgetView *view_;
    BudgetPageStack *pages_;
    QWidget *mainPage_;
    QWidget *returnPage_;
    RulesPage *rules_;
    std::function<QWidget *(int shownRow)> listFocus_;
    int row_ = -1;
    ExpenseForm form_;
    bool savingOwn_ = false;

    QPushButton *back_;
    QScrollArea *scroll_;
    QLabel *title_;
    QWidget *renameRow_;
    QLineEdit *renameEdit_;
    QLabel *amount_;
    QLabel *date_;
    QLabel *feedback_;
    QComboBox *category_;
    int pickerSize_;  // the picker's own entries, before a stored category is added
    QWidget *tagContents_;
    QHBoxLayout *tagLayout_;
    QPlainTextEdit *note_;
    QLabel *noteCount_;
    QPushButton *saveNote_;
    QString savedNote_;
    QPushButton *rename_;
    QWidget *subscriptionBox_;  // shown only for a charge of an active subscription

    ExpenseSheet *editSheet_;
    QLineEdit *editAmount_;
    QDateEdit *editDate_;
    QWidget *editWallet_;  // Points · Dining Plus, for a Dining points expense
    QPushButton *editWalletPoints_;
    QPushButton *editWalletPlus_;
    QLabel *editFeedback_;

    ExpenseSheet *offerSheet_;
    QLabel *offerQuestion_;
    QPushButton *offerAlways_;
    QString offerName_;
    QString offerCategory_;
};
