#include "BudgetView.h"

#include "ExpenseAmountFilter.h"
#include "ExpenseTagRules.h"
#include "ExpenseTagStrip.h"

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
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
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
#include <QStyledItemDelegate>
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

#ifdef Q_OS_MACOS
bool macOSPrefersReducedMotion();
#endif

namespace {
const QString kDateFormat = QStringLiteral("MMM d, yyyy");
const QString kAnimateTabChanges = QStringLiteral("navigation/animateTabChanges");
const QString kAppearance = QStringLiteral("appearance/colorScheme");
constexpr int kNavigationFadeDuration = 140;
constexpr int kBudgetEntranceDuration = 280;
constexpr int kExpenseHistoryRowHeight = 54;
constexpr int kSheetRadius = 20;

QSettings navigationSettings() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope,
                     QStringLiteral("SCU"), QStringLiteral("Student Budget"));
}

bool allowsNavigationAnimation(const QWidget &widget) {
#ifdef Q_OS_MACOS
    if (macOSPrefersReducedMotion()) return false;
#endif
    return widget.style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, &widget) > 0;
}

void applyColorScheme(const QString &mode) {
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

void setInlineMessage(QLabel *label, const QString &text, bool isError) {
    label->setProperty("error", isError);
    label->style()->unpolish(label);
    label->style()->polish(label);
    label->setText(text);
    label->setVisible(!text.isEmpty());
}

bool confirmDeletion(QWidget *parent, const QString &title, const QString &message,
                     const QString &buttonText) {
    QMessageBox box(parent);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(title);
    box.setText(message);
    auto *remove = box.addButton(buttonText, QMessageBox::DestructiveRole);
    auto *cancel = box.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    box.exec();
    return box.clickedButton() == remove;
}

class ExpenseHistoryDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override {
        QStyleOptionViewItem cell(option);
        initStyleOption(&cell, index);
        const QString category = std::exchange(cell.text, QString());
        const QStyle *style = cell.widget ? cell.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &cell, painter, cell.widget);

        QFont categoryFont = cell.font;
        categoryFont.setBold(true);
        QFont dateFont = cell.font;
        dateFont.setPointSizeF(qMax<qreal>(9, dateFont.pointSizeF() - 1));
        const QFontMetrics categoryMetrics(categoryFont);
        const QFontMetrics dateMetrics(dateFont);
        const auto bounds = cell.rect.adjusted(6, 0, -6, 0);
        const int top = bounds.top() + (bounds.height() - categoryMetrics.height() - dateMetrics.height()) / 2;
        const QRect categoryLine(bounds.left(), top, bounds.width(), categoryMetrics.height());
        const QRect dateLine(bounds.left(), top + categoryMetrics.height(), bounds.width(), dateMetrics.height());

        painter->save();
        painter->setClipRect(cell.rect, Qt::IntersectClip);
        painter->setFont(categoryFont);
        painter->setPen(cell.palette.color(QPalette::Text));
        painter->drawText(categoryLine, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                          categoryMetrics.elidedText(category, Qt::ElideRight, bounds.width()));
        painter->setFont(dateFont);
        painter->setPen(cell.palette.color(QPalette::PlaceholderText));
        painter->drawText(dateLine, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                          dateMetrics.elidedText(index.data(Qt::UserRole).toString(), Qt::ElideRight, bounds.width()));
        painter->restore();
    }
};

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
    }

    void setSelectionFadeEnabled(bool enabled) {
        selectionFadeEnabled_ = enabled;
    }

    void setCapsuleColors(const QColor &surface, const QColor &border) {
        capsuleSurface_ = surface;
        capsuleBorder_ = border;
        update();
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
            const QRectF capsule = QRectF(tabRect(0).united(tabRect(2))).adjusted(0.5, 0.5, -0.5, -0.5);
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

    void paintTabs(QPainter &painter) {
        for (int index : {0, 2}) {
            QStyleOptionTab tab;
            initStyleOption(&tab, index);
            style()->drawControl(QStyle::CE_TabBarTab, &tab, &painter, this);
        }
    }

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
        connect(gear, &QToolButton::clicked, sheet, &QDialog::open);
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

    QSettings settings_ = navigationSettings();
};

QString textOnAccent(const QColor &accent) {
    const auto linear = [](qreal channel) {
        return channel <= 0.04045 ? channel / 12.92
                                  : std::pow((channel + 0.055) / 1.055, 2.4);
    };
    const qreal luminance = 0.2126 * linear(accent.redF()) +
                            0.7152 * linear(accent.greenF()) +
                            0.0722 * linear(accent.blueF());
    // Choose the stronger contrast for the user's accent, including pale colors.
    return luminance > 0.179 ? QStringLiteral("#000000") : QStringLiteral("#ffffff");
}

QLabel *makeLabel(const QString &text, int size, bool bold = false, bool muted = false) {
    auto *label = new QLabel(text);
    QFont font = label->font();
    font.setPointSize(size);
    font.setBold(bold);
    label->setFont(font);
    label->setProperty("muted", muted);
    return label;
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

QProgressBar *makeSpendingProgress(const QString &accessibleName, int height) {
    auto *progress = new QProgressBar;
    progress->setObjectName(QStringLiteral("homeSpendingProgress"));
    progress->setAccessibleName(accessibleName);
    progress->setTextVisible(false);
    progress->setFixedHeight(height);
    progress->setValue(0);
    return progress;
}

QFormLayout *makeForm() {
    auto *form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(8);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    return form;
}

void addField(QFormLayout *form, const QString &text, QWidget *field) {
    auto *label = new QLabel(text);
    label->setMinimumWidth(72);
    label->setBuddy(field);
    field->setMinimumHeight(38);
    field->setAccessibleName(text);
    form->addRow(label, field);
}

QPushButton *makeButton(const QString &text, bool primary = false) {
    auto *button = new QPushButton(text);
    button->setMinimumHeight(36);
    button->setProperty("primary", primary);
    return button;
}

std::optional<QString> promptForExpenseTag(QWidget *parent, const QStringList &existingTags,
                                           const QString &currentTag = {}) {
    const bool editing = !currentTag.isNull();
    QDialog dialog(parent);
    dialog.setWindowTitle(editing ? QStringLiteral("Edit tag") : QStringLiteral("Add tag"));
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(QStringLiteral("Tag name"), &dialog));
    auto *input = new QLineEdit(&dialog);
    input->setObjectName(QStringLiteral("expenseTagInput"));
    input->setMaxLength(ExpenseTagRules::maxLength);
    input->setPlaceholderText(QStringLiteral("e.g. textbook"));
    input->setAccessibleDescription(QStringLiteral("Tag name, up to 16 characters."));
    input->setText(currentTag);
    layout->addWidget(input);
    auto *tagFeedback = makeLabel(QString(), 11);
    tagFeedback->setObjectName(QStringLiteral("expenseTagFeedback"));
    tagFeedback->setAccessibleDescription(QStringLiteral("Tag validation message"));
    layout->addWidget(tagFeedback);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *cancel = makeButton(QStringLiteral("Cancel"));
    auto *add = makeButton(editing ? QStringLiteral("Save") : QStringLiteral("Add"), true);
    buttons->addWidget(cancel);
    buttons->addWidget(add);
    layout->addLayout(buttons);
    QObject::connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(add, &QPushButton::clicked, &dialog,
                     [&dialog, input, tagFeedback, &existingTags, currentTag] {
        const QString tag = input->text().trimmed();
        if (tag.isEmpty()) {
            setInlineMessage(tagFeedback, QStringLiteral("Enter a tag name."), true);
            input->setFocus();
            return;
        }
        for (const QString &existingTag : existingTags) {
            if (existingTag.compare(currentTag, Qt::CaseInsensitive) != 0 &&
                existingTag.compare(tag, Qt::CaseInsensitive) == 0) {
                setInlineMessage(tagFeedback, QStringLiteral("That tag has already been added."), true);
                input->setFocus();
                return;
            }
        }
        dialog.accept();
    });
    QObject::connect(input, &QLineEdit::returnPressed, add, &QPushButton::click);
    QObject::connect(input, &QLineEdit::textChanged, tagFeedback, [tagFeedback] {
        setInlineMessage(tagFeedback, {}, false);
    });
    input->setFocus();
    input->selectAll();

    if (dialog.exec() != QDialog::Accepted) return std::nullopt;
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

QDateEdit *makeDateEdit(const QDate &date) {
    auto *edit = new QDateEdit(date);
    edit->setCalendarPopup(true);
    edit->setDisplayFormat(kDateFormat);
    return edit;
}

// Both pickers share named categories; expenses can also be left uncategorized.
QComboBox *makeCategoryPicker() {
    auto *picker = new QComboBox;
    picker->addItem(QIcon::fromTheme(QStringLiteral("fork.knife")), QStringLiteral("Meal plan"));
    picker->addItem(QIcon::fromTheme(QStringLiteral("basket")), QStringLiteral("Groceries"));
    picker->addItem(QIcon::fromTheme(QStringLiteral("takeoutbag.and.cup.and.straw")), QStringLiteral("Dining out"));
    picker->addItem(QIcon::fromTheme(QStringLiteral("bus")), QStringLiteral("Transport"));
    picker->addItem(QIcon::fromTheme(QStringLiteral("pencil.and.ruler")), QStringLiteral("School supplies"));
    picker->addItem(QIcon::fromTheme(QStringLiteral("tag")), QStringLiteral("Other"));
    return picker;
}

QComboBox *makeExpenseCategoryPicker() {
    auto *picker = makeCategoryPicker();
    for (int index = 0; index < picker->count(); ++index)
        picker->setItemData(index, picker->itemText(index));
    picker->addItem(QStringLiteral("Uncategorized"), QString());
    picker->setCurrentIndex(picker->count() - 1);
    return picker;
}

QTableWidget *makeTable(const QStringList &headers) {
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
QWidget *makeEmptyState(QTableWidget *table, const QString &title, const QString &hint) {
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

// The highlighted row, or -1. currentRow() can be set by keyboard focus or a Ctrl+click
// deselect with nothing highlighted, so a destructive action must use the selection instead.
int selectedRow(const QTableWidget *table) {
    const QModelIndexList rows = table->selectionModel()->selectedRows();
    return rows.isEmpty() ? -1 : rows.first().row();
}

void fillRow(QTableWidget *table, int row, const QStringList &values) {
    for (int col = 0; col < values.size(); ++col) {
        auto *item = new QTableWidgetItem(values.at(col));
        item->setTextAlignment(Qt::Alignment(table->horizontalHeaderItem(col)->textAlignment()));
        table->setItem(row, col, item);
    }
}

void setExpenseTags(QTableWidget *table, int row, const ExpenseRow &expense) {
    if (expense.tags.isEmpty()) {
        table->removeCellWidget(row, 2);
        return;
    }
    auto *strip = new ExpenseTagStrip;
    strip->setExpense(expense);
    table->setCellWidget(row, 2, strip);
}

void fillDatedExpenses(QTableWidget *table, const QVector<ExpenseRow> &expenses) {
    table->setRowCount(expenses.size());
    for (int index = 0; index < expenses.size(); ++index) {
        const auto &expense = expenses.at(index);
        fillRow(table, index, {expense.date, expense.amount});
        setExpenseTags(table, index, expense);
    }
}

void alignColumns(QTableWidget *table, const QList<int> &moneyColumns) {
    for (int col = 0; col < table->columnCount(); ++col) {
        const auto alignment = moneyColumns.contains(col) ? Qt::AlignRight : Qt::AlignLeft;
        table->horizontalHeaderItem(col)->setTextAlignment(alignment | Qt::AlignVCenter);
    }
}

// The stylesheet's negative color, for table cells that a stylesheet property cannot reach.
QColor negativeColor() {
    const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
    return QColor(dark ? QStringLiteral("#ff8a80") : QStringLiteral("#b3261e"));
}

// The stylesheet's near-limit color, for the same reason.
QColor warningColor() {
    const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
    return QColor(dark ? QStringLiteral("#ffb74d") : QStringLiteral("#8a5300"));
}

QVBoxLayout *makePageLayout(QWidget *page) {
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(6, 6, 6, 12);
    layout->setSpacing(14);
    return layout;
}
}  // namespace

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

class WeeklySpendingPlot : public QWidget {
public:
    WeeklySpendingPlot() {
        setObjectName(QStringLiteral("weeklySpendingPlot"));
        setAccessibleName(QStringLiteral("Weekly spending chart, oldest week first"));
        setFixedHeight(142);
        for (auto &button : weekButtons_) {
            button = new QPushButton(this);
            button->setObjectName(QStringLiteral("weekColumn"));
            button->setFocusPolicy(Qt::StrongFocus);
            button->setCursor(Qt::PointingHandCursor);
        }
    }

    void setSpending(const WeeklySpending &spending) {
        spending_ = spending;
        QStringList weeks;
        for (int i = 0; i < WeeklySpending::weekCount; ++i) {
            const auto &week = spending_.weeks.at(i);
            const QString summary = QStringLiteral("%1, %2 spent").arg(week.period, week.amount);
            weeks.append(summary);
            weekButtons_[i]->setAccessibleName(QStringLiteral("Daily breakdown for %1").arg(summary));
            weekButtons_[i]->setToolTip(summary);
        }
        positionWeekButtons();
        setAccessibleDescription(weeks.join(QStringLiteral(". ")));
        update();
    }

    QPushButton *weekButton(int i) const { return weekButtons_.at(i); }

    void setColors(const QColor &accent, const QColor &grid, const QColor &muted) {
        accent_ = accent;
        grid_ = grid;
        muted_ = muted;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        const QFont labels = labelFont();
        const QFontMetrics metrics(labels, this);
        const QRectF plot = plotBounds(metrics);
        const qreal columnWidth = plot.width() / WeeklySpending::weekCount;
        const qreal labelHeight = metrics.height();

        QPainter painter(this);
        painter.setFont(labels);
        const std::array<QString, 3> ticks{spending_.topTick, spending_.middleTick, QStringLiteral("$0")};
        for (size_t index = 0; index < ticks.size(); ++index) {
            const qreal y = plot.top() + index * plot.height() / 2;
            painter.setPen(QPen(grid_, 1, index == ticks.size() - 1 ? Qt::SolidLine : Qt::DashLine));
            painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
            painter.setPen(muted_);
            const QRectF label(0, y - labelHeight / 2, plot.left() - 8, labelHeight);
            painter.drawText(label, Qt::AlignRight | Qt::AlignVCenter,
                             metrics.elidedText(ticks.at(index), Qt::ElideRight, int(label.width())));
        }

        painter.setRenderHint(QPainter::Antialiasing);
        const qreal barWidth = qMin(38.0, columnWidth * 0.52);
        QFont values = labels;
        values.setBold(true);
        const QFontMetrics valueMetrics(values, this);
        const int available = int(columnWidth) - 4;
        for (int index = 0; index < WeeklySpending::weekCount; ++index) {
            const auto &week = spending_.weeks.at(index);
            const qreal x = plot.left() + index * columnWidth;
            const qreal barHeight = week.fraction * plot.height();
            const qreal barTop = plot.bottom() - barHeight;
            if (barHeight > 0) {
                painter.setBrush(accent_);
                painter.setPen(Qt::NoPen);
                const QRectF bar(x + (columnWidth - barWidth) / 2, barTop, barWidth, barHeight);
                const qreal bottomRadius = qMin(3.0, qMin(bar.width(), bar.height()) / 2);
                const qreal topRadius = qMin(7.0, qMin(bar.width() / 2, bar.height() - bottomRadius));
                const qreal topDiameter = 2 * topRadius;
                const qreal bottomDiameter = 2 * bottomRadius;

                QPainterPath shape(QPointF(bar.left() + topRadius, bar.top()));
                shape.arcTo(bar.right() - topDiameter, bar.top(), topDiameter, topDiameter, 90, -90);
                shape.arcTo(bar.right() - bottomDiameter, bar.bottom() - bottomDiameter,
                            bottomDiameter, bottomDiameter, 0, -90);
                shape.arcTo(bar.left(), bar.bottom() - bottomDiameter,
                            bottomDiameter, bottomDiameter, -90, -90);
                shape.arcTo(bar.left(), bar.top(), topDiameter, topDiameter, 180, -90);
                shape.closeSubpath();
                painter.drawPath(shape);
            }
            painter.setPen(palette().color(QPalette::WindowText));
            painter.setFont(values);
            const QRectF amountRect(x, barTop - labelHeight - 3, columnWidth, labelHeight);
            painter.drawText(amountRect, Qt::AlignCenter,
                             valueMetrics.elidedText(week.amount, Qt::ElideRight, available));
            painter.setFont(labels);
            painter.setPen(muted_);
            const QRectF dateRect(x, plot.bottom() + 5, columnWidth, labelHeight);
            painter.drawText(dateRect, Qt::AlignCenter,
                             metrics.elidedText(week.startLabel, Qt::ElideRight, available));
        }
    }

    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        positionWeekButtons();
    }

private:
    void positionWeekButtons() {
        const QRectF plot = plotBounds(QFontMetrics(labelFont(), this));
        const qreal step = plot.width() / WeeklySpending::weekCount;
        for (int i = 0; i < WeeklySpending::weekCount; ++i) {
            const int left = qRound(plot.left() + i * step);
            const int right = qRound(plot.left() + (i + 1) * step);
            weekButtons_[i]->setGeometry(left, 0, right - left, height());
        }
    }
    std::array<QPushButton *, WeeklySpending::weekCount> weekButtons_{};

    QFont labelFont() const {
        QFont labels = font();
        labels.setPointSize(11);
        return labels;
    }

    QRectF plotBounds(const QFontMetrics &metrics) const {
        const int tickWidth = qMax(metrics.horizontalAdvance(spending_.topTick),
                                   metrics.horizontalAdvance(spending_.middleTick));
        const int left = qMin(width() / 4, tickWidth + 12);
        const int top = metrics.height() + 4;
        const int bottom = height() - metrics.height() - 6;
        return QRectF(left, top, width() - left, bottom - top);
    }

    WeeklySpending spending_;
    QColor accent_;
    QColor grid_;
    QColor muted_;
};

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

// Monthly income and one row per fixed bill. The first-run sheet and the Recurring page each
// hold one. It passes the text exactly as typed; the controller parses and checks it.
class IncomePlanForm : public QWidget {
public:
    IncomePlanForm() {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(10);

        auto *incomeCard = new QWidget;
        incomeCard->setObjectName(QStringLiteral("incomeAmountCard"));
        auto *incomeLayout = new QVBoxLayout(incomeCard);
        incomeLayout->setContentsMargins(14, 10, 14, 10);
        incomeLayout->setSpacing(3);
        auto *incomeLabel = makeLabel(QStringLiteral("Monthly income"), 11, false, true);
        incomeLayout->addWidget(incomeLabel);
        auto *incomeRow = new QHBoxLayout;
        incomeRow->setSpacing(4);
        incomeRow->addWidget(makeLabel(QStringLiteral("$"), 24, true, true));
        income_ = new QLineEdit;
        income_->setObjectName(QStringLiteral("monthlyIncome"));
        income_->setAccessibleName(QStringLiteral("Monthly income ($)"));
        income_->setAccessibleDescription(QStringLiteral("Optional. Leave blank if it changes."));
        income_->setPlaceholderText(QStringLiteral("0.00"));
        income_->setFixedHeight(44);
        QFont incomeFont = income_->font();
        incomeFont.setPointSize(24);
        incomeFont.setBold(true);
        income_->setFont(incomeFont);
        incomeLabel->setBuddy(income_);
        incomeRow->addWidget(income_, 1);
        incomeLayout->addLayout(incomeRow);
        layout->addWidget(incomeCard);
        layout->addWidget(makeLabel(QStringLiteral("Leave it blank if your income changes month "
                                                   "to month."), 11, false, true));

        auto *billsHeading = new QHBoxLayout;
        billsHeading->addWidget(makeLabel(QStringLiteral("Fixed bills"), 13, true), 1);
        addBill_ = makeButton(QStringLiteral("Add bill"));
        addBill_->setObjectName(QStringLiteral("addBill"));
        addBill_->setMinimumHeight(44);
        addBill_->setAutoDefault(false);
        connect(addBill_, &QPushButton::clicked, this, [this] {
            addRow({});
            rows_.constLast().name->setFocus();
        });
        billsHeading->addWidget(addBill_);
        layout->addSpacing(4);
        layout->addLayout(billsHeading);
        rowsLayout_ = new QVBoxLayout;
        rowsLayout_->setSpacing(8);
        layout->addLayout(rowsLayout_);
        noBills_ = makeLabel(QStringLiteral("No fixed bills."), 11, false, true);
        layout->addWidget(noBills_);
        layout->addWidget(makeLabel(QStringLiteral("A bill with no amount is left out."),
                                    11, false, true));
    }

    QLineEdit *incomeField() const { return income_; }

    void setForm(const IncomeForm &form) {
        income_->setText(form.monthlyIncome);
        while (!rows_.isEmpty()) removeRow(rows_.constFirst().container);
        for (const BillEntry &bill : form.bills) addRow(bill);
    }

    QString incomeText() const { return income_->text(); }

    QVector<BillEntry> bills() const {
        QVector<BillEntry> entries;
        for (const BillRowFields &row : rows_)
            entries.append({row.name->text(), row.amount->text()});
        return entries;
    }

private:
    struct BillRowFields {
        QWidget *container;
        QLineEdit *name;
        QLineEdit *amount;
    };

    void addRow(const BillEntry &bill) {
        auto *container = new QWidget;
        auto *row = new QHBoxLayout(container);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);
        auto *name = new QLineEdit(bill.name);
        name->setProperty("formField", true);
        name->setPlaceholderText(QStringLiteral("Bill name"));
        name->setAccessibleName(QStringLiteral("Bill name"));
        name->setMinimumHeight(44);
        auto *amount = new QLineEdit(bill.amount);
        amount->setProperty("formField", true);
        amount->setPlaceholderText(QStringLiteral("$0.00"));
        amount->setAccessibleName(bill.name.isEmpty()
                                      ? QStringLiteral("Bill amount ($)")
                                      : QStringLiteral("%1 amount ($)").arg(bill.name));
        amount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        amount->setMinimumHeight(44);
        amount->setFixedWidth(112);
        connect(name, &QLineEdit::textChanged, amount, [amount](const QString &text) {
            amount->setAccessibleName(text.trimmed().isEmpty()
                                          ? QStringLiteral("Bill amount ($)")
                                          : QStringLiteral("%1 amount ($)").arg(text.trimmed()));
        });
        auto *remove = new QPushButton(QStringLiteral("✕"));
        remove->setObjectName(QStringLiteral("removeBill"));
        remove->setFixedSize(44, 44);
        remove->setAutoDefault(false);
        remove->setToolTip(QStringLiteral("Remove bill"));
        remove->setAccessibleName(bill.name.isEmpty() ? QStringLiteral("Remove bill")
                                                      : QStringLiteral("Remove %1").arg(bill.name));
        connect(name, &QLineEdit::textChanged, remove, [remove](const QString &text) {
            remove->setAccessibleName(text.trimmed().isEmpty()
                                          ? QStringLiteral("Remove bill")
                                          : QStringLiteral("Remove %1").arg(text.trimmed()));
        });
        connect(remove, &QPushButton::clicked, this, [this, container] {
            removeRow(container);
            addBill_->setFocus();
        });
        row->addWidget(name, 1);
        row->addWidget(amount);
        row->addWidget(remove);
        rowsLayout_->addWidget(container);
        rows_.append({container, name, amount});
        noBills_->setVisible(false);
        updateGeometry();
    }

    void removeRow(QWidget *container) {
        for (qsizetype i = 0; i < rows_.size(); ++i) {
            if (rows_.at(i).container != container) continue;
            rows_.removeAt(i);
            break;
        }
        rowsLayout_->removeWidget(container);
        container->deleteLater();
        noBills_->setVisible(rows_.isEmpty());
        updateGeometry();
    }

    QLineEdit *income_;
    QPushButton *addBill_;
    QVBoxLayout *rowsLayout_;
    QLabel *noBills_;
    QVector<BillRowFields> rows_;
};

// A sheet that slides up from the bottom over the pages: the expense form and the first-run
// income setup both use it.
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

    void open(QWidget *source, QWidget *firstField) {
        if (isVisible()) return;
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

BudgetView::BudgetView(BudgetController &controller, QWidget *parent)
    : QWidget(parent), controller_(controller) {
    setWindowTitle(QStringLiteral("SCU Student Budget"));
    QFont bodyFont = font();
    bodyFont.setPointSize(12);
    setFont(bodyFont);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 10, 14, 12);
    layout->setSpacing(12);

    pages_ = new BudgetPageStack;
    mainPage_ = new QWidget;
    auto *mainLayout = new QVBoxLayout(mainPage_);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(6);
    pages_->addWidget(mainPage_);
    budgetOverviewPage_ = makeBudgetOverviewPage();
    pages_->addWidget(budgetOverviewPage_);
    budgetEditorPage_ = makeBudgetEditor();
    pages_->addWidget(budgetEditorPage_);
    expenseHistoryPage_ = makeExpenseHistoryPage();
    pages_->addWidget(expenseHistoryPage_);
    recurringPage_ = makeRecurringPage();
    pages_->addWidget(recurringPage_);
    layout->addWidget(pages_, 1);

    auto *navigation = new NavigationTabs;
    tabs_ = navigation;
    tabs_->setObjectName(QStringLiteral("navigationTabs"));
    tabs_->setAccessibleName(QStringLiteral("Main navigation"));
    tabs_->tabBar()->setObjectName(QStringLiteral("mainNavigation"));
    tabs_->setIconSize(QSize(16, 16));
    const int homeTab = tabs_->addTab(makeHomePage(), QIcon::fromTheme(QStringLiteral("house")),
                                      QStringLiteral("Home"));
    // Reserve the middle slot for the action so Home and Budgets still sit around the +.
    const int expenseSlot = tabs_->addTab(new QWidget, QString());
    tabs_->setTabEnabled(expenseSlot, false);
    connect(recentExpensesAction_, &QPushButton::clicked, this, [this] {
        if (expensesTable_->rowCount() == 0) {
            openExpenseSheet(recentExpensesAction_);
            return;
        }
        setInlineMessage(historyFeedback_, {}, false);
        pages_->showPage(expenseHistoryPage_);
        expensesTable_->setFocus();
    });
    const int budgetsTab = tabs_->addTab(makeBudgetsPage(), QIcon::fromTheme(QStringLiteral("wallet.bifold")),
                                         QStringLiteral("Budgets"));
    auto *expenseButton = navigation->addExpenseButton(expenseSlot);
    connect(expenseButton, &QToolButton::clicked, this, [this, expenseButton] {
        openExpenseSheet(expenseButton);
    });
    connect(addBudgetAction_, &QPushButton::clicked, this, [this, budgetsTab] {
        tabs_->setCurrentIndex(budgetsTab);
        openBudgetEditor(-1);
    });
    connect(tabs_, &QTabWidget::currentChanged, this, [this, homeTab](int tab) {
        if (tab == homeTab) showHome(controller_.screen());
    });
    feedback_ = new QLabel;
    feedback_->setAccessibleDescription(QStringLiteral("Status"));
    feedback_->setWordWrap(true);
    feedback_->hide();
    auto *header = new QHBoxLayout;
    header->setContentsMargins(8, 0, 8, 0);
    auto *pageTitle = makeLabel(tabs_->tabText(homeTab), 28, true);
    connect(tabs_, &QTabWidget::currentChanged, pageTitle, [pageTitle, navigation](int index) {
        pageTitle->setText(navigation->tabText(index));
    });
    header->addWidget(pageTitle);
    header->addStretch();
    newBudgetAction_ = makeButton(QStringLiteral("Add budget"));
    newBudgetAction_->setObjectName(QStringLiteral("newBudgetAction"));
    newBudgetAction_->hide();
    connect(newBudgetAction_, &QPushButton::clicked, this, [this] { openBudgetEditor(-1); });
    connect(tabs_, &QTabWidget::currentChanged, this, [this, budgetsTab](int tab) {
        newBudgetAction_->setVisible(tab == budgetsTab);
    });
    header->addWidget(newBudgetAction_);
    header->addWidget(navigation->makeSettingsButton(controller_), 0, Qt::AlignTop);
    mainLayout->addLayout(header);
    mainLayout->addWidget(feedback_);
    mainLayout->addWidget(tabs_, 1);
    expenseSheet_ = new ExpenseSheet(pages_, makeExpenseForm(), this);
    incomeSetupSheet_ = new ExpenseSheet(pages_, makeIncomeSetupForm(), this,
                                         QStringLiteral("Set up your month"));
    incomeSetupSheet_->setDismissHandler([this] { skipIncomeSetup(); });
    const QSize startupSize(500, 700);
    updateResponsiveLayout(startupSize.width());
    applyAppearance();
#if defined(Q_OS_MACOS) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    if (isWindow()) {
        setWindowFlags(windowFlags() | Qt::ExpandedClientAreaHint | Qt::NoTitleBarBackgroundHint);
        // Initialize the native title bar before setting the full window size.
        create();
    }
#endif
    resize(startupSize);
}

QWidget *BudgetView::makeDailySpendingCard() {
    auto *card = new QWidget;
    card->setObjectName(QStringLiteral("dailySpendingCard"));
    card->setProperty("pageCard", true);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 14, 16, 16);
    layout->setSpacing(4);
    auto *header = new QHBoxLayout;
    header->setSpacing(4);
    backToWeeks_ = new QPushButton(QStringLiteral("‹  Back to weeks"));
    backToWeeks_->setProperty("pageBack", true);
    backToWeeks_->setFlat(true);
    header->addWidget(backToWeeks_, 0, Qt::AlignLeft);
    header->addStretch();
    connect(backToWeeks_, &QPushButton::clicked, this, [this] {
        dailyCard_->hide();
        weeklyCard_->show();
        const int i = qBound(0, WeeklySpending::weekCount - 1 + dailyWeekOffset_,
                             WeeklySpending::weekCount - 1);
        weeklySpendingPlot_->weekButton(i)->setFocus();
    });
    auto weekButton = [this, header](const QString &text, const QString &name, int step) {
        auto *button = new QPushButton(text);
        button->setProperty("weekButton", true);
        button->setAccessibleName(name);
        button->setToolTip(name);
        button->setFixedSize(30, 28);
        header->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, step] {
            dailyWeekOffset_ += step;
            refreshDailyWeek();
        });
        return button;
    };
    earlierWeek_ = weekButton(QStringLiteral("‹"), QStringLiteral("Previous seven days"), -1);
    laterWeek_ = weekButton(QStringLiteral("›"), QStringLiteral("Next seven days"), 1);
    layout->addLayout(header);
    layout->addWidget(makeLabel(QStringLiteral("Daily spending"), 17, true));
    dailyTotal_ = makeLabel({}, 24, true);
    dailyTotal_->setAccessibleName(QStringLiteral("Spending for the seven-day period"));
    layout->addWidget(dailyTotal_);
    dailyPeriod_ = makeLabel({}, 11, false, true);
    layout->addWidget(dailyPeriod_);
    layout->addSpacing(6);
    auto *rows = new QGridLayout;
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setHorizontalSpacing(10);
    rows->setVerticalSpacing(5);
    rows->setColumnStretch(1, 1);
    for (int i = 0; i < 7; ++i) {
        auto &row = dailyRows_[i];
        row.day = makeLabel({}, 12);
        row.amount = makeLabel({}, 12);
        row.bar = makeSpendingProgress({}, 6);
        rows->addWidget(row.day, i, 0);
        rows->addWidget(row.bar, i, 1);
        rows->addWidget(row.amount, i, 2, Qt::AlignRight);
    }
    layout->addLayout(rows);
    return card;
}

void BudgetView::refreshDailyWeek() {
    const auto week = controller_.dailySpending(dailyAsOf_.addDays(7LL * dailyWeekOffset_));
    dailyTotal_->setText(week.total);
    dailyPeriod_->setText(week.period);
    earlierWeek_->setEnabled(week.hasEarlier);
    laterWeek_->setEnabled(dailyWeekOffset_ < 0);
    for (int i = 0; i < 7; ++i) {
        auto &row = dailyRows_[i];
        const auto &day = week.days[i];
        row.day->setText(day.day);
        row.amount->setText(day.amount);
        row.bar->setValue(day.percentOfPeak);
        row.bar->setAccessibleName(QStringLiteral("%1, %2 spent").arg(day.day, day.amount));
        for (QLabel *label : {row.day, row.amount}) {
            label->setProperty("muted", day.percentOfPeak == 0);
            label->style()->unpolish(label);
            label->style()->polish(label);
        }
    }
}

QWidget *BudgetView::makeHomePage() {
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("homeScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("homePage"));
    auto *layout = makePageLayout(page);

    auto *balanceCard = new QWidget;
    balanceCard->setObjectName(QStringLiteral("balanceCard"));
    auto *balance = new QVBoxLayout(balanceCard);
    balance->setContentsMargins(20, 16, 20, 18);
    balance->setSpacing(4);
    allowanceHeading_ = makeLabel({}, 13, true);
    heroAmount_ = makeLabel({}, 42, true);
    heroDetail_ = makeLabel({}, 12, false, true);
    heroDetail_->setWordWrap(true);
    balance->addWidget(allowanceHeading_);
    balance->addWidget(heroAmount_);
    balance->addWidget(heroDetail_);
    layout->addWidget(balanceCard);

    homeColumns_ = new QHBoxLayout;
    homeColumns_->setSpacing(12);
    auto *budgetPanel = new QWidget;
    budgetPanel->setProperty("pageCard", true);
    auto *budgets = new QVBoxLayout(budgetPanel);
    budgets->setContentsMargins(16, 14, 16, 12);
    budgets->setSpacing(6);
    budgets->addWidget(makeLabel(QStringLiteral("Active budgets"), 17, true));
    activeBudgetRows_ = new QVBoxLayout;
    activeBudgetRows_->setSpacing(0);
    budgets->addLayout(activeBudgetRows_);

    activeBudgetsEmpty_ = new QWidget;
    auto *empty = new QHBoxLayout(activeBudgetsEmpty_);
    empty->setContentsMargins(0, 5, 0, 4);
    empty->setSpacing(10);
    homeMascot_ = new QLabel;
    homeMascot_->setPixmap(QPixmap(QStringLiteral(":/ui/student-mascot.png")));
    homeMascot_->setScaledContents(true);
    homeMascot_->setFixedSize(54, 54);
    empty->addWidget(homeMascot_);
    auto *emptyContent = new QVBoxLayout;
    emptyContent->setSpacing(5);
    activeBudgetsEmptyTitle_ = makeLabel(QString(), 12, true);
    emptyContent->addWidget(activeBudgetsEmptyTitle_);
    addBudgetAction_ = makeButton(QStringLiteral("Add a budget"), true);
    emptyContent->addWidget(addBudgetAction_, 0, Qt::AlignLeft);
    empty->addLayout(emptyContent);
    empty->addStretch();
    budgets->addWidget(activeBudgetsEmpty_);

    auto *budgetColumn = new QWidget;
    auto *budgetCards = new QVBoxLayout(budgetColumn);
    budgetCards->setContentsMargins(0, 0, 0, 0);
    budgetCards->setSpacing(12);
    budgetCards->addWidget(budgetPanel);
    homeColumns_->addWidget(budgetColumn, 6, Qt::AlignTop);

    weeklyCard_ = new QWidget;
    weeklyCard_->setObjectName(QStringLiteral("weeklySpending"));
    weeklyCard_->setProperty("pageCard", true);
    auto *weeklyLayout = new QVBoxLayout(weeklyCard_);
    weeklyLayout->setContentsMargins(16, 14, 16, 14);
    weeklyLayout->setSpacing(5);

    auto *weeklyHeader = new QHBoxLayout;
    auto *weeklyHeading = new QVBoxLayout;
    weeklyHeading->setSpacing(2);
    weeklyHeading->addWidget(makeLabel(QStringLiteral("Weekly spending"), 17, true));
    weeklySpendingPeriod_ = makeLabel(QString(), 11, false, true);
    weeklySpendingPeriod_->setObjectName(QStringLiteral("weeklySpendingPeriod"));
    weeklySpendingPeriod_->setWordWrap(true);
    weeklyHeading->addWidget(weeklySpendingPeriod_);
    weeklyHeader->addLayout(weeklyHeading);
    weeklySpendingTotal_ = makeLabel(QString(), 11, false, true);
    weeklySpendingTotal_->setObjectName(QStringLiteral("weeklySpendingTotal"));
    weeklySpendingTotal_->setWordWrap(true);
    weeklySpendingTotal_->setAlignment(Qt::AlignRight | Qt::AlignTop);
    weeklyHeader->addWidget(weeklySpendingTotal_, 1, Qt::AlignTop);
    weeklyLayout->addLayout(weeklyHeader);

    weeklySpendingPlot_ = new WeeklySpendingPlot;
    weeklyLayout->addWidget(weeklySpendingPlot_);
    weeklySpendingEmpty_ = makeLabel(QStringLiteral("No spending in the past four weeks."),
                                    11, false, true);
    weeklySpendingEmpty_->setWordWrap(true);
    weeklyLayout->addWidget(weeklySpendingEmpty_);
    weekHint_ = makeLabel(QStringLiteral("Select a week to see daily spending"), 11, false, true);
    weeklyLayout->addWidget(weekHint_);
    budgetCards->addWidget(weeklyCard_);
    dailyCard_ = makeDailySpendingCard();
    budgetCards->addWidget(dailyCard_);
    dailyCard_->hide();
    for (int i = 0; i < WeeklySpending::weekCount; ++i) {
        connect(weeklySpendingPlot_->weekButton(i), &QPushButton::clicked, this, [this, i] {
            dailyWeekOffset_ = i - (WeeklySpending::weekCount - 1);
            refreshDailyWeek();
            weeklyCard_->hide();
            dailyCard_->show();
            backToWeeks_->setFocus();
        });
    }

    auto *activityPanel = new QWidget;
    activityPanel->setProperty("pageCard", true);
    auto *activity = new QVBoxLayout(activityPanel);
    activity->setContentsMargins(16, 12, 16, 14);
    activity->setSpacing(0);
    auto *heading = new QHBoxLayout;
    auto *recentTitle = makeLabel(QStringLiteral("Recent transactions"), 17, true);
    recentTitle->setWordWrap(true);
    heading->addWidget(recentTitle);
    heading->addStretch();
    recentExpensesAction_ = new QPushButton;
    recentExpensesAction_->setObjectName(QStringLiteral("recentExpensesAction"));
    recentExpensesAction_->setFlat(true);
    heading->addWidget(recentExpensesAction_);
    activity->addLayout(heading);

    for (auto &expense : recentExpenses_) {
        expense.container = new QWidget;
        expense.container->setProperty("recentExpenseRow", true);
        auto *row = new QHBoxLayout(expense.container);
        row->setContentsMargins(0, 9, 0, 9);
        row->setSpacing(10);
        expense.glyph = new CategoryGlyph;
        row->addWidget(expense.glyph);
        expense.category = makeLabel(QString(), 12);
        expense.category->setTextFormat(Qt::PlainText);
        expense.date = makeLabel(QString(), 11, false, true);
        expense.amount = makeLabel(QString(), 12, true);
        auto *details = new QVBoxLayout;
        details->setSpacing(2);
        details->addWidget(expense.category);
        details->addWidget(expense.date);
        expense.tags = new ExpenseTagStrip;
        expense.tags->setFixedHeight(24);
        details->addWidget(expense.tags);
        row->addLayout(details, 1);
        row->addWidget(expense.amount);
        activity->addWidget(expense.container);
    }
    recentExpensesEmpty_ = makeLabel(QStringLiteral("No expenses yet."), 12, false, true);
    activity->addWidget(recentExpensesEmpty_);
    homeColumns_->addWidget(activityPanel, 5, Qt::AlignTop);
    layout->addLayout(homeColumns_);
    layout->addStretch(1);
    scroll->setWidget(page);
    return scroll;
}

QWidget *BudgetView::makeBudgetOverviewPage() {
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("budgetOverviewPage"));
    auto *layout = makePageLayout(page);

    budgetOverviewBack_ = makeButton(QStringLiteral("← Home"));
    budgetOverviewBack_->setObjectName(QStringLiteral("budgetOverviewBack"));
    budgetOverviewBack_->setAccessibleName(QStringLiteral("Back to Home"));
    budgetOverviewBack_->setFlat(true);
    layout->addWidget(budgetOverviewBack_, 0, Qt::AlignLeft);
    connect(budgetOverviewBack_, &QPushButton::clicked, this, &BudgetView::closeBudgetOverview);
    auto *backShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), page);
    backShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(backShortcut, &QShortcut::activated, this, &BudgetView::closeBudgetOverview);

    auto *heading = new QVBoxLayout;
    heading->setSpacing(4);
    budgetOverviewTitle_ = makeLabel(QString(), 23, true);
    budgetOverviewTitle_->setObjectName(QStringLiteral("budgetOverviewTitle"));
    budgetOverviewTitle_->setTextFormat(Qt::PlainText);
    budgetOverviewTitle_->setWordWrap(true);
    heading->addWidget(budgetOverviewTitle_);
    budgetOverviewPeriod_ = makeLabel(QString(), 11, false, true);
    budgetOverviewPeriod_->setWordWrap(true);
    heading->addWidget(budgetOverviewPeriod_);
    layout->addLayout(heading);

    auto *summary = new QWidget;
    summary->setObjectName(QStringLiteral("budgetOverviewSummary"));
    auto *amounts = new QVBoxLayout(summary);
    amounts->setContentsMargins(18, 14, 18, 14);
    amounts->setSpacing(8);
    amounts->addWidget(makeLabel(QStringLiteral("Budget amount"), 12, true));
    budgetOverviewAmount_ = makeLabel(QString(), 30, true);
    budgetOverviewAmount_->setObjectName(QStringLiteral("budgetOverviewAmount"));
    budgetOverviewAmount_->setWordWrap(true);
    amounts->addWidget(budgetOverviewAmount_);

    auto *totals = new QHBoxLayout;
    budgetOverviewSpent_ = makeLabel(QString(), 12, true);
    budgetOverviewSpent_->setObjectName(QStringLiteral("budgetOverviewSpent"));
    budgetOverviewSpent_->setWordWrap(true);
    totals->addWidget(budgetOverviewSpent_);
    budgetOverviewBalance_ = makeLabel(QString(), 12, true);
    budgetOverviewBalance_->setWordWrap(true);
    budgetOverviewBalance_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    totals->addWidget(budgetOverviewBalance_);
    amounts->addLayout(totals);
    layout->addWidget(summary);

    budgetManagement_ = new QWidget;
    auto *actions = new QHBoxLayout(budgetManagement_);
    actions->setContentsMargins(0, 0, 0, 0);
    editBudgetAction_ = makeButton(QStringLiteral("Edit budget"));
    auto *remove = makeButton(QStringLiteral("Delete budget"));
    remove->setProperty("destructive", true);
    actions->addWidget(editBudgetAction_);
    actions->addWidget(remove);
    connect(editBudgetAction_, &QPushButton::clicked, this, [this] { openBudgetEditor(overviewRow_); });
    connect(remove, &QPushButton::clicked, this, [this] { controller_.requestDeleteBudget(overviewRow_); });
    layout->addWidget(budgetManagement_);
    overviewFeedback_ = makeLabel(QString(), 12);
    overviewFeedback_->setWordWrap(true);
    overviewFeedback_->hide();
    layout->addWidget(overviewFeedback_);

    layout->addWidget(makeLabel(QStringLiteral("Transactions"), 17, true));
    budgetOverviewTransactions_ = makeTable(
        {QStringLiteral("Date"), QStringLiteral("Amount"), QStringLiteral("Tags")});
    budgetOverviewTransactions_->setObjectName(QStringLiteral("budgetOverviewTransactions"));
    budgetOverviewTransactions_->setAccessibleName(QStringLiteral("Budget transactions"));
    budgetOverviewTransactions_->setAccessibleDescription(QStringLiteral("Newest first."));
    budgetOverviewTransactions_->setSelectionMode(QAbstractItemView::NoSelection);
    alignColumns(budgetOverviewTransactions_, {1});
    auto *columns = budgetOverviewTransactions_->horizontalHeader();
    columns->setMinimumSectionSize(0);
    columns->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    columns->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    columns->moveSection(2, 1);
    budgetOverviewEmpty_ = makeEmptyState(budgetOverviewTransactions_,
        QStringLiteral("No transactions yet"),
        QStringLiteral("Expenses must match the category and dates."));
    layout->addWidget(budgetOverviewTransactions_, 1);
    return page;
}

void BudgetView::openBudgetOverview(int row, QPushButton *source, bool fromBudgets) {
    const auto budget = controller_.budgetDetails(row);
    if (!budget) return;

    overviewRow_ = row;
    budgetManagement_->setVisible(fromBudgets);
    budgetOverviewBack_->setText(fromBudgets ? QStringLiteral("← Budgets") : QStringLiteral("← Home"));
    budgetOverviewBack_->setAccessibleName(fromBudgets ? QStringLiteral("Back to Budgets")
                                                 : QStringLiteral("Back to Home"));
    setInlineMessage(overviewFeedback_, {}, false);
    budgetOverviewSource_ = source;
    budgetOverviewTitle_->setText(budget->category);
    budgetOverviewPeriod_->setText(fromBudgets ? QStringLiteral("%1 · %2 planned per day")
                                               .arg(budget->period, budget->plannedPerDay)
                                         : budget->period);
    budgetOverviewAmount_->setText(budget->totalBudget);
    budgetOverviewSpent_->setText(QStringLiteral("%1 spent").arg(budget->totalSpent));
    budgetOverviewBalance_->setText(budget->balance);
    budgetOverviewBalance_->setProperty("negative", budget->overBudget);
    budgetOverviewBalance_->style()->unpolish(budgetOverviewBalance_);
    budgetOverviewBalance_->style()->polish(budgetOverviewBalance_);
    fillDatedExpenses(budgetOverviewTransactions_, budget->expenses);
    budgetOverviewEmpty_->setVisible(budget->expenses.isEmpty());
    pages_->showPage(budgetOverviewPage_, fromBudgets ? kBudgetEntranceDuration : kNavigationFadeDuration);
    budgetOverviewTransactions_->scrollToTop();
    budgetOverviewBack_->setFocus();
}

void BudgetView::closeBudgetOverview() {
    pages_->showPage(mainPage_);
    if (budgetOverviewSource_) budgetOverviewSource_->setFocus();
    budgetOverviewSource_.clear();
    overviewRow_ = -1;
}

QWidget *BudgetView::makeActiveBudgetRow(const ActiveBudgetRow &budget) {
    auto *widget = new QWidget;
    widget->setProperty("homeBudgetRow", true);
    auto *layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 6, 0, 8);
    layout->setSpacing(4);

    auto *heading = new QHBoxLayout;
    QString categoryText = budget.category;
    categoryText.replace(QStringLiteral("&"), QStringLiteral("&&"));
    auto *category = new QPushButton(categoryText);
    category->setObjectName(QStringLiteral("homeBudgetLink"));
    category->setFlat(true);
    category->setIcon(category_->itemIcon(category_->findText(budget.category)));
    category->setIconSize(QSize(16, 16));
    category->setAccessibleName(QStringLiteral("View budget overview for %1").arg(budget.category));
    connect(category, &QPushButton::clicked, this, [this, category, row = budget.shownRow] {
        openBudgetOverview(row, category, false);
    });
    heading->addWidget(category, 0, Qt::AlignLeft);
    heading->addStretch();
    auto *amount = makeLabel(budget.balance, 12, true);
    amount->setProperty("negative", budget.overBudget);
    amount->setProperty("warning", budget.nearLimit);
    if (budget.nearLimit) amount->setToolTip(QStringLiteral("Near this budget's limit."));
    heading->addWidget(amount);
    layout->addLayout(heading);

    auto *progress = makeSpendingProgress(QStringLiteral("%1 budget used").arg(budget.category), 4);
    progress->setProperty("negative", budget.overBudget);
    progress->setProperty("warning", budget.nearLimit);
    progress->setValue(budget.spendingPercent);
    layout->addWidget(progress);
    return widget;
}

QWidget *BudgetView::makeBudgetsPage() {
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("budgetsScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    // Fade only the visible list. Cards stay clickable and keep their scroll position.
    auto *opacity = new QGraphicsOpacityEffect(scroll);
    opacity->setEnabled(false);
    scroll->viewport()->setGraphicsEffect(opacity);
    auto *entrance = new QPropertyAnimation(opacity, "opacity", scroll);
    entrance->setDuration(kBudgetEntranceDuration);
    entrance->setStartValue(0.15);
    entrance->setEndValue(1.0);
    entrance->setEasingCurve(QEasingCurve::OutQuad);
    connect(entrance, &QAbstractAnimation::stateChanged, opacity,
            [opacity](QAbstractAnimation::State state) {
                opacity->setEnabled(state == QAbstractAnimation::Running);
            });
    connect(tabs_, &QTabWidget::currentChanged, scroll, [this, scroll, entrance](int tab) {
        entrance->stop();
        if (tabs_->widget(tab) == scroll && scroll->isVisible() &&
            navigationSettings().value(kAnimateTabChanges, true).toBool() &&
            allowsNavigationAnimation(*scroll))
            entrance->start();
    });
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("budgetsPage"));
    auto *layout = makePageLayout(page);
    layout->setSizeConstraint(QLayout::SetMinimumSize);
    layout->setSpacing(12);
    layout->addWidget(makeMonthlyMoneyCard());
    budgetCards_ = new QVBoxLayout;
    budgetCards_->setSpacing(12);
    layout->addLayout(budgetCards_);
    budgetsEmpty_ = new QWidget;
    budgetsEmpty_->setProperty("pageCard", true);
    auto *empty = new QVBoxLayout(budgetsEmpty_);
    empty->setContentsMargins(20, 20, 20, 20);
    empty->addWidget(makeLabel(QStringLiteral("No budgets yet"), 17, true));
    auto *hint = makeLabel(QStringLiteral("Choose Add budget to set a spending limit."), 12, false, true);
    hint->setWordWrap(true);
    empty->addWidget(hint);
    layout->addWidget(budgetsEmpty_);
    layout->addStretch();
    scroll->setWidget(page);
    return scroll;
}

QPushButton *BudgetView::makeBudgetCard(const BudgetRow &budget, int row, bool showPeriod) {
    auto *card = new BudgetCard;
    card->setObjectName(QStringLiteral("budgetCard"));
    card->setFocusPolicy(Qt::StrongFocus);
    card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    card->setCursor(Qt::PointingHandCursor);
    card->setAccessibleName(budget.category);
    const QString spending = QStringLiteral("%1 of %2 spent").arg(budget.spent, budget.total);
    card->setAccessibleDescription(QStringLiteral("%1. %2. %3. Open budget details.")
                                       .arg(budget.balance, spending, budget.period));
    auto *content = new QVBoxLayout(card);
    content->setContentsMargins(17, 13, 17, 14);
    content->setSpacing(7);
    auto *heading = new QHBoxLayout;
    heading->setSpacing(9);
    auto *glyph = new CategoryGlyph;
    glyph->setIcon(category_->itemIcon(category_->findText(budget.category)));
    heading->addWidget(glyph);
    auto *title = makeLabel(budget.category, 15, true);
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);
    heading->addWidget(title, 1);
    heading->addWidget(makeLabel(QStringLiteral("›"), 20, false, true));
    content->addLayout(heading);
    if (showPeriod) content->addWidget(makeLabel(budget.period, 11, false, true));
    auto *balance = makeLabel(budget.balance, 24, true);
    balance->setWordWrap(true);
    balance->setProperty("negative", budget.overBudget);
    balance->setProperty("warning", budget.nearLimit);
    content->addWidget(balance);
    auto *progress = makeSpendingProgress(QStringLiteral("%1 budget used").arg(budget.category), 7);
    progress->setValue(budget.spendingPercent);
    progress->setProperty("negative", budget.overBudget);
    progress->setProperty("warning", budget.nearLimit);
    content->addWidget(progress);
    auto *caption = makeLabel(spending, 12, false, true);
    caption->setWordWrap(true);
    content->addWidget(caption);
    for (auto *child : card->findChildren<QWidget *>())
        child->setAttribute(Qt::WA_TransparentForMouseEvents);
    connect(card, &QPushButton::clicked, this, [this, card, row] { openBudgetOverview(row, card, true); });
    return card;
}

QWidget *BudgetView::makeBudgetEditor() {
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("budgetEditor"));
    auto *layout = makePageLayout(page);
    auto *cancel = makeButton(QStringLiteral("Cancel"));
    cancel->setProperty("pageBack", true);
    layout->addWidget(cancel, 0, Qt::AlignLeft);
    connect(cancel, &QPushButton::clicked, this, &BudgetView::cancelBudgetEditor);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), page);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &BudgetView::cancelBudgetEditor);
    editorTitle_ = makeLabel(QString(), 23, true);
    layout->addWidget(editorTitle_);
    auto *box = new QWidget;
    box->setProperty("pageCard", true);
    auto *fields = new QVBoxLayout(box);
    fields->setContentsMargins(16, 16, 16, 16);
    fields->setSpacing(12);
    auto *form = makeForm();
    category_ = makeCategoryPicker();
    budgetAmount_ = new QLineEdit;
    budgetAmount_->setProperty("amountField", true);
    budgetAmount_->setPlaceholderText(QStringLiteral("250.00"));
    startDate_ = makeDateEdit(QDate::currentDate());
    endDate_ = makeDateEdit(QDate::currentDate().addMonths(1));
    addField(form, QStringLiteral("Category"), category_);
    addField(form, QStringLiteral("Amount ($)"), budgetAmount_);
    addField(form, QStringLiteral("Start date"), startDate_);
    addField(form, QStringLiteral("End date"), endDate_);
    fields->addLayout(form);
    editorFeedback_ = makeLabel(QString(), 12);
    editorFeedback_->setWordWrap(true);
    fields->addWidget(editorFeedback_);
    saveBudgetAction_ = makeButton(QString(), true);
    fields->addWidget(saveBudgetAction_);
    connect(saveBudgetAction_, &QPushButton::clicked, this, &BudgetView::saveBudget);
    layout->addWidget(box);
    layout->addStretch();
    return page;
}

void BudgetView::openBudgetEditor(int row) {
    const auto form = controller_.budgetForm(row);
    if (row >= 0 && !form) return;
    editingRow_ = row;
    // Some older files have a category outside the current picker.
    const int previous = category_->findData(true);
    if (previous >= 0) category_->removeItem(previous);
    if (form && category_->findText(form->category) < 0)
        category_->addItem(form->category, true);
    category_->setCurrentIndex(form ? category_->findText(form->category) : 0);
    budgetAmount_->setText(form ? form->amount : QString());
    const QDate today = QDate::currentDate();
    startDate_->setDate(form ? form->startDate : today);
    endDate_->setDate(form ? form->endDate : today.addMonths(1));
    editorTitle_->setText(form ? QStringLiteral("Edit budget") : QStringLiteral("Add budget"));
    saveBudgetAction_->setText(form ? QStringLiteral("Save changes") : QStringLiteral("Add budget"));
    setInlineMessage(editorFeedback_, {}, false);
    pages_->showPage(budgetEditorPage_);
    budgetAmount_->setFocus();
    budgetAmount_->selectAll();
}

void BudgetView::cancelBudgetEditor() {
    if (editingRow_ >= 0) {
        pages_->showPage(budgetOverviewPage_);
        editBudgetAction_->setFocus();
    } else {
        pages_->showPage(mainPage_);
        newBudgetAction_->setFocus();
    }
    editingRow_ = -1;
}

QWidget *BudgetView::makeExpenseForm() {
    auto *expenseBox = new QWidget;
    expenseBox->setObjectName(QStringLiteral("expenseSheetForm"));
    auto *expenseLayout = new QVBoxLayout(expenseBox);
    expenseLayout->setContentsMargins(18, 14, 18, 18);
    expenseLayout->setSpacing(12);
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Log an expense"), 20, true), 1);
    auto *cancel = makeButton(QStringLiteral("Cancel"));
    cancel->setObjectName(QStringLiteral("cancelExpense"));
    cancel->setFlat(true);
    heading->addWidget(cancel);
    expenseLayout->addLayout(heading);
    connect(cancel, &QPushButton::clicked, this, [this] { expenseSheet_->dismiss(); });

    auto *amountCard = new QWidget;
    amountCard->setObjectName(QStringLiteral("quickExpenseAmountCard"));
    auto *amountLayout = new QVBoxLayout(amountCard);
    amountLayout->setContentsMargins(14, 12, 14, 12);
    amountLayout->setSpacing(3);
    auto *amountLabel = makeLabel(QStringLiteral("Amount"), 11, false, true);
    amountLayout->addWidget(amountLabel);
    auto *amountRow = new QHBoxLayout;
    amountRow->setSpacing(4);
    amountRow->addWidget(makeLabel(QStringLiteral("$"), 29, true, true));
    expenseAmount_ = new QLineEdit;
    expenseAmount_->setObjectName(QStringLiteral("quickExpenseAmount"));
    expenseAmount_->setAccessibleName(QStringLiteral("Amount ($)"));
    expenseAmount_->setPlaceholderText(QStringLiteral("0.00"));
    expenseAmount_->setFixedHeight(44);
    QFont amountFont = expenseAmount_->font();
    amountFont.setPointSize(29);
    amountFont.setBold(true);
    expenseAmount_->setFont(amountFont);
    amountLabel->setBuddy(expenseAmount_);
    amountRow->addWidget(expenseAmount_, 1);
    amountLayout->addLayout(amountRow);
    expenseLayout->addWidget(amountCard);

    expenseCategory_ = makeExpenseCategoryPicker();
    expenseDate_ = makeDateEdit(QDate::currentDate());
    auto *fields = makeForm();
    addField(fields, QStringLiteral("Category"), expenseCategory_);
    addField(fields, QStringLiteral("Date"), expenseDate_);
    expenseLayout->addLayout(fields);
    auto *tagsHeading = new QHBoxLayout;
    tagsHeading->addWidget(makeLabel(QStringLiteral("Tags"), 12, true), 1);
    auto *addTag = makeButton(QStringLiteral("Add tag"));
    addTag->setObjectName(QStringLiteral("addExpenseTag"));
    connect(addTag, &QPushButton::clicked, this, &BudgetView::addExpenseTag);
    tagsHeading->addWidget(addTag);
    expenseLayout->addLayout(tagsHeading);
    auto *tagScroll = new QScrollArea;
    tagScroll->setObjectName(QStringLiteral("expenseTagsScroll"));
    tagScroll->setFrameShape(QFrame::NoFrame);
    tagScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    tagScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tagScroll->setWidgetResizable(true);
    tagScroll->setFixedHeight(44);
    expenseTags_ = new QWidget;
    expenseTags_->setObjectName(QStringLiteral("expenseTags"));
    expenseTags_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    expenseTagsLayout_ = new QHBoxLayout(expenseTags_);
    expenseTagsLayout_->setContentsMargins(2, 3, 2, 3);
    expenseTagsLayout_->setSpacing(6);
    tagScroll->setWidget(expenseTags_);
    expenseLayout->addWidget(tagScroll);
    refreshExpenseTags();
    expenseFeedback_ = makeLabel(QString(), 11);
    expenseFeedback_->setObjectName(QStringLiteral("expenseFeedback"));
    expenseFeedback_->setAccessibleDescription(QStringLiteral("Expense status"));
    expenseFeedback_->setWordWrap(true);
    expenseFeedback_->hide();
    expenseLayout->addWidget(expenseFeedback_);

    auto *saveExpenseButton = makeButton(QStringLiteral("Save expense"), true);
    saveExpenseButton->setObjectName(QStringLiteral("saveExpense"));
    saveExpenseButton->setMinimumHeight(44);
    connect(saveExpenseButton, &QPushButton::clicked, this, &BudgetView::saveExpense);
    connect(expenseAmount_, &QLineEdit::returnPressed, this, &BudgetView::saveExpense);
    expenseLayout->addWidget(saveExpenseButton);
    QWidget::setTabOrder(expenseAmount_, expenseCategory_);
    QWidget::setTabOrder(expenseCategory_, expenseDate_);
    QWidget::setTabOrder(expenseDate_, addTag);
    QWidget::setTabOrder(addTag, saveExpenseButton);
    return expenseBox;
}

QWidget *BudgetView::makeExpenseHistoryPage() {
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("expenseHistoryPage"));
    auto *layout = makePageLayout(page);

    auto *back = makeButton(QStringLiteral("← Home"));
    back->setProperty("pageBack", true);
    back->setAccessibleName(QStringLiteral("Back to Home"));
    back->setFlat(true);
    layout->addWidget(back, 0, Qt::AlignLeft);
    connect(back, &QPushButton::clicked, this, &BudgetView::closeExpenseHistory);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), page);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &BudgetView::closeExpenseHistory);

    auto *historyBox = new QWidget;
    historyBox->setProperty("pageCard", true);
    auto *history = new QVBoxLayout(historyBox);
    history->setContentsMargins(15, 12, 15, 12);
    history->setSpacing(6);
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Expense history"), 20, true), 1);
    historyFiltersButton_ = makeButton(QStringLiteral("Filters"));
    historyFiltersButton_->setObjectName(QStringLiteral("historyFiltersButton"));
    heading->addWidget(historyFiltersButton_);
    history->addLayout(heading);
    auto *filters = makeHistoryFiltersDialog(page);
    connect(historyFiltersButton_, &QPushButton::clicked, filters, &QDialog::open);
    auto *hint = makeLabel(QStringLiteral("Select an expense to edit or delete it."), 11, false, true);
    hint->setWordWrap(true);
    history->addWidget(hint);
    auto *editExpense = makeButton(QStringLiteral("Edit expense"));
    editExpense->setObjectName(QStringLiteral("editExpenseAction"));
    editExpense->setEnabled(false);
    auto *deleteExpense = makeButton(QStringLiteral("Delete expense"));
    deleteExpense->setObjectName(QStringLiteral("deleteExpenseAction"));
    deleteExpense->setProperty("destructive", true);
    deleteExpense->setEnabled(false);
    auto *actions = new QHBoxLayout;
    actions->addWidget(editExpense);
    actions->addWidget(deleteExpense);
    history->addLayout(actions);
    connect(editExpense, &QPushButton::clicked, this, &BudgetView::editSelectedExpense);
    connect(deleteExpense, &QPushButton::clicked, this, [this] {
        controller_.requestDeleteExpense(selectedRow(expensesTable_));
    });

    expensesTable_ = makeTable(
        {QStringLiteral("Category and date"), QStringLiteral("Amount"), QStringLiteral("Tags")});
    expensesTable_->setObjectName(QStringLiteral("expenseHistory"));
    expensesTable_->setAccessibleName(QStringLiteral("Expense history"));
    expensesTable_->horizontalHeader()->hide();
    expensesTable_->horizontalHeader()->setMinimumSectionSize(0);
    expensesTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    expensesTable_->verticalHeader()->setDefaultSectionSize(kExpenseHistoryRowHeight);
    alignColumns(expensesTable_, {1});
    expensesTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    expensesTable_->horizontalHeader()->moveSection(2, 1);
    expensesTable_->setItemDelegateForColumn(0, new ExpenseHistoryDelegate(expensesTable_));
    expensesEmpty_ = makeEmptyState(expensesTable_, QStringLiteral("No expenses yet"),
                                    QStringLiteral("Save an expense to see it here."));
    history->addWidget(expensesTable_, 1);
    connect(expensesTable_, &QTableWidget::itemSelectionChanged, this,
            [this, editExpense, deleteExpense] {
                const bool selected = selectedRow(expensesTable_) >= 0;
                editExpense->setEnabled(selected);
                deleteExpense->setEnabled(selected);
            });
    connect(expensesTable_, &QTableWidget::cellDoubleClicked, this, &BudgetView::editSelectedExpense);
    layout->addWidget(historyBox, 1);
    historyFeedback_ = new QLabel;
    historyFeedback_->setAccessibleDescription(QStringLiteral("Status"));
    historyFeedback_->setWordWrap(true);
    historyFeedback_->hide();
    layout->addWidget(historyFeedback_);
    QWidget::setTabOrder(back, expensesTable_);
    QWidget::setTabOrder(expensesTable_, editExpense);
    QWidget::setTabOrder(editExpense, deleteExpense);
    return page;
}

QDialog *BudgetView::makeHistoryFiltersDialog(QWidget *parent) {
    auto *dialog = new QDialog(parent);
    dialog->setWindowTitle(QStringLiteral("Filters"));
    dialog->setWindowModality(Qt::WindowModal);
    auto *layout = new QVBoxLayout(dialog);
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *body = new QWidget;
    auto *fields = new QVBoxLayout(body);
    fields->setContentsMargins(12, 8, 12, 8);
    fields->setSpacing(10);
    fields->addWidget(makeLabel(QStringLiteral("Tags"), 12, true));
    historyTagSearch_ = new QLineEdit;
    historyTagSearch_->setObjectName(QStringLiteral("expenseHistoryTagSearch"));
    historyTagSearch_->setAccessibleName(QStringLiteral("Search expense tags"));
    historyTagSearch_->setAccessibleDescription(
        QStringLiteral("Search expenses by tag. Matching is case-insensitive."));
    historyTagSearch_->setPlaceholderText(QStringLiteral("Search tags"));
    historyTagSearch_->setClearButtonEnabled(true);
    fields->addWidget(historyTagSearch_);
    auto *amountFilters = new QHBoxLayout;
    const auto addAmountFilter = [amountFilters](const QString &labelText, const QString &name,
                                                 const QString &accessibleName,
                                                 const QString &placeholder) {
        auto *field = new QWidget;
        auto *fieldLayout = new QVBoxLayout(field);
        fieldLayout->setContentsMargins(0, 0, 0, 0);
        fieldLayout->setSpacing(2);
        fieldLayout->addWidget(makeLabel(labelText, 10, false, true));
        auto *input = new QLineEdit;
        input->setObjectName(name);
        input->setAccessibleName(accessibleName);
        input->setPlaceholderText(placeholder);
        fieldLayout->addWidget(input);
        amountFilters->addWidget(field);
        return input;
    };
    historyMinAmount_ = addAmountFilter(QStringLiteral("Min amount"), QStringLiteral("expenseMinAmount"),
                                        QStringLiteral("Minimum expense amount"), QStringLiteral("No minimum"));
    historyMaxAmount_ = addAmountFilter(QStringLiteral("Max amount"), QStringLiteral("expenseMaxAmount"),
                                        QStringLiteral("Maximum expense amount"), QStringLiteral("No maximum"));
    historyAmountFeedback_ = makeLabel(QString(), 11);
    historyAmountFeedback_->setAccessibleDescription(QStringLiteral("Amount filter validation message"));
    historyAmountFeedback_->setWordWrap(true);
    historyAmountFeedback_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    historyAmountFeedback_->setToolTip(QStringLiteral("Amount filter validation message"));
    fields->addLayout(amountFilters);
    fields->addWidget(historyAmountFeedback_);
    auto *dateHeading = new QHBoxLayout;
    dateHeading->addWidget(makeLabel(QStringLiteral("Date"), 12, true), 1);
    auto *resetDates = makeButton(QStringLiteral("Reset dates"));
    resetDates->setObjectName(QStringLiteral("resetExpenseHistoryDates"));
    resetDates->setAccessibleName(QStringLiteral("Reset date filters"));
    dateHeading->addWidget(resetDates);
    fields->addLayout(dateHeading);
    auto *dateFilters = new QFormLayout;
    dateFilters->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    const auto addDateFilter = [dateFilters](const QString &labelText, const QString &name,
                                             const QString &accessibleName) {
        auto *combo = new QComboBox;
        combo->setObjectName(name);
        combo->setAccessibleName(accessibleName);
        combo->setMinimumHeight(34);
        dateFilters->addRow(labelText, combo);
        return combo;
    };
    historyYearFilter_ =
        addDateFilter(QStringLiteral("Year"), QStringLiteral("expenseHistoryYear"),
                      QStringLiteral("Filter by year"));
    historyMonthFilter_ =
        addDateFilter(QStringLiteral("Month"), QStringLiteral("expenseHistoryMonth"),
                      QStringLiteral("Filter by month"));
    historyDayFilter_ =
        addDateFilter(QStringLiteral("Day"), QStringLiteral("expenseHistoryDay"),
                      QStringLiteral("Filter by day"));
    historyYearFilter_->addItem(QStringLiteral("Any year"), 0);
    historyMonthFilter_->addItem(QStringLiteral("Any month"), 0);
    historyDayFilter_->addItem(QStringLiteral("Any day"), 0);
    for (int month = 1; month <= 12; ++month)
        historyMonthFilter_->addItem(QLocale().monthName(month, QLocale::LongFormat), month);
    for (int day = 1; day <= 31; ++day)
        historyDayFilter_->addItem(QString::number(day), day);
    fields->addLayout(dateFilters);
    auto *filterHeading = new QHBoxLayout;
    filterHeading->addWidget(makeLabel(QStringLiteral("Categories"), 12, true), 1);
    historyToggleAllCategories_ = makeButton(QStringLiteral("Deselect all"));
    historyToggleAllCategories_->setObjectName(QStringLiteral("toggleAllExpenseCategories"));
    filterHeading->addWidget(historyToggleAllCategories_);
    fields->addLayout(filterHeading);
    historyCategoryFilters_ = new QGridLayout;
    historyCategoryFilters_->setContentsMargins(0, 0, 0, 0);
    historyCategoryFilters_->setHorizontalSpacing(12);
    historyCategoryFilters_->setVerticalSpacing(4);
    fields->addLayout(historyCategoryFilters_);
    connect(historyTagSearch_, &QLineEdit::textChanged, this,
            [this] { refreshExpenseHistoryFilters(); });
    connect(historyMinAmount_, &QLineEdit::textChanged, this,
            [this] { refreshExpenseHistoryFilters(); });
    connect(historyMaxAmount_, &QLineEdit::textChanged, this,
            [this] { refreshExpenseHistoryFilters(); });
    connect(historyYearFilter_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this] { refreshExpenseHistoryFilters(); });
    connect(historyMonthFilter_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this] { refreshExpenseHistoryFilters(); });
    connect(historyDayFilter_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this] { refreshExpenseHistoryFilters(); });
    connect(resetDates, &QPushButton::clicked, this, [this] {
        const QSignalBlocker yearBlocker(historyYearFilter_);
        const QSignalBlocker monthBlocker(historyMonthFilter_);
        const QSignalBlocker dayBlocker(historyDayFilter_);
        historyYearFilter_->setCurrentIndex(0);
        historyMonthFilter_->setCurrentIndex(0);
        historyDayFilter_->setCurrentIndex(0);
        refreshExpenseHistoryFilters();
    });
    connect(historyToggleAllCategories_, &QPushButton::clicked, this, [this] {
        const bool anyUnchecked = std::any_of(
            historyCategoryChecks_.cbegin(), historyCategoryChecks_.cend(),
            [](QCheckBox *check) { return !check->isChecked(); });
        for (QCheckBox *check : historyCategoryChecks_) {
            const QSignalBlocker blocker(check);
            check->setChecked(anyUnchecked);
        }
        updateExpenseHistoryFilterButton();
        refreshExpenseHistoryFilters();
    });
    fields->addStretch();
    scroll->setWidget(body);
    layout->addWidget(scroll, 1);
    showHistoryResults_ = makeButton(QStringLiteral("Show transactions"), true);
    showHistoryResults_->setObjectName(QStringLiteral("showHistoryResults"));
    showHistoryResults_->setMinimumHeight(40);
    layout->addWidget(showHistoryResults_);
    connect(showHistoryResults_, &QPushButton::clicked, dialog, &QDialog::accept);
    dialog->resize(370, 560);
    return dialog;
}

void BudgetView::closeExpenseHistory() {
    pages_->showPage(mainPage_);
    recentExpensesAction_->setFocus();
}

void BudgetView::rebuildExpenseHistoryFilters(const QStringList &activeCategories) {
    QHash<QString, bool> selectedCategories;
    for (auto it = historyCategoryChecks_.cbegin(); it != historyCategoryChecks_.cend(); ++it)
        selectedCategories.insert(it.key(), it.value()->isChecked());
    const bool showUncategorized = !historyUncategorizedCheck_ ||
                                   historyUncategorizedCheck_->isChecked();
    const bool showNoActiveBudget = !historyNoActiveBudgetCheck_ ||
                                    historyNoActiveBudgetCheck_->isChecked();

    while (QLayoutItem *item = historyCategoryFilters_->takeAt(0)) {
        if (QWidget *widget = item->widget()) delete widget;
        delete item;
    }
    historyCategoryChecks_.clear();
    historyActiveCategories_.clear();
    for (const QString &category : activeCategories)
        if (!historyActiveCategories_.contains(category, Qt::CaseInsensitive))
            historyActiveCategories_.append(category);

    auto addFilter = [this](const QString &label, const QString &key, int index, bool checked) {
        auto *check = new QCheckBox(QString(label).replace(QLatin1Char('&'), QStringLiteral("&&")));
        check->setObjectName(QStringLiteral("expenseCategoryFilter"));
        check->setAccessibleName(label);
        check->setChecked(checked);
        historyCategoryFilters_->addWidget(check, index / 2, index % 2);
        connect(check, &QCheckBox::toggled, this,
                [this] {
                    updateExpenseHistoryFilterButton();
                    refreshExpenseHistoryFilters();
                });
        historyCategoryChecks_.insert(key, check);
    };

    int index = 0;
    for (const QString &category : historyActiveCategories_) {
        const QString key = QStringLiteral("category:") + category.toCaseFolded();
        addFilter(category, key, index++, selectedCategories.value(key, true));
    }
    addFilter(QStringLiteral("Uncategorized"), QStringLiteral("special:uncategorized"), index++,
              showUncategorized);
    historyUncategorizedCheck_ = historyCategoryChecks_.value(QStringLiteral("special:uncategorized"));
    addFilter(QStringLiteral("No active budget"), QStringLiteral("special:no-active-budget"), index,
              showNoActiveBudget);
    historyNoActiveBudgetCheck_ =
        historyCategoryChecks_.value(QStringLiteral("special:no-active-budget"));
    updateExpenseHistoryFilterButton();
    refreshExpenseHistoryFilters();
}

void BudgetView::rebuildExpenseHistoryDates(const QVector<ExpenseRow> &expenses) {
    const int previousYear = historyYearFilter_->currentData().toInt();
    QSet<int> years;
    for (const ExpenseRow &expense : expenses)
        if (expense.dateValue.isValid()) years.insert(expense.dateValue.year());
    QList<int> sortedYears = years.values();
    std::sort(sortedYears.begin(), sortedYears.end(), std::greater<int>());

    {
        const QSignalBlocker blocker(historyYearFilter_);
        historyYearFilter_->clear();
        historyYearFilter_->addItem(QStringLiteral("Any year"), 0);
        for (int year : sortedYears)
            historyYearFilter_->addItem(QString::number(year), year);
        const int index = historyYearFilter_->findData(previousYear);
        historyYearFilter_->setCurrentIndex(index >= 0 ? index : 0);
    }
}

void BudgetView::updateExpenseHistoryFilterButton() {
    if (!historyToggleAllCategories_) return;
    const bool allChecked = std::all_of(
        historyCategoryChecks_.cbegin(), historyCategoryChecks_.cend(),
        [](QCheckBox *check) { return check->isChecked(); });
    historyToggleAllCategories_->setText(
        allChecked ? QStringLiteral("Deselect all") : QStringLiteral("Select all"));
    historyToggleAllCategories_->setAccessibleName(historyToggleAllCategories_->text());
}

void BudgetView::refreshExpenseHistoryFilters() {
    if (!expensesTable_ || !historyUncategorizedCheck_ || !historyNoActiveBudgetCheck_) return;
    expensesTable_->clearSelection();
    int visibleRows = 0;
    const QString query = historyTagSearch_->text().trimmed();
    const QString minimumText = historyMinAmount_->text().trimmed();
    const QString maximumText = historyMaxAmount_->text().trimmed();
    const auto minimum = minimumText.isEmpty()
        ? std::optional<QString>{} : ExpenseAmountFilter::normalize(minimumText);
    const auto maximum = maximumText.isEmpty()
        ? std::optional<QString>{} : ExpenseAmountFilter::normalize(maximumText);
    QString amountError;
    if (!minimumText.isEmpty() && !minimum)
        amountError = QStringLiteral("Enter a valid minimum amount.");
    else if (!maximumText.isEmpty() && !maximum)
        amountError = QStringLiteral("Enter a valid maximum amount.");
    else if (minimum && maximum && ExpenseAmountFilter::compare(*minimum, *maximum) > 0)
        amountError = QStringLiteral("Minimum must not exceed maximum.");
    historyAmountFeedback_->setProperty("error", !amountError.isEmpty());
    historyAmountFeedback_->style()->unpolish(historyAmountFeedback_);
    historyAmountFeedback_->style()->polish(historyAmountFeedback_);
    historyAmountFeedback_->setVisible(!amountError.isEmpty());
    historyAmountFeedback_->setText(amountError);
    historyAmountFeedback_->setToolTip(amountError);

    const int selectedYear = historyYearFilter_->currentData().toInt();
    const int selectedMonth = historyMonthFilter_->currentData().toInt();
    const int selectedDay = historyDayFilter_->currentData().toInt();
    for (int row = 0; row < historyExpenses_.size(); ++row) {
        const ExpenseRow &expense = historyExpenses_.at(row);
        const bool uncategorized =
            expense.category.compare(QStringLiteral("Uncategorized"), Qt::CaseInsensitive) == 0;
        const QCheckBox *activeBudgetCheck = historyCategoryChecks_.value(
            QStringLiteral("category:") + expense.category.toCaseFolded(), nullptr);
        const bool activeBudget = !uncategorized && activeBudgetCheck;
        const bool categorySelected = uncategorized
            ? historyUncategorizedCheck_->isChecked()
            : activeBudget
                ? activeBudgetCheck->isChecked()
                : historyNoActiveBudgetCheck_->isChecked();
        const bool tagMatches = query.isEmpty() ||
            std::any_of(expense.tags.cbegin(), expense.tags.cend(),
                        [&query](const QString &tag) { return tag.contains(query, Qt::CaseInsensitive); });
        const bool dateMatches = (selectedYear == 0 || expense.dateValue.year() == selectedYear) &&
                                 (selectedMonth == 0 || expense.dateValue.month() == selectedMonth) &&
                                 (selectedDay == 0 || expense.dateValue.day() == selectedDay);
        const bool amountMatches = amountError.isEmpty() &&
            (!minimum || ExpenseAmountFilter::compare(expense.amountValue, *minimum) >= 0) &&
            (!maximum || ExpenseAmountFilter::compare(expense.amountValue, *maximum) <= 0);
        const bool visible = categorySelected && tagMatches && dateMatches && amountMatches;
        expensesTable_->setRowHidden(row, !visible);
        if (visible) ++visibleRows;
    }

    const bool categoryRestricted = std::any_of(historyCategoryChecks_.cbegin(), historyCategoryChecks_.cend(),
                                                [](QCheckBox *box) { return !box->isChecked(); });
    const int active = int(!query.isEmpty()) + int(!minimumText.isEmpty() || !maximumText.isEmpty())
                     + int(selectedYear || selectedMonth || selectedDay) + int(categoryRestricted);
    historyFiltersButton_->setText(active ? QStringLiteral("Filters (%1)").arg(active) : QStringLiteral("Filters"));
    showHistoryResults_->setText(visibleRows == 1 ? QStringLiteral("Show 1 transaction")
                                                   : QStringLiteral("Show %1 transactions").arg(visibleRows));

    if (historyExpenses_.isEmpty()) {
        expensesEmpty_->findChild<QLabel *>(QStringLiteral("emptyStateTitle"))
            ->setText(QStringLiteral("No expenses yet"));
        expensesEmpty_->findChild<QLabel *>(QStringLiteral("emptyStateHint"))
            ->setText(QStringLiteral("Save an expense to see it here."));
    } else {
        expensesEmpty_->findChild<QLabel *>(QStringLiteral("emptyStateTitle"))
            ->setText(QStringLiteral("No matching expenses"));
        expensesEmpty_->findChild<QLabel *>(QStringLiteral("emptyStateHint"))
            ->setText(amountError.isEmpty() ? QStringLiteral("Try changing the search or filters.") : amountError);
    }
    expensesEmpty_->setVisible(visibleRows == 0);
    expensesTable_->setAccessibleDescription(visibleRows == 0
        ? (amountError.isEmpty()
               ? QStringLiteral("No expenses match the current search and filters.")
               : amountError)
        : QStringLiteral("%1 matching expenses. Newest first. Select an expense to edit or delete it.")
              .arg(visibleRows));
}

void BudgetView::editSelectedExpense() {
    const int row = selectedRow(expensesTable_);
    const auto form = controller_.expenseForm(row);
    if (!form || expenseEditorPage_) return;

    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("expenseEditor"));
    auto *layout = makePageLayout(page);
    auto *cancel = makeButton(QStringLiteral("Cancel"));
    cancel->setProperty("pageBack", true);
    layout->addWidget(cancel, 0, Qt::AlignLeft);
    connect(cancel, &QPushButton::clicked, this, &BudgetView::closeExpenseEditor);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), page);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &BudgetView::closeExpenseEditor);
    layout->addWidget(makeLabel(QStringLiteral("Edit expense"), 23, true));

    auto *card = new QWidget;
    card->setProperty("pageCard", true);
    auto *content = new QVBoxLayout(card);
    content->setContentsMargins(16, 16, 16, 16);
    content->setSpacing(12);
    auto *fields = makeForm();
    auto *amount = new QLineEdit;
    amount->setProperty("amountField", true);
    amount->setMaxLength(std::numeric_limits<int>::max());
    amount->setText(form->amount);
    auto *category = makeCategoryPicker();
    category->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    for (int i = 0; i < category->count(); ++i) category->setItemData(i, category->itemText(i));
    // Preserve stored categories outside the picker, including the empty legacy value.
    if (!form->category.isEmpty() && category->findData(form->category) < 0)
        category->addItem(form->category, form->category);
    category->addItem(form->category == QStringLiteral("Uncategorized") ? QStringLiteral("No category")
                                                                        : QStringLiteral("Uncategorized"),
                      QStringLiteral(""));
    category->setCurrentIndex(category->findData(form->category));
    auto *date = makeDateEdit(form->date);
    date->setDateRange(qMin(date->minimumDate(), form->date), qMax(date->maximumDate(), form->date));
    date->setDate(form->date);
    addField(fields, QStringLiteral("Amount ($)"), amount);
    addField(fields, QStringLiteral("Category"), category);
    addField(fields, QStringLiteral("Date"), date);
    content->addLayout(fields);
    auto editedTags = std::make_shared<QStringList>(form->tags);
    auto *tagsHeading = new QHBoxLayout;
    tagsHeading->addWidget(makeLabel(QStringLiteral("Tags"), 12, true), 1);
    auto *addTag = makeButton(QStringLiteral("Add tag"));
    addTag->setObjectName(QStringLiteral("addExpenseEditTag"));
    tagsHeading->addWidget(addTag);
    content->addLayout(tagsHeading);
    auto *tagScroll = new QScrollArea;
    tagScroll->setObjectName(QStringLiteral("expenseEditTagsScroll"));
    tagScroll->setFrameShape(QFrame::NoFrame);
    tagScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    tagScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tagScroll->setWidgetResizable(true);
    tagScroll->setFixedHeight(44);
    auto *tagContents = new QWidget;
    auto *tagLayout = new QHBoxLayout(tagContents);
    tagLayout->setContentsMargins(2, 3, 2, 3);
    tagLayout->setSpacing(6);
    tagScroll->setWidget(tagContents);
    content->addWidget(tagScroll);
    auto *emptyTags = makeLabel(QStringLiteral("No tags added"), 11, false, true);
    tagLayout->addWidget(emptyTags);
    tagLayout->addStretch();
    const auto addEditorTagPill = [editedTags, tagLayout, tagContents, emptyTags, page](const QString &tag) {
        emptyTags->hide();
        auto currentTag = std::make_shared<QString>(tag);
        auto *pill = new QWidget(tagContents);
        auto *pillLayout = new QHBoxLayout(pill);
        pillLayout->setContentsMargins(5, 0, 2, 0);
        pillLayout->setSpacing(0);
        auto *edit = new QPushButton(tag);
        pill->setObjectName(QStringLiteral("expenseEditTagContainer"));
        edit->setObjectName(QStringLiteral("expenseEditTagPill"));
        edit->setAccessibleName(QStringLiteral("Edit tag: %1").arg(tag));
        edit->setToolTip(QStringLiteral("Edit tag %1").arg(tag));
        edit->setCursor(Qt::PointingHandCursor);
        edit->setFixedHeight(22);
        edit->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        auto *remove = new QPushButton(QStringLiteral("×"));
        remove->setObjectName(QStringLiteral("removeExpenseEditTag"));
        remove->setAccessibleName(QStringLiteral("Remove tag: %1").arg(tag));
        remove->setToolTip(QStringLiteral("Remove tag %1").arg(tag));
        remove->setCursor(Qt::PointingHandCursor);
        remove->setFixedSize(22, 22);
        pill->setFixedHeight(24);
        pillLayout->addWidget(edit);
        pillLayout->addWidget(remove);
        new ExpenseTagHoverFilter(pill, edit, remove);
        QObject::connect(edit, &QPushButton::clicked, page,
                         [editedTags, edit, page, currentTag] {
            const auto updatedTag = promptForExpenseTag(page, *editedTags, *currentTag);
            if (!updatedTag) return;
            const qsizetype index = editedTags->indexOf(*currentTag);
            if (index < 0) return;
            editedTags->replace(index, *updatedTag);
            *currentTag = *updatedTag;
            edit->setText(*updatedTag);
            edit->setAccessibleName(QStringLiteral("Edit tag: %1").arg(*updatedTag));
            edit->setToolTip(QStringLiteral("Edit tag %1").arg(*updatedTag));
        });
        QObject::connect(remove, &QPushButton::clicked, pill,
                         [editedTags, tagLayout, tagContents, emptyTags, currentTag, pill] {
            editedTags->removeOne(*currentTag);
            tagLayout->removeWidget(pill);
            pill->deleteLater();
            emptyTags->setVisible(editedTags->isEmpty());
            tagContents->adjustSize();
        });
        tagLayout->insertWidget(tagLayout->count() - 1, pill);
        tagContents->adjustSize();
    };
    for (const QString &tag : *editedTags) addEditorTagPill(tag);
    connect(addTag, &QPushButton::clicked, page, [editedTags, addEditorTagPill, page] {
        const auto tag = promptForExpenseTag(page, *editedTags);
        if (!tag) return;
        editedTags->append(*tag);
        addEditorTagPill(*tag);
    });
    expenseEditFeedback_ = makeLabel(QString(), 12);
    expenseEditFeedback_->setWordWrap(true);
    expenseEditFeedback_->hide();
    content->addWidget(expenseEditFeedback_);
    auto *save = makeButton(QStringLiteral("Save changes"), true);
    content->addWidget(save);
    connect(save, &QPushButton::clicked, page, [this, row, amount, date, category, editedTags] {
        controller_.updateExpense(row, amount->text(), date->date(),
                                  category->currentData().toString(), *editedTags);
    });
    connect(amount, &QLineEdit::returnPressed, save, &QPushButton::click);
    layout->addWidget(card);
    layout->addStretch();
    expenseEditorPage_ = page;
    pages_->addWidget(page);
    pages_->showPage(page);
    amount->setFocus();
    amount->selectAll();
}

void BudgetView::closeExpenseEditor() {
    pages_->showPage(expenseHistoryPage_);
    pages_->removeWidget(expenseEditorPage_);
    expenseEditorPage_->deleteLater();
    expenseEditorPage_ = nullptr;
    expenseEditFeedback_ = nullptr;
    expensesTable_->setFocus();
}

void BudgetView::openExpenseSheet(QWidget *source) {
    setInlineMessage(expenseFeedback_, {}, false);
    const int uncategorized = expenseCategory_->findData(QString(), Qt::UserRole);
    if (uncategorized >= 0) expenseCategory_->setCurrentIndex(uncategorized);
    QRect bounds = rect();
    bounds.setTop(pages_->y());
    expenseSheet_->setGeometry(bounds);
    expenseSheet_->open(source, expenseAmount_);
}

void BudgetView::applyAppearance() {
    const QPalette colors = QApplication::palette();
    appearancePalette_ = colors;
    // Drop resolved stylesheet colors before applying a changed system palette.
    setStyleSheet(QString());
    const bool dark = colors.color(QPalette::Window).lightness() < 128;
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    const QColor accent = colors.color(QPalette::Active, QPalette::Accent);
#else
    const QColor accent = colors.color(QPalette::Active, QPalette::Highlight);
#endif
    const QColor canvas(dark ? "#151518" : "#f2f2f7");
    const QColor card(dark ? "#222226" : "#ffffff");
    const QColor grid(dark ? "#414148" : "#dcdce3");
    const QColor muted(dark ? "#b5b5bf" : "#60606b");
    QPalette windowPalette = colors;
    windowPalette.setColor(QPalette::Window, canvas);
    setPalette(windowPalette);
    weeklySpendingPlot_->setColors(accent, grid, muted);
    static_cast<NavigationTabBar *>(tabs_->tabBar())->setCapsuleColors(card, grid);

    QString style = QStringLiteral(R"(
        QPushButton[weekButton="true"] {
            min-height: 0; padding: 0; font-size: 18pt; border: 1px solid transparent;
            background: @fill; color: palette(text); border-radius: 7px;
        }
        QPushButton[weekButton="true"]:disabled { color: @disabled; }
        QPushButton[weekButton="true"]:focus { border-color: @link; }
        QPushButton[weekButton="true"]:pressed { background: @grid; }
        QPushButton#weekColumn {
            background: transparent; border: 1px solid transparent; border-radius: 6px; padding: 0;
        }
        QPushButton#weekColumn:focus { border-color: @accent; }
        QLabel[muted="true"] { color: @muted; }
        QLabel[negative="true"], QLabel[error="true"] { color: @negative; }
        QLabel[warning="true"] { color: @warning; }
        QTabWidget#navigationTabs::pane { background: @canvas; border: none; }
        QTabWidget#navigationTabs::tab-bar { alignment: center; }
        QScrollArea#homeScroll, QScrollArea#budgetsScroll, QWidget#homePage, QWidget#budgetsPage,
        QScrollArea#recurringScroll, QWidget#recurringPage,
        QDialog#settingsSheet { background: @canvas; border: none; }
        QScrollArea#homeScroll QScrollBar:vertical, QScrollArea#budgetsScroll QScrollBar:vertical, QScrollArea#recurringScroll QScrollBar:vertical {
            background: @canvas; width: 7px; margin: 2px 0; border: none;
        }
        QScrollArea#homeScroll QScrollBar::handle:vertical, QScrollArea#budgetsScroll QScrollBar::handle:vertical, QScrollArea#recurringScroll QScrollBar::handle:vertical {
            background: @scrollThumb; min-height: 26px; border-radius: 3px;
        }
        QScrollArea#homeScroll QScrollBar::add-line:vertical, QScrollArea#homeScroll QScrollBar::sub-line:vertical,
        QScrollArea#budgetsScroll QScrollBar::add-line:vertical, QScrollArea#recurringScroll QScrollBar::add-line:vertical, QScrollArea#budgetsScroll QScrollBar::sub-line:vertical, QScrollArea#recurringScroll QScrollBar::sub-line:vertical {
            height: 0;
        }
        QScrollArea#homeScroll QScrollBar::add-page:vertical, QScrollArea#homeScroll QScrollBar::sub-page:vertical,
        QScrollArea#budgetsScroll QScrollBar::add-page:vertical, QScrollArea#recurringScroll QScrollBar::add-page:vertical, QScrollArea#budgetsScroll QScrollBar::sub-page:vertical, QScrollArea#recurringScroll QScrollBar::sub-page:vertical {
            background: @canvas;
        }
        QFrame#categoryGlyph { background: @fill; border: none; border-radius: 10px; }
        QScrollArea#expenseSheetPanel {
            background: @card; border: 1px solid @grid; border-radius: @sheetRadius;
        }
        QWidget#expenseSheetForm { background: @card; }
        QScrollArea#expenseTagsScroll { background: transparent; border: none; }
        QLabel#expenseTagBubble, QLabel#expenseTagPill, QWidget#expenseEditTagContainer {
            background: @tagFill; color: @tagInk; border: 1px solid transparent;
            border-radius: 10px; padding: 0 5px; min-height: 0;
        }
        QWidget#expenseEditTagContainer[tagHovered="true"] { border-color: @tagInk; }
        QPushButton#expenseTagOverflow {
            background: @tint; color: @link; border: 1px solid @link;
            border-radius: 10px; padding: 0 8px; min-height: 0; font-weight: 600;
        }
        QPushButton#expenseTagOverflow:hover { background: @link; color: @onAccent; }
        QPushButton#expenseTagOverflow:focus { border-width: 2px; }
        QPushButton#expenseEditTagPill, QPushButton#removeExpenseEditTag {
            background: transparent; color: @tagInk; border: none;
            border-radius: 0; padding: 0; min-height: 0;
        }
        QPushButton#removeExpenseEditTag[hovered="true"] {
            background: @tagInk; color: @tagFill; border-radius: 9px;
        }
        QPushButton#budgetCard {
            background: @card; border: 1px solid @grid; border-radius: 15px; padding: 0;
        }
        QPushButton#budgetCard:hover { border-color: @scrollThumb; }
        QPushButton#budgetCard:focus { border: 2px solid @link; }
        QPushButton#budgetCard:pressed { background: @fill; }
        QPushButton#budgetCard QFrame#categoryGlyph { background: transparent; }
        QPushButton#budgetCard QProgressBar { border-radius: 3px; }
        QPushButton#newBudgetAction {
            color: @link; background: transparent; border: 1px solid transparent;
            font-weight: 600; padding: 0 6px;
        }
        QPushButton#newBudgetAction:hover { text-decoration: underline; }
        QPushButton#newBudgetAction:focus { border-color: @link; }
        QWidget[pageCard="true"] { background: @card; border-radius: 16px; }
        QWidget#balanceCard, QWidget#budgetOverviewSummary { background: @hero; border-radius: 18px; }
        QWidget#balanceCard QLabel, QWidget#budgetOverviewSummary QLabel { color: #ffffff; }
        QWidget#balanceCard QLabel[muted="true"] { color: #cbd6e8; }
        QWidget#balanceCard QLabel[negative="true"], QWidget#budgetOverviewSummary QLabel[negative="true"] {
            color: #ffa8a3;
        }
        QWidget#quickExpenseAmountCard, QWidget#incomeAmountCard { background: @fill; border-radius: 12px; }
        QWidget#incomeSetupForm { background: @card; }
        QLineEdit#monthlyIncome {
            background: @fill; color: palette(text); border: 1px solid @fill;
            border-radius: 6px; padding: 0 3px;
        }
        QLineEdit#monthlyIncome:focus { border-color: @accent; }
        QLineEdit[formField="true"] {
            background: @fill; color: palette(text);
            border: 1px solid @fill; border-radius: 9px; padding: 0 10px;
        }
        QLineEdit[formField="true"]:focus { border-color: @accent; }
        QPushButton#removeBill { color: @muted; background: transparent; border-radius: 22px; }
        QPushButton#removeBill:hover { background: @fill; }
        QWidget[recentExpenseRow="true"] { border-bottom: 1px solid @grid; }
        QProgressBar#homeSpendingProgress { background: @fill; border: none; border-radius: 2px; }
        QProgressBar#homeSpendingProgress::chunk { background: @accent; border-radius: 2px; }
        QProgressBar#homeSpendingProgress[negative="true"]::chunk { background: @negative; }
        QProgressBar#homeSpendingProgress[warning="true"]::chunk { background: @warning; }
        QTabBar#mainNavigation::tab {
            height: 34px; padding: 0 14px; margin: 9px 0;
            color: @muted; background: transparent; font-weight: 600;
            border: 1px solid transparent; border-radius: 18px;
        }
        QTabBar#mainNavigation::tab:first { margin-left: 8px; margin-right: 6px; }
        QTabBar#mainNavigation::tab:last { margin-left: 6px; margin-right: 8px; }
        QTabBar#mainNavigation::tab:middle { width: 44px; height: 44px; padding: 0; margin: 4px 0; }
        QTabBar#mainNavigation::tab:hover:!selected { background: @fill; }
        QTabBar#mainNavigation::tab:selected { background: @tint; color: @link; }
        QTabBar#mainNavigation::tab:selected:focus { border-color: @link; }
        QToolButton#settingsGear {
            background: @card; color: palette(text); padding: 0; font-size: 23px;
            border: 1px solid @grid; border-radius: 22px;
        }
        QToolButton#settingsGear:hover { background: @fill; }
        QToolButton#settingsGear:focus { border: 2px solid @accent; }
        QToolButton#settingsGear:pressed { background: @grid; }
        QToolButton#quickExpenseButton {
            font-size: 26px; font-weight: 500; padding: 0;
            background: @accent; color: @onAccent; border: 2px solid @accent; border-radius: 22px;
        }
        QToolButton#quickExpenseButton:hover { background: @hover; }
        QToolButton#quickExpenseButton:focus { border-color: @onAccent; }
        QToolButton#quickExpenseButton:pressed { background: @pressed; }
        QLineEdit[amountField="true"], QComboBox, QDateEdit {
            background: @fill; color: palette(text);
            border: 1px solid @fill; border-radius: 9px; padding: 0 10px;
        }
        QComboBox, QDateEdit { padding-right: 25px; }
        QComboBox::drop-down, QDateEdit::drop-down {
            subcontrol-origin: padding; subcontrol-position: top right; width: 25px; border: none;
        }
        QComboBox::down-arrow, QDateEdit::down-arrow {
            image: url(:/ui/chevron-down.png); width: 12px; height: 12px;
        }
        QLineEdit[amountField="true"]:focus, QComboBox:focus, QDateEdit:focus { border-color: @accent; }
        QLineEdit#quickExpenseAmount {
            background: @fill; color: palette(text); border: 1px solid @fill;
            border-radius: 6px; padding: 0 3px;
        }
        QLineEdit#quickExpenseAmount:focus { border-color: @accent; }
        QPushButton {
            background: @fill; color: palette(text); border: 1px solid @fill;
            border-radius: 9px; padding: 0 10px;
        }
        QPushButton:hover { border-color: @grid; }
        QPushButton:focus { border: 2px solid @accent; }
        QPushButton:pressed { background: @grid; }
        QPushButton[primary="true"] {
            background: @accent; color: @onAccent; border-color: @accent; font-weight: 600;
        }
        QPushButton[primary="true"]:hover { background: @hover; }
        QPushButton[primary="true"]:pressed { background: @pressed; }
        QPushButton[primary="true"]:focus { border: 2px solid @onAccent; }
        QPushButton:disabled { color: @disabled; background: @fill; border-color: @fill; }
        QPushButton#recentExpensesAction, QPushButton#homeBudgetLink, QPushButton#budgetOverviewBack,
        QPushButton[pageBack="true"], QPushButton#cancelExpense, QPushButton#skipIncomeSetup, QPushButton#monthlyMoneyAction {
            min-height: 28px; color: @link; background: none; border: 1px solid transparent; padding: 0 2px;
        }
        QPushButton#homeBudgetLink { font-size: 13pt; font-weight: 600; text-align: left; }
        QPushButton#recentExpensesAction:hover, QPushButton#homeBudgetLink:hover,
        QPushButton#budgetOverviewBack:hover, QPushButton[pageBack="true"]:hover,
        QPushButton#cancelExpense:hover, QPushButton#skipIncomeSetup:hover, QPushButton#monthlyMoneyAction:hover { text-decoration: underline; }
        QPushButton#recentExpensesAction:focus, QPushButton#homeBudgetLink:focus,
        QPushButton#budgetOverviewBack:focus, QPushButton[pageBack="true"]:focus,
        QPushButton#cancelExpense:focus, QPushButton#skipIncomeSetup:focus, QPushButton#monthlyMoneyAction:focus { border-color: @accent; }
        QFrame#settingsDivider { background: @grid; border: none; }
        QPushButton#exportCsvAction, QPushButton#deleteDataAction {
            background: @card; text-align: left; padding: 0 15px; border-radius: 12px;
        }
        QPushButton#exportCsvAction { color: @link; }
        QPushButton#deleteDataAction, QPushButton[destructive="true"]:enabled { color: @negative; }
        QPushButton#exportCsvAction:pressed, QPushButton#deleteDataAction:pressed { background: @fill; }
        QTableWidget {
            border: 1px solid @grid; border-radius: 10px; background: @card;
            selection-background-color: @tint; selection-color: palette(text);
        }
        QTableWidget::item { padding: 5px 6px; border: none; border-bottom: 1px solid @grid; }
        QTableWidget#expenseHistory { border: none; }
        QTableWidget#expenseHistory::item { padding: 0 6px; }
        QHeaderView::section {
            background: @card; color: @muted;
            border: none; border-bottom: 1px solid @grid; padding: 7px 6px;
        }
    )");
    style.replace("@tagFill", dark ? "#2d3948" : "#eaf0f6");
    style.replace("@tagInk", dark ? "#c0d1e2" : "#425b72");
    style.replace("@muted", muted.name());
    style.replace("@card", card.name());
    style.replace("@canvas", canvas.name());
    style.replace("@grid", grid.name());
    style.replace("@scrollThumb", dark ? "#67676f" : "#aaaab3");
    style.replace("@fill", dark ? "#323237" : "#ededf2");
    style.replace("@hero", dark ? "#212e45" : "#192a46");
    style.replace("@negative", negativeColor().name());
    style.replace("@warning", warningColor().name());
    style.replace("@accent", accent.name());
    style.replace("@onAccent", textOnAccent(accent));
    style.replace("@hover", accent.lighter(105).name());
    style.replace("@pressed", accent.darker(112).name());
    style.replace("@link", dark ? "#95c1ff" : "#1158b3");
    style.replace("@tint", dark ? "#293a55" : "#e8f0fc");
    style.replace("@disabled", dark ? "#a0a0aa" : "#747480");
    style.replace("@sheetRadius", QString::number(kSheetRadius) + "px");
    setStyleSheet(style);
}

void BudgetView::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if ((event->type() == QEvent::PaletteChange ||
         event->type() == QEvent::ApplicationPaletteChange) &&
        appearancePalette_ != QApplication::palette())
        applyAppearance();
}

void BudgetView::mousePressEvent(QMouseEvent *event) {
#if defined(Q_OS_MACOS) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    auto *handle = windowHandle();
    // With the title bar blended into the window, the empty header sends its clicks to Qt.
    if (event->button() == Qt::LeftButton && handle && !isFullScreen()
        && handle->flags().testFlag(Qt::ExpandedClientAreaHint)
        && event->position().y() < pages_->y() && handle->startSystemMove()) {
        event->accept();
        return;
    }
#endif
    QWidget::mousePressEvent(event);
}

void BudgetView::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    updateResponsiveLayout(event->size().width());
    for (ExpenseSheet *sheet : {expenseSheet_, incomeSetupSheet_}) {
        if (!sheet || !sheet->isVisible()) continue;
        QRect bounds = rect();
        bounds.setTop(pages_->y());
        sheet->setGeometry(bounds);
    }
}

void BudgetView::updateResponsiveLayout(int width) {
    if (!homeColumns_) return;

    const bool compact = width < 660;
    const auto direction = compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
    if (homeColumns_->direction() == direction) return;
    homeColumns_->setDirection(direction);
    homeColumns_->setStretch(0, compact ? 0 : 6);
    homeColumns_->setStretch(1, compact ? 0 : 5);
}

void BudgetView::saveBudget() {
    if (editingRow_ < 0)
        controller_.createBudget(category_->currentText(), budgetAmount_->text(),
                                 startDate_->date(), endDate_->date());
    else
        controller_.updateBudget(editingRow_, category_->currentText(), budgetAmount_->text(),
                                 startDate_->date(), endDate_->date());
}

void BudgetView::saveExpense() {
    if (!expenseSheet_->acceptsInput()) return;
    if (controller_.addExpense(expenseAmount_->text(), expenseDate_->date(),
                               expenseCategory_->currentData().toString(), pendingExpenseTags_)) {
        pendingExpenseTags_.clear();
        refreshExpenseTags();
        expenseAmount_->clear();
        setInlineMessage(feedback_, expenseFeedback_->text(), expenseFeedback_->property("error").toBool());
        expenseSheet_->dismiss();
    } else {
        expenseAmount_->setFocus();
    }
}

void BudgetView::addExpenseTag() {
    const auto tag = promptForExpenseTag(this, pendingExpenseTags_);
    if (!tag) return;
    pendingExpenseTags_.append(*tag);
    setInlineMessage(expenseFeedback_, {}, false);
    refreshExpenseTags();
}

void BudgetView::refreshExpenseTags() {
    while (QLayoutItem *item = expenseTagsLayout_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    if (pendingExpenseTags_.isEmpty()) {
        auto *empty = makeLabel(QStringLiteral("No tags added"), 11, false, true);
        expenseTagsLayout_->addWidget(empty);
    } else {
        for (const QString &tag : pendingExpenseTags_) {
            auto *bubble = makeLabel(tag, 11);
            bubble->setTextFormat(Qt::PlainText);
            bubble->setFixedHeight(22);
            bubble->setObjectName(QStringLiteral("expenseTagBubble"));
            bubble->setAccessibleName(QStringLiteral("Tag: %1").arg(tag));
            bubble->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            expenseTagsLayout_->addWidget(bubble);
        }
    }
    expenseTagsLayout_->addStretch();
    expenseTags_->adjustSize();
    expenseTags_->setFixedHeight(44);
}

void BudgetView::showHome(const BudgetScreen &screen) {
    const bool hasAllowance = !screen.dailyAllowance.isEmpty();
    allowanceHeading_->setText(hasAllowance ? QStringLiteral("Available to spend today")
                                           : QStringLiteral("Remaining budget"));
    heroAmount_->setText(hasAllowance ? screen.dailyAllowance : screen.remaining);
    heroDetail_->setText(hasAllowance ? QStringLiteral("%1 remaining across all budgets").arg(screen.remaining)
                                      : QStringLiteral("No active budgets today"));

    const bool hasPlan = !screen.monthlyIncome.isEmpty() || !screen.monthlyBills.isEmpty();
    QStringList totals;
    if (!screen.monthlyIncome.isEmpty())
        totals << QStringLiteral("Income %1").arg(screen.monthlyIncome);
    if (!screen.monthlyBills.isEmpty())
        totals << QStringLiteral("Fixed bills %1").arg(screen.monthlyBills);
    monthlyTotals_->setText(totals.join(QStringLiteral(" · ")) + QStringLiteral(" per month"));
    monthlyTotals_->setVisible(hasPlan);
    leftAfterBills_->setText(QStringLiteral("%1 left after bills").arg(screen.leftAfterBills));
    leftAfterBills_->setVisible(!screen.leftAfterBills.isEmpty());
    leftAfterBills_->setProperty("negative", screen.billsExceedIncome);
    leftAfterBills_->style()->unpolish(leftAfterBills_);
    leftAfterBills_->style()->polish(leftAfterBills_);
    leftThisMonth_->setText(QStringLiteral("This month: %1 left after %2 spent")
                                .arg(screen.leftThisMonth, screen.monthSpending));
    leftThisMonth_->setVisible(!screen.leftThisMonth.isEmpty());
    monthlyMoneyHint_->setVisible(!hasPlan);
    monthlyMoneyAction_->setText(hasPlan ? QStringLiteral("Edit") : QStringLiteral("Add income && bills"));
    monthlyMoneyAction_->setAccessibleName(hasPlan ? QStringLiteral("Edit income and bills")
                                                   : QStringLiteral("Add income and bills"));

    while (auto *item = activeBudgetRows_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (const ActiveBudgetRow &budget : screen.activeBudgets)
        activeBudgetRows_->addWidget(makeActiveBudgetRow(budget));
    const bool noBudgets = screen.budgets.isEmpty();
    activeBudgetsEmpty_->setVisible(screen.activeBudgets.isEmpty());
    activeBudgetsEmptyTitle_->setText(noBudgets ? QStringLiteral("No budgets yet.")
                                              : QStringLiteral("No active budgets."));
    homeMascot_->setVisible(noBudgets);

    dailyAsOf_ = screen.asOf;
    if (!dailyCard_->isHidden()) refreshDailyWeek();
    const auto &weekly = screen.weeklySpending;
    weeklySpendingPeriod_->setText(weekly.period);
    weeklySpendingTotal_->setText(QStringLiteral("%1 total").arg(weekly.total));
    weeklySpendingPlot_->setSpending(weekly);
    weeklySpendingPlot_->setVisible(weekly.hasSpending);
    weeklySpendingEmpty_->setVisible(!weekly.hasSpending);
    weekHint_->setVisible(weekly.hasSpending);
    if (!weekly.hasSpending) {
        dailyCard_->hide();
        weeklyCard_->show();
    }

    const bool noExpenses = screen.expenses.isEmpty();
    recentExpensesEmpty_->setVisible(noExpenses);
    recentExpensesAction_->setText(noExpenses ? QStringLiteral("Log your first expense")
                                              : QStringLiteral("View all"));
    recentExpensesAction_->setAccessibleName(noExpenses ? recentExpensesAction_->text()
                                                         : QStringLiteral("View all transactions"));
    for (qsizetype index = 0; index < static_cast<qsizetype>(recentExpenses_.size()); ++index) {
        auto &row = recentExpenses_[index];
        const bool hasExpense = index < screen.expenses.size();
        row.container->setVisible(hasExpense);
        if (hasExpense) {
            const auto &expense = screen.expenses.at(index);
            row.glyph->setIcon(category_->itemIcon(category_->findText(expense.category)));
            row.category->setText(expense.category);
            row.date->setText(expense.date);
            row.tags->setExpense(expense);
            row.tags->setVisible(!expense.tags.isEmpty());
            row.amount->setText(expense.amount);
        }
    }
}

void BudgetView::showScreen(const BudgetScreen &screen) {
    // A refreshed history can put a different expense at the row being edited.
    if (expenseEditorPage_) closeExpenseEditor();
    // Edits and deletes can change which budget a row index refers to.
    if (pages_->currentWidget() == budgetOverviewPage_ || pages_->currentWidget() == budgetEditorPage_) {
        pages_->showPage(mainPage_);
        if (newBudgetAction_->isVisible()) newBudgetAction_->setFocus();
    }
    overviewRow_ = -1;
    editingRow_ = -1;
    budgetOverviewSource_.clear();
    showHome(screen);
    while (auto *item = budgetCards_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    QHash<QString, int> categoryCounts;
    for (const auto &budget : screen.budgets) ++categoryCounts[budget.category.toCaseFolded()];
    for (int row = 0; row < screen.budgets.size(); ++row) {
        const auto &budget = screen.budgets.at(row);
        const bool repeatedCategory = categoryCounts.value(budget.category.toCaseFolded()) > 1;
        budgetCards_->addWidget(makeBudgetCard(budget, row, repeatedCategory));
    }
    expensesTable_->setRowCount(screen.expenses.size());
    QFont amountFont = expensesTable_->font();
    amountFont.setBold(true);
    for (int row = 0; row < screen.expenses.size(); ++row) {
        const ExpenseRow &expense = screen.expenses.at(row);
        fillRow(expensesTable_, row, {expense.category, expense.amount, QString()});
        auto *category = expensesTable_->item(row, 0);
        category->setData(Qt::UserRole, expense.date);
        const QString description = QStringLiteral("%1, %2").arg(expense.category, expense.date);
        category->setData(Qt::AccessibleTextRole, description);
        category->setToolTip(description);
        auto *amount = expensesTable_->item(row, 1);
        amount->setFont(amountFont);
        amount->setToolTip(expense.amount);
        setExpenseTags(expensesTable_, row, expense);
    }
    historyExpenses_ = screen.expenses;
    rebuildExpenseHistoryDates(screen.expenses);
    rebuildExpenseHistoryFilters(screen.activeBudgetCategories);

    // Rows may have moved or gone, so a delete must not act on a stale highlight. This runs after
    // the refill because shrinking a table makes Qt re-select a row near the current one; clear()
    // drops that current index too, and the selection signals reset the delete actions.
    expensesTable_->selectionModel()->clear();
    budgetsEmpty_->setVisible(screen.budgets.isEmpty());
}

void BudgetView::showMessage(const QString &text, bool isError) {
    if (expenseEditorPage_) {
        setInlineMessage(expenseEditFeedback_, text, isError);
    } else if (pages_->currentWidget() == budgetEditorPage_) {
        setInlineMessage(editorFeedback_, text, isError);
    } else if (pages_->currentWidget() == budgetOverviewPage_) {
        setInlineMessage(overviewFeedback_, text, isError);
    } else if (expenseSheet_->acceptsInput()) {
        setInlineMessage(expenseFeedback_, text, isError);
        expenseSheet_->positionPanel();
    } else if (incomeSetupSheet_->acceptsInput()) {
        setInlineMessage(incomeSetupFeedback_, text, isError);
        incomeSetupSheet_->positionPanel();
    } else if (pages_->currentWidget() == recurringPage_) {
        setInlineMessage(recurringFeedback_, text, isError);
    } else {
        setInlineMessage(pages_->currentWidget() == expenseHistoryPage_ ? historyFeedback_ : feedback_,
                         text, isError);
    }
}

QWidget *BudgetView::makeMonthlyMoneyCard() {
    auto *card = new QWidget;
    card->setObjectName(QStringLiteral("monthlyMoney"));
    card->setProperty("pageCard", true);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 12, 16, 14);
    layout->setSpacing(4);
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Monthly plan"), 17, true), 1);
    monthlyMoneyAction_ = new QPushButton;
    monthlyMoneyAction_->setObjectName(QStringLiteral("monthlyMoneyAction"));
    monthlyMoneyAction_->setFlat(true);
    connect(monthlyMoneyAction_, &QPushButton::clicked, this, &BudgetView::openRecurringPage);
    heading->addWidget(monthlyMoneyAction_);
    layout->addLayout(heading);
    monthlyTotals_ = makeLabel(QString(), 12);
    monthlyTotals_->setTextFormat(Qt::PlainText);
    monthlyTotals_->setWordWrap(true);
    layout->addWidget(monthlyTotals_);
    leftAfterBills_ = makeLabel(QString(), 20, true);
    leftAfterBills_->setObjectName(QStringLiteral("leftAfterBills"));
    leftAfterBills_->setWordWrap(true);
    layout->addWidget(leftAfterBills_);
    leftThisMonth_ = makeLabel(QString(), 11, false, true);
    leftThisMonth_->setObjectName(QStringLiteral("leftThisMonth"));
    leftThisMonth_->setWordWrap(true);
    layout->addWidget(leftThisMonth_);
    monthlyMoneyHint_ = makeLabel(QStringLiteral("Add your income and fixed bills to see what "
                                                 "is left each month. On an allowance? Add just "
                                                 "your bills."), 12, false, true);
    monthlyMoneyHint_->setWordWrap(true);
    layout->addWidget(monthlyMoneyHint_);
    return card;
}

QWidget *BudgetView::makeIncomeSetupForm() {
    auto *box = new QWidget;
    box->setObjectName(QStringLiteral("incomeSetupForm"));
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(18, 14, 18, 18);
    layout->setSpacing(12);
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Set up your month"), 20, true), 1);
    auto *skip = makeButton(QStringLiteral("Skip for now"));
    skip->setObjectName(QStringLiteral("skipIncomeSetup"));
    skip->setFlat(true);
    skip->setAutoDefault(false);
    connect(skip, &QPushButton::clicked, this, &BudgetView::skipIncomeSetup);
    heading->addWidget(skip);
    layout->addLayout(heading);
    auto *intro = makeLabel(QStringLiteral("Add what comes in and the bills that go out every "
                                           "month, and Budgets will show what is left. Both "
                                           "are optional."), 12, false, true);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    incomeSetupForm_ = new IncomePlanForm;
    layout->addWidget(incomeSetupForm_);
    incomeSetupFeedback_ = makeLabel(QString(), 11);
    incomeSetupFeedback_->setAccessibleDescription(QStringLiteral("Setup status"));
    incomeSetupFeedback_->setWordWrap(true);
    incomeSetupFeedback_->hide();
    layout->addWidget(incomeSetupFeedback_);
    auto *save = makeButton(QStringLiteral("Save"), true);
    save->setObjectName(QStringLiteral("saveIncomeSetup"));
    save->setMinimumHeight(44);
    connect(save, &QPushButton::clicked, this, &BudgetView::saveIncomeSetup);
    connect(incomeSetupForm_->incomeField(), &QLineEdit::returnPressed, this,
            &BudgetView::saveIncomeSetup);
    layout->addWidget(save);
    return box;
}

void BudgetView::askIncomeSetup() {
    // Queued: loadSaved runs before the window is shown, and the sheet needs its size.
    QMetaObject::invokeMethod(this, [this] { openIncomeSetup(); }, Qt::QueuedConnection);
}

void BudgetView::openIncomeSetup() {
    // Suggested names cost nothing: a bill left without an amount is not saved.
    incomeSetupForm_->setForm({QString(),
                               {{QStringLiteral("Rent"), QString()},
                                {QStringLiteral("Utilities"), QString()},
                                {QStringLiteral("Phone"), QString()}}});
    setInlineMessage(incomeSetupFeedback_, {}, false);
    QRect bounds = rect();
    bounds.setTop(pages_->y());
    incomeSetupSheet_->setGeometry(bounds);
    incomeSetupSheet_->open(this, incomeSetupForm_->incomeField());
}

void BudgetView::saveIncomeSetup() {
    if (!incomeSetupSheet_->acceptsInput()) return;
    if (controller_.saveIncomePlan(incomeSetupForm_->incomeText(), incomeSetupForm_->bills())) {
        setInlineMessage(feedback_, incomeSetupFeedback_->text(), false);
        incomeSetupSheet_->dismiss();
    } else {
        incomeSetupForm_->incomeField()->setFocus();
    }
}

void BudgetView::skipIncomeSetup() {
    if (!incomeSetupSheet_->acceptsInput()) return;
    // A failed save leaves the sheet open with the error, so the answer is not lost.
    if (controller_.skipIncomeSetup()) {
        setInlineMessage(feedback_, incomeSetupFeedback_->text(), false);
        incomeSetupSheet_->dismiss();
    }
}

QWidget *BudgetView::makeRecurringPage() {
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("recurringScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("recurringPage"));
    auto *layout = makePageLayout(page);

    auto *back = makeButton(QStringLiteral("← Budgets"));
    back->setProperty("pageBack", true);
    back->setAccessibleName(QStringLiteral("Back to Budgets"));
    back->setFlat(true);
    layout->addWidget(back, 0, Qt::AlignLeft);
    connect(back, &QPushButton::clicked, this, &BudgetView::closeRecurringPage);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), scroll);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &BudgetView::closeRecurringPage);

    auto *heading = new QVBoxLayout;
    heading->setSpacing(4);
    heading->addWidget(makeLabel(QStringLiteral("Income & bills"), 23, true));
    auto *subtitle = makeLabel(QStringLiteral("Amounts per month. Budgets subtracts the "
                                              "bills from your income."), 11, false, true);
    subtitle->setWordWrap(true);
    heading->addWidget(subtitle);
    layout->addLayout(heading);

    auto *box = new QWidget;
    box->setProperty("pageCard", true);
    auto *fields = new QVBoxLayout(box);
    fields->setContentsMargins(16, 16, 16, 16);
    fields->setSpacing(12);
    recurringForm_ = new IncomePlanForm;
    fields->addWidget(recurringForm_);
    recurringFeedback_ = makeLabel(QString(), 12);
    recurringFeedback_->setAccessibleDescription(QStringLiteral("Status"));
    recurringFeedback_->setWordWrap(true);
    recurringFeedback_->hide();
    fields->addWidget(recurringFeedback_);
    auto *save = makeButton(QStringLiteral("Save changes"), true);
    save->setObjectName(QStringLiteral("saveRecurring"));
    save->setMinimumHeight(44);
    connect(save, &QPushButton::clicked, this, &BudgetView::saveRecurring);
    connect(recurringForm_->incomeField(), &QLineEdit::returnPressed, this,
            &BudgetView::saveRecurring);
    fields->addWidget(save);
    layout->addWidget(box);
    layout->addStretch();
    scroll->setWidget(page);
    return scroll;
}

void BudgetView::openRecurringPage() {
    recurringForm_->setForm(controller_.incomeForm());
    setInlineMessage(recurringFeedback_, {}, false);
    pages_->showPage(recurringPage_);
    recurringForm_->incomeField()->setFocus();
    recurringForm_->incomeField()->selectAll();
}

void BudgetView::closeRecurringPage() {
    pages_->showPage(mainPage_);
    monthlyMoneyAction_->setFocus();
}

void BudgetView::saveRecurring() {
    if (controller_.saveIncomePlan(recurringForm_->incomeText(), recurringForm_->bills())) {
        setInlineMessage(feedback_, recurringFeedback_->text(), false);
        closeRecurringPage();
    }
}

void BudgetView::askBudgetConflict(const QString &message) {
    // Queued so the controller's createBudget has returned before the box's event loop starts.
    QMetaObject::invokeMethod(this, [this, message] { showBudgetConflict(message); },
                              Qt::QueuedConnection);
}

void BudgetView::showBudgetConflict(const QString &message) {
    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(QStringLiteral("Budget already exists"));
    box.setText(message);
    QPushButton *update = box.addButton(QStringLiteral("Update existing budget"), QMessageBox::AcceptRole);
    QPushButton *another = box.addButton(QStringLiteral("Choose another category"), QMessageBox::ActionRole);
    QPushButton *cancel = box.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(update);
    box.setEscapeButton(cancel);
    box.exec();

    // Closing the box without a button counts as Cancel.
    const QAbstractButton *clicked = box.clickedButton();
    if (clicked == update) {
        controller_.resolveBudgetConflict(ConflictChoice::UpdateExisting);
    } else if (clicked == another) {
        controller_.resolveBudgetConflict(ConflictChoice::ChooseAnotherCategory);
        category_->setFocus();
    } else {
        controller_.resolveBudgetConflict(ConflictChoice::Cancel);
    }
}

void BudgetView::askDeleteConfirmation(const QString &message) {
    // Queued so the controller's requestDelete has returned before the box's event loop starts.
    QMetaObject::invokeMethod(this, [this, message] { showDeleteConfirmation(message); },
                              Qt::QueuedConnection);
}

void BudgetView::showDeleteConfirmation(const QString &message) {
    const bool remove = confirmDeletion(this, QStringLiteral("Confirm delete"), message,
                                        QStringLiteral("Delete"));
    controller_.resolveDelete(remove ? DeleteChoice::Delete : DeleteChoice::Cancel);
}
