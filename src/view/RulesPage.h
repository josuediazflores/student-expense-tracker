#pragma once

// The Rules page: the student's own rules, in the order they are checked, and the built-in
// rules with a switch each. It also holds the Create rule sheet, which the transaction
// detail page opens too.

#include "Theme.h"

class BudgetPageStack;
class ExpenseSheet;

// Adds a rule; true when it was saved. The detail page passes its own, so the refresh its
// rule causes does not close it.
using SaveRule = std::function<bool(const QString &matchText, const QString &category,
                                    bool changeExisting)>;

// "Also change these 12 to Groceries?": true for Change them, false for Only new ones, and
// nothing when the student cancels.
std::optional<bool> askToChangeExisting(QWidget *parent, int count, const QString &category);

class RulesPage : public QWidget {
public:
    RulesPage(BudgetController &controller, BudgetPageStack *pages, QWidget *mainPage,
              QWidget *sheetHost);

    // Shows the page; source gets the focus back when it closes.
    void open(QWidget *source);
    // Rebuilds both lists from the controller.
    void refresh();
    // The Create rule sheet, its "Name contains" prefilled and its category picked when it
    // is one a rule may use (else the first). Once it saves and closes, its message moves to
    // feedback, on the page below the sheet.
    void openCreateRule(const QString &matchText, const QString &category, QWidget *source,
                        QLabel *feedback, SaveRule save);
    // True when the page or its sheet is showing and took the message.
    bool showMessage(const QString &text, bool isError);
    QList<ExpenseSheet *> sheets() const;

private:
    void goBack();
    // The visible control carrying this focusKey property, or null.
    QWidget *focusKeyWidget(const QString &key) const;
    QWidget *makeRuleForm();
    QWidget *makeUserRuleRow(int row, const RuleRow &rule, int count);
    QWidget *makeBuiltInRuleRow(const RuleRow &rule);
    QPushButton *makeRowButton(const QString &text, const QString &name,
                               const QString &accessibleName, const QString &focusKey);
    void openRuleSheet(const QString &title, const QString &matchText, const QString &category,
                       QWidget *source);
    void updatePreview();
    void saveRule();

    BudgetController &controller_;
    BudgetPageStack *pages_;
    QWidget *mainPage_;
    QPointer<QWidget> source_;
    QPushButton *back_;
    QLabel *feedback_;
    QVBoxLayout *userRows_;
    QLabel *userEmpty_;
    QVBoxLayout *builtInRows_;
    // The control to focus once the lists are rebuilt, so moving a rule or flipping a switch
    // keeps the keyboard where it was.
    QString pendingFocus_;

    ExpenseSheet *ruleSheet_;
    QLabel *ruleTitle_;
    QLineEdit *matchText_;
    QComboBox *ruleCategory_;
    QLabel *matchCount_;
    QVBoxLayout *matches_;
    QLabel *ruleMessage_;
    QPushButton *saveRule_;
    int editingRow_ = -1;  // the rule being edited, or -1 for a new one
    QString editingMatch_;
    SaveRule save_;
    QPointer<QLabel> returnFeedback_;
};
