#pragma once

// The stack of full-screen pages that fade between each other.

#include "Theme.h"

class BudgetPageStack : public QStackedWidget {
public:
    BudgetPageStack() : outgoing_(new QLabel(this)), opacity_(new QGraphicsOpacityEffect(outgoing_)) {
        outgoing_->setObjectName(QStringLiteral("budgetPageFade"));
        outgoing_->setAttribute(Qt::WA_TransparentForMouseEvents);
        outgoing_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        outgoing_->setGraphicsEffect(opacity_);
        outgoing_->hide();

        fade_.setStartValue(1.0);
        fade_.setEndValue(0.0);
        fade_.setEasingCurve(QEasingCurve::OutQuad);
        connect(&fade_, &QVariantAnimation::valueChanged, opacity_, [this](const QVariant &value) {
            opacity_->setOpacity(value.toReal());
        });
        connect(&fade_, &QVariantAnimation::finished, this, &BudgetPageStack::stopFade);
    }

    void showPage(QWidget *page, int duration = kNavigationFadeDuration) {
        if (page == currentWidget()) return;

        QPixmap frame;
        if (isVisible() && settings_.value(kAnimateTabChanges, true).toBool() &&
            allowsNavigationAnimation(*this)) {
            // Capture the visible blend when Back is pressed partway through a fade.
            frame = grab();
        }
        stopFade();
        setCurrentWidget(page);
        if (frame.isNull()) return;

        outgoing_->setGeometry(rect());
        outgoing_->setPixmap(frame);
        opacity_->setOpacity(1.0);
        outgoing_->raise();
        outgoing_->show();
        fade_.setDuration(duration);
        fade_.start();
    }

protected:
    bool event(QEvent *event) override {
        switch (event->type()) {
        case QEvent::Hide:
        case QEvent::Resize:
        case QEvent::StyleChange:
        case QEvent::PaletteChange:
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        case QEvent::DevicePixelRatioChange:
#endif
            stopFade();
            break;
        default:
            break;
        }
        return QStackedWidget::event(event);
    }

private:
    void stopFade() {
        fade_.stop();
        outgoing_->hide();
        outgoing_->clear();
    }

    QSettings settings_ = navigationSettings();
    QLabel *outgoing_;
    QGraphicsOpacityEffect *opacity_;
    QVariantAnimation fade_;
};
