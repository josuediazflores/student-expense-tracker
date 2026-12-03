#include "DecisionSheet.h"

#include "ThemeTokens.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
QLabel *makeText(QWidget *parent, const QString &name, int pointSize, QFont::Weight weight,
                 bool muted = false) {
    auto *label = new QLabel(parent);
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    QFont font = label->font();
    font.setPointSize(pointSize);
    font.setWeight(weight);
    label->setFont(font);
    label->setProperty("muted", muted);
    return label;
}

QPushButton *makeChoice(QWidget *parent, const QString &name, bool primary) {
    auto *button = new QPushButton(parent);
    button->setObjectName(name);
    button->setProperty("primary", primary);
    button->setMinimumHeight(44);
    return button;
}
}  // namespace

DecisionSheet::DecisionSheet(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("decisionSheetForm"));
    // Made in reading order, so a screen reader hears the title, the change and the reason,
    // then the buttons.
    title_ = makeText(this, QStringLiteral("decisionTitle"), 15, QFont::Bold);
    title_->setWordWrap(true);
    beforeLabel_ = makeText(this, QStringLiteral("decisionBeforeLabel"), 12, QFont::Normal, true);
    beforeLabel_->setWordWrap(true);
    change_ = makeText(this, QStringLiteral("decisionChange"), 14, QFont::DemiBold);
    // Rich text, so only the after amount turns red.
    change_->setTextFormat(Qt::RichText);
    change_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    reason_ = makeText(this, QStringLiteral("decisionReason"), 12, QFont::Normal, true);
    reason_->setWordWrap(true);
    left_ = makeChoice(this, QStringLiteral("decisionLeft"), false);
    right_ = makeChoice(this, QStringLiteral("decisionRight"), true);
    close_ = new QPushButton(QStringLiteral("✕"), this);
    close_->setObjectName(QStringLiteral("decisionClose"));
    close_->setAccessibleName(QStringLiteral("Close"));
    close_->setFixedSize(30, 30);
    connect(left_, &QPushButton::clicked, this, [this] { choose(DecisionChoice::Left); });
    connect(right_, &QPushButton::clicked, this, [this] { choose(DecisionChoice::Right); });
    connect(close_, &QPushButton::clicked, this, [this] { choose(DecisionChoice::Dismiss); });
    // The sheet opens on the choice that keeps the plan as it was.
    setFocusProxy(left_);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 16, 18, 18);
    layout->setSpacing(12);
    auto *heading = new QHBoxLayout;
    heading->setSpacing(8);
    heading->addWidget(title_, 1);
    heading->addWidget(close_, 0, Qt::AlignTop);
    layout->addLayout(heading);
    auto *changeRow = new QHBoxLayout;
    changeRow->setSpacing(8);
    changeRow->addWidget(beforeLabel_, 1);
    changeRow->addWidget(change_);
    layout->addLayout(changeRow);
    layout->addWidget(reason_);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    buttons->addWidget(left_, 1);
    buttons->addWidget(right_, 1);
    layout->addLayout(buttons);

    setDark(false);
}

void DecisionSheet::setPrompt(const DecisionPrompt &prompt) {
    prompt_ = prompt;
    title_->setText(prompt.title);
    beforeLabel_->setText(prompt.beforeLabel);
    change_->setProperty("negative", prompt.afterIsNegative);
    // "→" is read as "right arrow"; "to" says what it means.
    change_->setAccessibleName(QStringLiteral("%1 to %2").arg(prompt.before, prompt.after));
    reason_->setText(prompt.reason);
    left_->setText(prompt.leftLabel);
    right_->setText(prompt.rightLabel);
    showChange();
}

void DecisionSheet::setDark(bool dark) {
    dark_ = dark;
    // The app stylesheet's text, @muted and @fill colors, set here too so the sheet reads the
    // same on its own. A widget's own stylesheet wins over the window's.
    const QString text = dark ? QStringLiteral("#f5f5f7") : QStringLiteral("#1d1d1f");
    const QString muted = dark ? QStringLiteral("#b5b5bf") : QStringLiteral("#60606b");
    const QString fill = dark ? QStringLiteral("#323237") : QStringLiteral("#ededf2");
    // Qt repolishes for a new stylesheet only once the widget is polished; the labels may be
    // already, from a size query, and would keep the old colors.
    ensurePolished();
    setStyleSheet(QStringLiteral(R"(
        QLabel { color: %1; }
        QLabel[muted="true"] { color: %2; }
        QPushButton#decisionClose {
            padding: 0; font-size: 13px; font-weight: 600;
            color: %2; background: %3; border: 2px solid %3; border-radius: 15px;
        }
        QPushButton#decisionClose:focus { border-color: palette(highlight); }
    )").arg(text, muted, fill));
    showChange();
    update();
}

void DecisionSheet::paintEvent(QPaintEvent *) {
    QPainter(this).fillRect(rect(), Theme::cardColor(dark_));
}

void DecisionSheet::showChange() {
    QString after = prompt_.after.toHtmlEscaped();
    if (prompt_.afterIsNegative)
        after = QStringLiteral("<span style=\"color:%1\">%2</span>")
                    .arg(Theme::statusColor(Theme::Status::Over, dark_).name(), after);
    change_->setText(prompt_.before.toHtmlEscaped() + QStringLiteral(" → ") + after);
}

void DecisionSheet::choose(DecisionChoice choice) {
    if (onChoice) onChoice(choice);
}
