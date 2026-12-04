#pragma once

// The AI spending plan, as a rounded card at the bottom of the window over a dimmed background,
// like AskSheet. It never sees the controller: its data and its apply action come through
// SpendingPlanSheetHooks, so the view tests can drive it with a fake client offscreen.

#include "AnthropicClient.h"
#include "SpendingAdvisor.h"

#include <QDialog>
#include <QVector>

#include <functional>

class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QVBoxLayout;
class QWidget;

struct SpendingPlanSheetHooks {
    std::function<AdvisorInput()> input;                 // the data to send
    std::function<int(const SpendingPlan &)> apply;      // returns how many budgets were set
};

class SpendingPlanSheet : public QDialog {
public:
    enum class State { NeedsKey, Idle, Loading, Result, Error, Confirm, Applied };
    SpendingPlanSheet(QWidget *parent, PlanClient &client, ApiKeyStore &keys,
                      SpendingPlanSheetHooks hooks);
    ~SpendingPlanSheet() override;
    State state() const { return state_; }
    void setDark(bool dark);
    // Cancels a request in flight (also on close/reject).
    void done(int result) override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    void setState(State state);
    void saveKey();
    void removeKey();
    void makePlan();
    void cancelRequest();
    void showReply(const PlanResult &result);
    void showError(const QString &sentence);
    void fillResult();
    void fillConfirm();
    void apply();
    QPushButton *addButton(const QString &name, const QString &text, bool primary);
    void paintCard();
    void coverParentWindow();
    void positionCard();
    QRect cardRect() const;

    PlanClient &client_;
    ApiKeyStore &keys_;
    SpendingPlanSheetHooks hooks_;
    State state_ = State::Idle;
    bool dark_ = false;
    AdvisorInput input_;  // what the last request sent, for the confirm view's old budgets
    SpendingPlan plan_;

    QWidget *card_;
    QScrollArea *scroll_;
    QWidget *body_;
    QWidget *intro_;
    QWidget *keyPage_;
    QLineEdit *keyField_;
    QLabel *keyError_;
    QWidget *keyRow_;  // which key is in use, and Remove key
    QLabel *keyNote_;
    QPushButton *removeKey_;
    QWidget *loadingPage_;
    QWidget *spinner_;
    QWidget *resultPage_;
    QLabel *weekLeft_;
    QLabel *summary_;
    QLabel *rowsHeading_;
    QVBoxLayout *rows_;
    QWidget *errorPage_;
    QLabel *error_;
    QWidget *confirmPage_;
    QLabel *confirmHeading_;
    QVBoxLayout *changes_;
    QWidget *appliedPage_;
    QLabel *appliedText_;
    QLabel *appliedDetail_;
    QVector<QWidget *> glyphs_;  // the category tiles, repainted on a light/dark switch

    QPushButton *close_;
    QPushButton *cancel_;
    QPushButton *back_;
    QPushButton *saveKey_;
    QPushButton *get_;
    QPushButton *apply_;
    QPushButton *retry_;
    QPushButton *confirm_;
    QPushButton *done_;
};
