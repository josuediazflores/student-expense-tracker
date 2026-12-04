#pragma once

// Shared look and small helpers for every page: labels, buttons, forms, tables, the
// tab bar, and the colors. Inline so each page file can use them.

#include "BudgetView.h"

#include "AskSheet.h"
#include "ExpenseTagRules.h"
#include "ExpenseTagStrip.h"
#include "Motion.h"
#include "RoundedPopups.h"
#include "ThemeTokens.h"

#include <QApplication>
#include <QBitmap>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDateEdit>
#include <QDialog>
#include <QEvent>
#include <QFileDialog>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QHelpEvent>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QProgressBar>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QRegion>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QShortcut>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleHints>
#include <QStyleOptionTab>
#include <QStyleOptionToolButton>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QToolTip>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <utility>


const QString kDateFormat = QStringLiteral("MMM d, yyyy");
const QString kAppearance = QStringLiteral("appearance/colorScheme");
const QString kAlertThresholdPercent = QStringLiteral("alerts/thresholdPercent");

// The share of a category's budget at which Home warns, from Settings; a bad stored value is 80.
inline int alertThresholdPercent() {
    return validAlertPercent(
        navigationSettings().value(kAlertThresholdPercent, kDefaultAlertPercent).toInt());
}
constexpr int kNavigationFadeDuration = 140;
constexpr int kBudgetEntranceDuration = 280;
constexpr int kSheetRadius = Theme::kSheetRadius;


inline void applyColorScheme(const QString &mode) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0) && (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    const auto scheme = mode == "light" ? Qt::ColorScheme::Light
        : mode == "dark" ? Qt::ColorScheme::Dark : Qt::ColorScheme::Unknown;
    QApplication::styleHints()->setColorScheme(scheme);
#else
    if (mode != "light" && mode != "dark") {
        QApplication::setPalette(QPalette());
        return;
    }
    const bool dark = mode == "dark";
    const QColor window(dark ? "#1e1e1e" : "#ffffff");
    const QColor text(dark ? "#eeeeee" : "#202124");
    const QColor base(dark ? "#252528" : "#ffffff");
    const QColor button(dark ? "#303034" : "#f4f4f6");
    QPalette palette(button, window);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::AlternateBase, button);
    palette.setColor(QPalette::PlaceholderText, dark ? QColor("#afb3ba") : QColor("#5b6169"));
    const QColor accent("#0868df");
    palette.setColor(QPalette::Highlight, accent);
    palette.setColor(QPalette::HighlightedText, Qt::white);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    palette.setColor(QPalette::Accent, accent);
#endif
    palette.setColor(QPalette::Disabled, QPalette::Text, dark ? QColor("#888888") : QColor("#767676"));
    QApplication::setPalette(palette);
#endif
}

inline void setInlineMessage(QLabel *label, const QString &text, bool isError) {
    label->setProperty("error", isError);
    label->style()->unpolish(label);
    label->style()->polish(label);
    label->setText(text);
    label->setVisible(!text.isEmpty());
}

inline bool confirmDeletion(QWidget *parent, const QString &title, const QString &message,
                     const QString &buttonText, const QString &cancelText = QStringLiteral("Cancel")) {
    AskSheet sheet(parent, title, message);
    sheet.setAnimated(sheetsAnimate(*parent));
    // Added in the order they are drawn, so Tab moves from Cancel to the button on its right.
    sheet.setDefaultChoice(sheet.addChoice(cancelText, AskSheet::Role::Cancel));
    auto *remove = sheet.addChoice(buttonText, AskSheet::Role::Destructive);
    return sheet.ask() == remove;
}

// The question both places that cancel a subscription ask first; true when the student confirms.
inline bool confirmCancelSubscription(QWidget *parent, const QString &name) {
    return confirmDeletion(parent, QStringLiteral("Cancel %1?").arg(name),
                           QStringLiteral("No more charges will be added. Past charges stay in Expenses."),
                           QStringLiteral("Cancel subscription"), QStringLiteral("Keep it"));
}

// A rounded button that stays pressed, for choosing one of a few options (a plan, a wallet, a
// place) or switching a setting. The app stylesheet draws the pressed state.
inline QPushButton *makeChoicePill(const QString &text, const QString &objectName) {
    auto *pill = new QPushButton(text);
    pill->setObjectName(objectName);
    pill->setProperty("choicePill", true);
    pill->setCheckable(true);
    pill->setMinimumHeight(44);
    pill->setAutoDefault(false);
    return pill;
}

// A 44 x 44 round button with a one-character glyph, for the alert stepper and the dismiss
// button. The app stylesheet draws it.
inline QPushButton *makeRoundButton(const QString &glyph, const QString &objectName,
                                    const QString &accessibleName) {
    auto *button = new QPushButton(glyph);
    button->setObjectName(objectName);
    button->setProperty("roundButton", true);
    button->setFixedSize(44, 44);
    button->setAutoDefault(false);
    button->setAccessibleName(accessibleName);
    return button;
}

class CircularToolButton : public QToolButton {
public:
    using QToolButton::QToolButton;

protected:
    void paintEvent(QPaintEvent *) override {
        QStyleOptionToolButton chrome;
        initStyleOption(&chrome);
        chrome.icon = QIcon();
        chrome.text.clear();
        QPainter painter(this);
        style()->drawComplexControl(QStyle::CC_ToolButton, &chrome, &painter, this);

        // Align the visible symbol to the circle, independent of font baselines
        // and the transparent padding in a platform icon.
        const QPointF center = QRectF(rect()).center();
        if (!icon().isNull()) {
            const QPixmap glyph = icon().pixmap(iconSize(), devicePixelRatioF(),
                                                isEnabled() ? QIcon::Normal : QIcon::Disabled);
            const QRect ink = QRegion(glyph.mask()).boundingRect();
            const QRectF bounds(ink.isEmpty() ? glyph.rect() : ink);
            painter.drawPixmap(center - bounds.center() / glyph.devicePixelRatio(), glyph);
            return;
        }

        QPainterPath glyph;
        glyph.setFillRule(Qt::WindingFill);
        glyph.addText(QPointF(), font(), text());
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(center - glyph.boundingRect().center());
        painter.fillPath(glyph, palette().brush(QPalette::ButtonText));
    }
};

class NavigationTabBar : public QTabBar {
public:
    NavigationTabBar() {
        selectionFade_.setDuration(kNavigationFadeDuration);
        selectionFade_.setStartValue(1.0);
        selectionFade_.setEndValue(0.0);
        selectionFade_.setEasingCurve(QEasingCurve::OutQuad);
        connect(&selectionFade_, &QVariantAnimation::valueChanged, this, [this] { update(); });
        connect(&selectionFade_, &QVariantAnimation::finished, this, [this] {
            outgoingFrame_ = QImage();
            update();
        });
        connect(this, &QTabBar::currentChanged, this, &NavigationTabBar::fadeSelection);
        setExpanding(false);
        setMouseTracking(true);
    }

    void setSelectionFadeEnabled(bool enabled) {
        selectionFadeEnabled_ = enabled;
    }

    void setCapsuleColors(const QColor &surface, const QColor &border) {
        capsuleSurface_ = surface;
        capsuleBorder_ = border;
        update();
    }

    // selectedFill and selectedInk mark the open tab; ink and hoverFill the others.
    void setTabColors(const QColor &selectedFill, const QColor &selectedInk, const QColor &ink,
                      const QColor &hoverFill) {
        selectedFill_ = selectedFill;
        selectedInk_ = selectedInk;
        ink_ = ink;
        hoverFill_ = hoverFill;
        update();
    }

    // On a phone the bar spans the window, and the tabs share its width (tabSizeHint).
    QSize sizeHint() const override {
        QSize hint = QTabBar::sizeHint();
        if (parentWidget()) hint.setWidth(qMax(hint.width(), parentWidget()->width()));
        return hint;
    }

    QToolButton *addExpenseButton(int slot) {
        expenseSlot_ = slot;
        auto *button = new CircularToolButton(this);
        button->setObjectName(QStringLiteral("quickExpenseButton"));
        button->setText(QStringLiteral("+"));
        button->setToolTip(QStringLiteral("Log expense"));
        button->setAccessibleName(QStringLiteral("Log expense"));
        button->setFocusPolicy(Qt::StrongFocus);
        button->setFixedSize(44, 44);
        expenseButton_ = button;
        tabLayoutChange();
        button->show();
        return button;
    }

protected:
    // The tabs split the bar's width evenly around the + slot, like a phone's tab bar. Qt
    // lays the tabs out again whenever the bar is resized, so this follows the window.
    QSize tabSizeHint(int index) const override {
        if (index == expenseSlot_) return {kExpenseSlotWidth, kBarHeight};
        const int tabs = count() - (expenseSlot_ >= 0 ? 1 : 0);
        const int shared = width() - (expenseSlot_ >= 0 ? kExpenseSlotWidth : 0);
        return {qMax(kMinimumTabWidth, shared / qMax(1, tabs)), kBarHeight};
    }
    // Fixed, not tabSizeHint: a minimum that follows width() makes the window's minimum
    // width chase its own width, and on macOS the window then widens without end.
    QSize minimumTabSizeHint(int index) const override {
        return {index == expenseSlot_ ? kExpenseSlotWidth : kMinimumTabWidth, kBarHeight};
    }

    void tabLayoutChange() override {
        QTabBar::tabLayoutChange();
        if (!expenseButton_) return;
        const QRect slot = tabRect(expenseSlot_);
        expenseButton_->move(slot.x() + (slot.width() - expenseButton_->width()) / 2,
                             slot.y() + (slot.height() - expenseButton_->height()) / 2);
    }

    bool event(QEvent *event) override {
        switch (event->type()) {
        case QEvent::HoverEnter:
        case QEvent::HoverMove:
        case QEvent::HoverLeave:
        case QEvent::MouseMove:
        case QEvent::Leave:
            update();
            break;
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
        return QTabBar::event(event);
    }

    void paintEvent(QPaintEvent *) override {
        const qreal scale = devicePixelRatioF();
        QImage frame(size() * scale, QImage::Format_ARGB32_Premultiplied);
        frame.setDevicePixelRatio(scale);
        frame.fill(Qt::transparent);
        {
            QPainter painter(&frame);
            const QRectF capsule = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(capsuleBorder_);
            painter.setBrush(capsuleSurface_);
            painter.drawRoundedRect(capsule, capsule.height() / 2, capsule.height() / 2);
            paintTabs(painter);
        }
        if (!outgoingFrame_.isNull() && frame.size() == outgoingFrame_.size()) {
            blendWithOutgoingFrame(frame);
        }
        displayedFrame_ = std::move(frame);
        QPainter painter(this);
        painter.drawImage(0, 0, displayedFrame_);
    }

private:
    void fadeSelection() {
        if (currentIndex() < 0 || !isVisible() || displayedFrame_.isNull() ||
            !selectionFadeEnabled_ || !allowsNavigationAnimation(*this)) {
            stopFade();
            update();
            return;
        }

        // A quick reversal starts from the last painted blend.
        selectionFade_.stop();
        outgoingFrame_ = displayedFrame_;
        selectionFade_.start();
        update();
    }

    void blendWithOutgoingFrame(QImage &incomingFrame) const {
        // Blend premultiplied pixels so opaque tabs stay opaque over the pane border.
        constexpr int total = 256;
        const int outgoingWeight = qRound(selectionFade_.currentValue().toReal() * total);
        const int incomingWeight = total - outgoingWeight;
        const auto blend = [=](int outgoing, int incoming) {
            return (outgoing * outgoingWeight + incoming * incomingWeight + total / 2) / total;
        };
        for (int y = 0; y < incomingFrame.height(); ++y) {
            const auto *outgoing = reinterpret_cast<const QRgb *>(outgoingFrame_.constScanLine(y));
            auto *incoming = reinterpret_cast<QRgb *>(incomingFrame.scanLine(y));
            for (int x = 0; x < incomingFrame.width(); ++x) {
                const QRgb from = outgoing[x];
                const QRgb to = incoming[x];
                incoming[x] = qRgba(blend(qRed(from), qRed(to)), blend(qGreen(from), qGreen(to)),
                                    blend(qBlue(from), qBlue(to)), blend(qAlpha(from), qAlpha(to)));
            }
        }
    }

    void stopFade() {
        selectionFade_.stop();
        outgoingFrame_ = QImage();
        displayedFrame_ = QImage();
    }

    // Each tab: its icon above a short label, in a pill when it is the open one.
    void paintTabs(QPainter &painter) {
        const int hovered = underMouse() ? tabAt(mapFromGlobal(QCursor::pos())) : -1;
        QFont labelFont = font();
        labelFont.setPixelSize(11);
        labelFont.setWeight(QFont::DemiBold);
        const QFontMetrics metrics(labelFont);
        for (int index = 0; index < count(); ++index) {
            if (index == expenseSlot_) continue;
            // Match the outer capsule's curve with an even inset at the end tabs.
            const QRectF pill = QRectF(tabRect(index)).adjusted(4, 4, -4, -4);
            const qreal radius = pill.height() / 2;
            const bool selected = index == currentIndex();
            painter.setPen(Qt::NoPen);
            if (selected || index == hovered) {
                painter.setBrush(selected ? selectedFill_ : hoverFill_);
                painter.drawRoundedRect(pill, radius, radius);
            }
            if (selected && hasFocus()) {
                painter.setPen(QPen(selectedInk_, 1.5));
                painter.setBrush(Qt::NoBrush);
                painter.drawRoundedRect(pill, radius, radius);
            }
            const QColor ink = selected ? selectedInk_ : ink_;
            const QIcon icon = tabIcon(index);
            // The label may use the whole tab, a little wider than the pill.
            QRectF textBox = QRectF(tabRect(index)).adjusted(1, 4, -1, -4);
            const QString text = metrics.elidedText(tabText(index), Qt::ElideRight,
                                                    int(textBox.width()));
            if (!icon.isNull()) {
                constexpr int kIcon = 18;
                const QPixmap glyph = icon.pixmap(QSize(kIcon, kIcon), devicePixelRatioF());
                // Tint the symbol with the label's color, as a phone's tab bar does.
                QPixmap tinted(glyph.size());
                tinted.setDevicePixelRatio(glyph.devicePixelRatio());
                tinted.fill(Qt::transparent);
                {
                    QPainter tint(&tinted);
                    tint.drawPixmap(0, 0, glyph);
                    tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
                    tint.fillRect(tinted.rect(), ink);
                }
                const qreal top = pill.top() + 6;
                painter.drawPixmap(QPointF(pill.center().x() - kIcon / 2.0, top), tinted);
                textBox.setTop(top + kIcon + 2);
                textBox.setBottom(textBox.top() + metrics.height());
            }
            painter.setFont(labelFont);
            painter.setPen(ink);
            painter.drawText(textBox, Qt::AlignCenter, text);
        }
    }

    static constexpr int kBarHeight = 52;
    static constexpr int kExpenseSlotWidth = 56;
    static constexpr int kMinimumTabWidth = 56;
    QColor selectedFill_;
    QColor selectedInk_;
    QColor ink_;
    QColor hoverFill_;

    QVariantAnimation selectionFade_;
    QImage outgoingFrame_;
    QImage displayedFrame_;
    bool selectionFadeEnabled_ = true;
    QColor capsuleSurface_;
    QColor capsuleBorder_;
    QToolButton *expenseButton_ = nullptr;
    int expenseSlot_ = -1;
};

class NavigationTabs : public QTabWidget {
public:
    NavigationTabs() {
        auto *bar = new NavigationTabBar;
        bar->setDrawBase(false);
        setTabBar(bar);
        setTabPosition(QTabWidget::South);
    }

    QToolButton *addExpenseButton(int slot) {
        return static_cast<NavigationTabBar *>(tabBar())->addExpenseButton(slot);
    }

    QToolButton *makeSettingsButton(BudgetController &controller) {
        auto *gear = new CircularToolButton;
        gear->setObjectName(QStringLiteral("settingsGear"));
        const QIcon gearIcon = QIcon::fromTheme(QStringLiteral("gearshape"));
        if (gearIcon.isNull()) {
            gear->setText(QStringLiteral("⚙︎"));
        } else {
            gear->setIcon(gearIcon);
            gear->setIconSize(QSize(20, 20));
        }
        gear->setAccessibleName(QStringLiteral("Settings"));
        gear->setToolTip(QStringLiteral("Settings"));
        gear->setFocusPolicy(Qt::StrongFocus);
        gear->setFixedSize(44, 44);

        auto *sheet = makeSettingsSheet(static_cast<NavigationTabBar *>(tabBar()), controller);
        auto *diningCard = sheet->findChild<QPushButton *>(QStringLiteral("settingsDiningCard"));
        connect(gear, &QToolButton::clicked, sheet, [sheet, diningCard, &controller] {
            const QSignalBlocker syncOnly(diningCard);
            diningCard->setChecked(!controller.diningCardHidden());
            sheet->open();
        });
        return gear;
    }

private:
    QDialog *makeSettingsSheet(NavigationTabBar *bar, BudgetController &controller) {
#ifdef Q_OS_MACOS
        auto *sheet = new QDialog(this, Qt::Sheet);
#else
        auto *sheet = new QDialog(this);
#endif
        sheet->setObjectName(QStringLiteral("settingsSheet"));
        sheet->setWindowTitle(QStringLiteral("Settings"));
        sheet->setMinimumWidth(340);
        auto *layout = new QVBoxLayout(sheet);
        layout->setContentsMargins(20, 18, 20, 20);
        layout->setSpacing(14);

        auto *heading = new QLabel(QStringLiteral("Settings"));
        QFont headingFont = heading->font();
        headingFont.setPointSize(22);
        headingFont.setBold(true);
        heading->setFont(headingFont);
        auto *header = new QHBoxLayout;
        header->addWidget(heading, 1);
        auto *done = new QPushButton(QStringLiteral("Done"));
        done->setProperty("primary", true);
        done->setMinimumHeight(38);
        done->setDefault(true);
        connect(done, &QPushButton::clicked, sheet, &QDialog::accept);
        header->addWidget(done);
        layout->addLayout(header);

        auto *appearance = new QComboBox;
        appearance->setObjectName(QStringLiteral("settingsAppearance"));
        appearance->setAccessibleName(QStringLiteral("Appearance"));
        appearance->setMinimumHeight(38);
        appearance->setMinimumWidth(130);
        appearance->addItem(QStringLiteral("Follow System"), QStringLiteral("system"));
        appearance->addItem(QStringLiteral("Light"), QStringLiteral("light"));
        appearance->addItem(QStringLiteral("Dark"), QStringLiteral("dark"));
        const auto currentMode = settings_.value(kAppearance, QStringLiteral("system")).toString();
        appearance->setCurrentIndex(qMax(0, appearance->findData(currentMode)));
        applyColorScheme(appearance->currentData().toString());
        connect(appearance, &QComboBox::currentIndexChanged, sheet, [this, appearance] {
            const auto mode = appearance->currentData().toString();
            settings_.setValue(kAppearance, mode);
            applyColorScheme(mode);
        });
        auto *appearanceRow = new QHBoxLayout;
        auto *appearanceLabel = new QLabel(QStringLiteral("Appearance"));
        appearanceLabel->setBuddy(appearance);
        appearanceRow->addWidget(appearanceLabel, 1);
        appearanceRow->addWidget(appearance);
        auto *preferences = new QWidget;
        preferences->setProperty("pageCard", true);
        auto *preferenceRows = new QVBoxLayout(preferences);
        preferenceRows->setContentsMargins(14, 10, 14, 10);
        preferenceRows->setSpacing(8);
        preferenceRows->addLayout(appearanceRow);
        auto *divider = new QFrame;
        divider->setObjectName(QStringLiteral("settingsDivider"));
        divider->setFixedHeight(1);
        preferenceRows->addWidget(divider);

        auto *animate = new QCheckBox(QStringLiteral("Animate navigation"));
        animate->setChecked(settings_.value(kAnimateTabChanges, true).toBool());
        bar->setSelectionFadeEnabled(animate->isChecked());
        connect(animate, &QCheckBox::toggled, bar, [this, bar](bool enabled) {
            settings_.setValue(kAnimateTabChanges, enabled);
            bar->setSelectionFadeEnabled(enabled);
        });
        animate->setMinimumHeight(32);
        preferenceRows->addWidget(animate);
        auto *diningDivider = new QFrame;
        diningDivider->setObjectName(QStringLiteral("settingsDivider"));
        diningDivider->setFixedHeight(1);
        preferenceRows->addWidget(diningDivider);
        // Checked while the card shows; the gear sets it from the controller each time it opens.
        auto *diningCard = makeChoicePill(QStringLiteral("Show dining card on Home"),
                                          QStringLiteral("settingsDiningCard"));
        connect(diningCard, &QPushButton::toggled, sheet, [&controller](bool shown) {
            controller.setDiningCardHidden(!shown);
        });
        preferenceRows->addWidget(diningCard);
        auto *alertDivider = new QFrame;
        alertDivider->setObjectName(QStringLiteral("settingsDivider"));
        alertDivider->setFixedHeight(1);
        preferenceRows->addWidget(alertDivider);
        preferenceRows->addLayout(makeAlertStepper(sheet));
        // makeLabel is declared below this class, so the muted line is made by hand.
        auto *alertHelp = new QLabel(QStringLiteral(
            "Home warns you when a category reaches this share of its budget, and again when it "
            "goes over. Bills warn you 3 days ahead."));
        alertHelp->setObjectName(QStringLiteral("settingsAlertHelp"));
        alertHelp->setProperty("muted", true);
        alertHelp->setWordWrap(true);
        QFont helpFont = alertHelp->font();
        helpFont.setPointSize(11);
        alertHelp->setFont(helpFont);
        preferenceRows->addWidget(alertHelp);
        layout->addWidget(preferences);

        auto *status = new QLabel;
        status->setObjectName(QStringLiteral("settingsStatus"));
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        status->hide();
        connect(sheet, &QDialog::finished, status, [status] { setInlineMessage(status, {}, false); });

        auto *exportButton = new QPushButton(QStringLiteral("Export CSV"));
        exportButton->setObjectName(QStringLiteral("exportCsvAction"));
        exportButton->setMinimumHeight(44);
        exportButton->setAutoDefault(false);
        layout->addWidget(exportButton);
        connect(exportButton, &QPushButton::clicked, sheet, [sheet, status, &controller] {
            QFileDialog dialog(sheet, QStringLiteral("Export CSV"));
            dialog.setAcceptMode(QFileDialog::AcceptSave);
            dialog.setNameFilter(QStringLiteral("CSV files (*.csv)"));
            dialog.setDefaultSuffix(QStringLiteral("csv"));
            dialog.setDirectory(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
            dialog.selectFile(QStringLiteral("student-budget.csv"));
            if (dialog.exec() != QDialog::Accepted) return;

            QString error;
            if (controller.exportCsv(dialog.selectedFiles().constFirst(), &error))
                setInlineMessage(status, QStringLiteral("CSV exported."), false);
            else
                setInlineMessage(status, QStringLiteral("CSV could not be exported: ") + error, true);
        });
        layout->addWidget(status);

        auto *remove = new QPushButton(QStringLiteral("Delete Data"));
        remove->setObjectName(QStringLiteral("deleteDataAction"));
        remove->setMinimumHeight(44);
        remove->setAutoDefault(false);
        layout->addWidget(remove);
        connect(remove, &QPushButton::clicked, sheet, [sheet, status, &controller] {
            if (!confirmDeletion(sheet, QStringLiteral("Delete all data?"),
                                 QStringLiteral("Delete all budgets, expenses, income and "
                                                "bills in the app? This cannot be undone."),
                                 QStringLiteral("Delete Data")))
                return;
            QString error;
            if (controller.deleteAllData(&error))
                setInlineMessage(status, QStringLiteral("All budgets, expenses, income and bills deleted."), false);
            else
                setInlineMessage(status, QStringLiteral("Data could not be deleted: ") + error, true);
        });
        return sheet;
    }

    // "Budget alerts at", then a round minus button, the percent, and a round plus button. Each
    // press saves the new percent; an end of the range disables its button.
    QHBoxLayout *makeAlertStepper(QDialog *sheet) {
        auto *row = new QHBoxLayout;
        row->setSpacing(6);
        auto *label = new QLabel(QStringLiteral("Budget alerts at"));
        label->setWordWrap(true);
        auto *lower = makeRoundButton(QStringLiteral("−"), QStringLiteral("settingsAlertLower"),
                                      QStringLiteral("Lower the alert percent"));
        auto *percent = new QLabel;
        percent->setObjectName(QStringLiteral("settingsAlertPercent"));
        percent->setAlignment(Qt::AlignCenter);
        percent->setMinimumWidth(44);
        QFont percentFont = percent->font();
        percentFont.setBold(true);
        percent->setFont(percentFont);
        auto *higher = makeRoundButton(QStringLiteral("+"), QStringLiteral("settingsAlertHigher"),
                                       QStringLiteral("Raise the alert percent"));
        const auto show = [lower, percent, higher](int value) {
            percent->setText(QStringLiteral("%1%").arg(value));
            lower->setEnabled(value > kMinAlertPercent);
            higher->setEnabled(value < kMaxAlertPercent);
        };
        show(alertThresholdPercent());
        const auto step = [this, show](int delta) {
            // Snap to the grid first, so a hand-edited 73 steps to 75 or 70: round down before
            // stepping up, and up before stepping down.
            const int current = alertThresholdPercent();
            const int onGrid = delta > 0 ? current / kAlertPercentStep * kAlertPercentStep
                                         : (current + kAlertPercentStep - 1) / kAlertPercentStep * kAlertPercentStep;
            const int value = qBound(kMinAlertPercent, onGrid + delta, kMaxAlertPercent);
            settings_.setValue(kAlertThresholdPercent, value);
            show(value);
        };
        connect(lower, &QPushButton::clicked, sheet, [step] { step(-kAlertPercentStep); });
        connect(higher, &QPushButton::clicked, sheet, [step] { step(kAlertPercentStep); });
        row->addWidget(label, 1);
        row->addWidget(lower);
        row->addWidget(percent);
        row->addWidget(higher);
        return row;
    }

    QSettings settings_ = navigationSettings();
};

using Theme::textOnAccent;

inline QLabel *makeLabel(const QString &text, int size, bool bold = false, bool muted = false) {
    auto *label = new QLabel(text);
    QFont font = label->font();
    font.setPointSize(size);
    font.setBold(bold);
    label->setFont(font);
    label->setProperty("muted", muted);
    return label;
}

// A label's "negative" property drives its red text in the stylesheet.
inline void setLabelNegative(QLabel *label, bool negative) {
    label->setProperty("negative", negative);
    label->style()->unpolish(label);
    label->style()->polish(label);
}

// Removes and deletes every widget a layout holds, for rows that are rebuilt with each screen.
inline void clearRows(QLayout *rows) {
    while (auto *item = rows->takeAt(0)) {
        delete item->widget();
        delete item;
    }
}

// Joiners and no-break spaces keep a date like "Nov 29–Dec 5" on one line; screen readers get plain text.
inline void setUnbrokenDate(QLabel *label, const QString &text) {
    QString joined = text;
    joined.replace(QChar(0x2013), QStringLiteral("⁠–⁠"));
    const int separator = joined.lastIndexOf(kHeadingSeparator);
    if (separator >= 0) {
        const int dateStart = separator + int(kHeadingSeparator.size());
        QString date = joined.mid(dateStart);
        date.replace(QChar(' '), QChar(0x00A0));
        joined = joined.left(dateStart) + date;
    }
    label->setText(joined);
    label->setAccessibleName(text);
}

// A row's lines never push the amount off a narrow screen.
inline QLabel *makeRowLabel(const QString &text, int size, bool bold, bool muted) {
    auto *label = makeLabel(text, size, bold, muted);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

// The badge status for a screen's status; the view may not include the Model.
inline Theme::Status statusFor(BudgetStatus status) {
    switch (status) {
    case BudgetStatus::OnTrack: return Theme::Status::OnTrack;
    case BudgetStatus::Watch: return Theme::Status::Watch;
    case BudgetStatus::Over: break;
    }
    return Theme::Status::Over;
}

// A single keyboard and accessibility target for the whole card.
class BudgetCard : public QPushButton {
public:
    QSize sizeHint() const override { return layout()->sizeHint(); }
    QSize minimumSizeHint() const override { return layout()->minimumSize(); }

protected:
    void keyPressEvent(QKeyEvent *event) override {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            click();
            event->accept();
            return;
        }
        QPushButton::keyPressEvent(event);
    }
};

inline QProgressBar *makeSpendingProgress(const QString &accessibleName, int height) {
    auto *progress = new QProgressBar;
    progress->setObjectName(QStringLiteral("homeSpendingProgress"));
    progress->setAccessibleName(accessibleName);
    progress->setTextVisible(false);
    progress->setFixedHeight(height);
    progress->setValue(0);
    return progress;
}

inline QFormLayout *makeForm() {
    auto *form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(8);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    return form;
}

inline void addField(QFormLayout *form, const QString &text, QWidget *field) {
    auto *label = new QLabel(text);
    label->setMinimumWidth(72);
    label->setBuddy(field);
    field->setMinimumHeight(38);
    field->setAccessibleName(text);
    form->addRow(label, field);
}

inline QPushButton *makeButton(const QString &text, bool primary = false) {
    auto *button = new QPushButton(text);
    button->setMinimumHeight(36);
    button->setProperty("primary", primary);
    return button;
}

inline std::optional<QString> promptForExpenseTag(QWidget *parent, const QStringList &existingTags,
                                           const QString &currentTag = {}) {
    const bool editing = !currentTag.isNull();
    AskSheet sheet(parent, editing ? QStringLiteral("Edit tag") : QStringLiteral("Add tag"));
    sheet.setAnimated(sheetsAnimate(*parent));
    auto *input = new QLineEdit;
    input->setObjectName(QStringLiteral("expenseTagInput"));
    input->setMaxLength(ExpenseTagRules::maxLength);
    input->setPlaceholderText(QStringLiteral("Tag name, like textbook"));
    input->setAccessibleName(QStringLiteral("Tag name"));
    input->setAccessibleDescription(QStringLiteral("Tag name, up to 16 characters."));
    input->setText(currentTag);
    input->selectAll();
    auto *nameLabel = new QLabel(QStringLiteral("Tag name"));
    nameLabel->setBuddy(input);
    sheet.addContent(nameLabel);
    sheet.addContent(input);
    auto *tagFeedback = makeLabel(QString(), 11);
    tagFeedback->setObjectName(QStringLiteral("expenseTagFeedback"));
    tagFeedback->setAccessibleDescription(QStringLiteral("Tag validation message"));
    tagFeedback->setWordWrap(true);
    tagFeedback->hide();
    sheet.addContent(tagFeedback);
    sheet.addChoice(QStringLiteral("Cancel"), AskSheet::Role::Cancel);
    auto *add = sheet.addChoice(editing ? QStringLiteral("Save") : QStringLiteral("Add"),
                                AskSheet::Role::Primary);
    sheet.setDefaultChoice(add);
    // A missing or repeated name keeps the sheet open with a message.
    sheet.setAcceptCheck([input, tagFeedback, &existingTags, currentTag](QPushButton *) {
        const QString tag = input->text().trimmed();
        QString problem;
        if (tag.isEmpty()) problem = QStringLiteral("Enter a tag name.");
        for (const QString &existingTag : existingTags) {
            if (existingTag.compare(currentTag, Qt::CaseInsensitive) != 0 &&
                existingTag.compare(tag, Qt::CaseInsensitive) == 0)
                problem = QStringLiteral("That tag has already been added.");
        }
        if (problem.isEmpty()) return true;
        setInlineMessage(tagFeedback, problem, true);
        input->setFocus();
        return false;
    });
    QObject::connect(input, &QLineEdit::textChanged, tagFeedback, [tagFeedback] {
        setInlineMessage(tagFeedback, {}, false);
    });

    if (sheet.ask() != add) return std::nullopt;
    return input->text().trimmed();
}

class ExpenseTagHoverFilter final : public QObject {
public:
    ExpenseTagHoverFilter(QWidget *chip, QWidget *edit, QWidget *remove)
        : QObject(chip), chip_(chip), edit_(edit), remove_(remove) {
        edit_->installEventFilter(this);
        remove_->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::Enter) {
            setHovered(chip_, "tagHovered", watched == edit_);
            setHovered(remove_, "hovered", watched == remove_);
        } else if (event->type() == QEvent::Leave &&
                   !chip_->rect().contains(chip_->mapFromGlobal(QCursor::pos()))) {
            setHovered(chip_, "tagHovered", false);
            setHovered(remove_, "hovered", false);
        }
        return QObject::eventFilter(watched, event);
    }

private:
    static void setHovered(QWidget *widget, const char *property, bool hovered) {
        if (widget->property(property).toBool() == hovered) return;
        widget->setProperty(property, hovered);
        widget->style()->unpolish(widget);
        widget->style()->polish(widget);
        widget->update();
    }

    QWidget *chip_;
    QWidget *edit_;
    QWidget *remove_;
};

// Whether the app is drawing its dark colors right now.
inline bool appearanceIsDark() { return Theme::isDark(QApplication::palette()); }

inline QDateEdit *makeDateEdit(const QDate &date) {
    auto *edit = new QDateEdit(date);
    edit->setCalendarPopup(true);
    edit->setDisplayFormat(kDateFormat);
    RoundedPopups::styleCalendar(edit->calendarWidget(), appearanceIsDark());
    return edit;
}

// The optional name of an expense, in the expense sheet and the expense editor.
inline QLineEdit *makeExpenseNameEdit() {
    auto *edit = new QLineEdit;
    edit->setProperty("formField", true);
    edit->setPlaceholderText(QStringLiteral("Optional, like Walmart or Rent"));
    edit->setMaxLength(kExpenseNameMaxLength);
    return edit;
}

// Both pickers share named categories; expenses can also be left uncategorized.
inline QComboBox *makeCategoryPicker() {
    auto *picker = new QComboBox;
    for (const QString &category : Theme::pickerCategories())
        picker->addItem(QIcon::fromTheme(Theme::categoryIconName(category)), category);
    return picker;
}

inline QComboBox *makeExpenseCategoryPicker() {
    auto *picker = makeCategoryPicker();
    for (int index = 0; index < picker->count(); ++index)
        picker->setItemData(index, picker->itemText(index));
    picker->addItem(QStringLiteral("Uncategorized"), QString());
    picker->setCurrentIndex(picker->count() - 1);
    return picker;
}

inline QTableWidget *makeTable(const QStringList &headers) {
    auto *table = new QTableWidget(0, headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->horizontalHeader()->setMinimumSectionSize(100);
    table->horizontalHeader()->setHighlightSections(false);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(40);
    table->setShowGrid(false);
    table->setMinimumHeight(108);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    return table;
}

// The hint lives in the empty viewport, so it stays centered when the window resizes.
inline QWidget *makeEmptyState(QTableWidget *table, const QString &title, const QString &hint) {
    auto *empty = new QWidget(table->viewport());
    empty->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *content = new QVBoxLayout(empty);
    content->setSpacing(4);
    content->setAlignment(Qt::AlignCenter);
    auto *titleLabel = makeLabel(title, 12, true);
    auto *hintLabel = makeLabel(hint, 11, false, true);
    titleLabel->setObjectName(QStringLiteral("emptyStateTitle"));
    hintLabel->setObjectName(QStringLiteral("emptyStateHint"));
    titleLabel->setAlignment(Qt::AlignCenter);
    hintLabel->setWordWrap(true);
    hintLabel->setAlignment(Qt::AlignCenter);
    content->addWidget(titleLabel);
    content->addWidget(hintLabel);
    auto *viewportLayout = new QVBoxLayout(table->viewport());
    viewportLayout->setContentsMargins(0, 0, 0, 0);
    viewportLayout->addWidget(empty);
    return empty;
}

inline void fillRow(QTableWidget *table, int row, const QStringList &values) {
    for (int col = 0; col < values.size(); ++col) {
        auto *item = new QTableWidgetItem(values.at(col));
        item->setTextAlignment(Qt::Alignment(table->horizontalHeaderItem(col)->textAlignment()));
        table->setItem(row, col, item);
    }
}

inline void setExpenseTags(QTableWidget *table, int row, const ExpenseRow &expense) {
    if (expense.tags.isEmpty()) {
        table->removeCellWidget(row, 2);
        return;
    }
    auto *strip = new ExpenseTagStrip;
    strip->setExpense(expense);
    table->setCellWidget(row, 2, strip);
}

inline void fillDatedExpenses(QTableWidget *table, const QVector<ExpenseRow> &expenses) {
    table->setRowCount(expenses.size());
    for (int index = 0; index < expenses.size(); ++index) {
        const auto &expense = expenses.at(index);
        fillRow(table, index, {expense.date, expense.amount});
        setExpenseTags(table, index, expense);
    }
}

inline void alignColumns(QTableWidget *table, const QList<int> &moneyColumns) {
    for (int col = 0; col < table->columnCount(); ++col) {
        const auto alignment = moneyColumns.contains(col) ? Qt::AlignRight : Qt::AlignLeft;
        table->horizontalHeaderItem(col)->setTextAlignment(alignment | Qt::AlignVCenter);
    }
}

// The stylesheet's negative color, for table cells that a stylesheet property cannot reach.
inline QColor negativeColor() {
    return Theme::negativeColor(Theme::isDark(QApplication::palette()));
}

// The stylesheet's near-limit color, for the same reason.
inline QColor warningColor() {
    return QColor(Theme::isDark(QApplication::palette()) ? QStringLiteral("#ffb74d")
                                                          : QStringLiteral("#8a5300"));
}

inline QVBoxLayout *makePageLayout(QWidget *page) {
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(6, 6, 6, 12);
    layout->setSpacing(14);
    return layout;
}

// Keep the category symbol decorative. Its neighboring label supplies the text.
class CategoryGlyph : public QFrame {
public:
    CategoryGlyph() {
        setFixedSize(32, 32);
        setObjectName(QStringLiteral("categoryGlyph"));
    }

    void setIcon(const QIcon &icon) {
        icon_ = icon;
        setVisible(!icon_.isNull());
        update();
    }

protected:
    void paintEvent(QPaintEvent *event) override {
        QFrame::paintEvent(event);
        QPainter painter(this);
        icon_.paint(&painter, rect().adjusted(7, 7, -7, -7));
    }

private:
    QIcon icon_;
};
