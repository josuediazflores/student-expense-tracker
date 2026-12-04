#pragma once

// The sheet that slides up to log or edit an expense.

#include "Theme.h"

// A sheet that slides up from the bottom over the pages: the expense form, the first-run
// income setup, and the Transactions sheets (filters, rules, editing) all use it.
class ExpenseSheet : public QWidget {
public:
    ExpenseSheet(QWidget *background, QWidget *form, QWidget *parent,
                 const QString &accessibleName = QStringLiteral("Log an expense"))
        : QWidget(parent), background_(background), panel_(new QScrollArea(this)), form_(form) {
        setObjectName(QStringLiteral("expenseSheet"));
        setAccessibleName(accessibleName);
        panel_->setObjectName(QStringLiteral("expenseSheetPanel"));
        panel_->setWidgetResizable(true);
        panel_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        panel_->setWidget(form_);
        hide();

        connect(&slide_, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
            progress_ = value.toReal();
            positionPanel();
        });
        connect(&slide_, &QVariantAnimation::finished, this, [this] {
            if (closing_) finishDismissal();
        });
        auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
        escape->setContext(Qt::WidgetWithChildrenShortcut);
        connect(escape, &QShortcut::activated, this, &ExpenseSheet::requestDismiss);
    }

    // Runs instead of a plain dismiss when the student presses Escape or clicks outside the
    // sheet, so a sheet can treat closing as an answer.
    void setDismissHandler(std::function<void()> handler) { dismissHandler_ = std::move(handler); }

    void requestDismiss() {
        if (!acceptsInput()) return;
        if (dismissHandler_) dismissHandler_();
        else dismiss();
    }

    bool acceptsInput() const { return isVisible() && !closing_; }

    // Covers the window below its header, where the pages are. The window calls it again
    // when it is resized.
    void dock() {
        QRect bounds = parentWidget()->rect();
        bounds.setTop(background_->y());
        setGeometry(bounds);
    }

    void open(QWidget *source, QWidget *firstField) {
        if (isVisible()) return;
        dock();
        source_ = source;
        closing_ = false;
        progress_ = 0;
        panel_->setEnabled(true);
        positionPanel();
        raise();
        show();
        background_->setEnabled(false);
        firstField->setFocus();
        animateTo(1);
    }

    // Where the focus goes when the sheet has closed, in place of the control that opened it:
    // a save can rebuild or hide that control while the sheet is still open.
    void setReturnFocus(QWidget *widget) { source_ = widget; }

    void dismiss() {
        if (!acceptsInput()) return;
        closing_ = true;
        panel_->setEnabled(false);
        animateTo(0);
    }

    void positionPanel() {
        constexpr int inset = 14;
        const int panelWidth = qMax(0, qMin(460, width() - 2 * inset));
        const int desiredHeight = form_->layout()->hasHeightForWidth()
            ? form_->layout()->totalHeightForWidth(panelWidth - 2) : form_->sizeHint().height();
        const int panelHeight = qMax(0, qMin(height() - 2 * inset, desiredHeight + 2));
        const int distance = panelHeight + inset;
        const QRect bounds((width() - panelWidth) / 2, height() - qRound(progress_ * distance),
                           panelWidth, panelHeight);
        const bool sizeChanged = bounds.size() != panel_->size();
        panel_->setGeometry(bounds);
        if (sizeChanged) {
            // The scroll area's child viewport also needs to be clipped to the rounded panel.
            QPainterPath outline;
            outline.addRoundedRect(QRectF(panel_->rect()), kSheetRadius, kSheetRadius);
            panel_->setMask(QRegion(outline.toFillPolygon().toPolygon()));
        }
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(0, 0, 0, qRound(102 * progress_)));
    }

    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        positionPanel();
    }

    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && !panel_->geometry().contains(event->pos()))
            requestDismiss();
        event->accept();
    }

private:
    void animateTo(qreal position) {
        slide_.stop();
        if (!settings_.value(kAnimateTabChanges, true).toBool() || !allowsNavigationAnimation(*this)) {
            progress_ = position;
            positionPanel();
            if (closing_) finishDismissal();
            return;
        }
        slide_.setStartValue(progress_);
        slide_.setEndValue(position);
        slide_.setEasingCurve(closing_ ? QEasingCurve::OutCubic : QEasingCurve::InOutSine);
        slide_.setDuration(closing_ ? 150 : 450);
        slide_.start();
    }

    void finishDismissal() {
        hide();
        background_->setEnabled(true);
        if (source_) source_->setFocus();
        source_.clear();
    }

    QSettings settings_ = navigationSettings();
    QWidget *background_;
    QScrollArea *panel_;
    QWidget *form_;
    QPointer<QWidget> source_;
    std::function<void()> dismissHandler_;
    QVariantAnimation slide_;
    qreal progress_ = 0;
    bool closing_ = false;
};
