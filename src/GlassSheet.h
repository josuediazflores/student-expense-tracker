// Author: Huy Tran
#pragma once

#include <QPoint>
#include <QPointer>
#include <QString>
#include <QVector>

class QAbstractButton;
class QBoxLayout;
class QEventLoop;
class QLabel;
class QPushButton;
class QScrollArea;
class QVBoxLayout;
class QVariantAnimation;
class QWidget;

namespace GlassSheetDetail {
class Backdrop;
class Panel;
}  // namespace GlassSheetDetail

// A modal sheet drawn inside the window, in place of a native dialog window. The window
// behind it is blurred and dimmed once, and a frosted panel with continuous corners fades
// and rises in on top (docs/design-briefs/rounded-glass-ui/brief.md, A1, A6 to A8, E3).
//
// It is used like QMessageBox or QDialog: build it on the stack, add content and buttons,
// then call exec(), which returns once the sheet has closed. While it is open, everything
// behind it is disabled, so Tab stays inside the sheet. Escape, a click on the dimmed
// backdrop and the escape button all cancel; Return clicks the default button.
class GlassSheet {
public:
    enum Result { Rejected, Accepted };
    enum ButtonRole { Normal, Primary, Destructive };

    // bottomSheet docks the panel to the bottom edge at full width with only its top corners
    // rounded, for the phone-width view.
    GlassSheet(QWidget *window, const QString &title, bool bottomSheet);
    ~GlassSheet();
    GlassSheet(const GlassSheet &) = delete;
    GlassSheet &operator=(const GlassSheet &) = delete;

    void setText(const QString &text);
    // Extra content, placed between the text and the buttons.
    QVBoxLayout *contentLayout() const { return content_; }
    // closes = false leaves the click to the caller, which then calls accept() or reject().
    QPushButton *addButton(const QString &text, ButtonRole role = Normal, bool closes = true);
    void setDefaultButton(QPushButton *button) { default_ = button; }
    void setEscapeButton(QPushButton *button) { escape_ = button; }
    void setInitialFocus(QWidget *widget) { initialFocus_ = widget; }
    // The panel, for parenting widgets the caller builds.
    QWidget *panel() const;

    // Returns the button that closed the sheet, or nullptr when it closed another way.
    QAbstractButton *exec();
    void accept() { finish(Accepted); }
    void reject();
    Result result() const { return result_; }

private:
    friend class GlassSheetDetail::Backdrop;
    friend class GlassSheetDetail::Panel;

    void finish(Result result);
    void place();
    int sheetHeight(int width) const;
    void setProgress(double progress);
    void setBehindEnabled(bool enabled);
    void clickDefault();

    QPointer<QWidget> window_;
    bool bottomSheet_;
    GlassSheetDetail::Backdrop *backdrop_;
    GlassSheetDetail::Panel *panel_;
    QLabel *text_;
    QScrollArea *scroll_;
    QVBoxLayout *content_;
    QBoxLayout *buttons_;
    QVector<QPushButton *> buttonList_;
    QPointer<QPushButton> default_;
    QPointer<QPushButton> escape_;
    QPointer<QWidget> initialFocus_;
    QPointer<QWidget> previousFocus_;
    QVector<QPointer<QWidget>> disabled_;
    QVector<QPointer<QObject>> disabledActions_;
    QAbstractButton *clicked_ = nullptr;
    Result result_ = Rejected;
    QEventLoop *loop_ = nullptr;
    QVariantAnimation *animation_ = nullptr;
    double progress_ = 0.0;
    QPoint rest_;  // where the sheet sits once fully open
    bool reduceMotion_ = false;
    bool closing_ = false;
    bool rejecting_ = false;
};
