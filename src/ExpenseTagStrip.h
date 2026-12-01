#pragma once

#include "BudgetDisplay.h"

#include <QFontMetrics>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QResizeEvent>
#include <QVector>

class ExpenseTagStrip final : public QWidget {
public:
    explicit ExpenseTagStrip(QWidget *parent = nullptr) : QWidget(parent) {
        setMinimumHeight(24);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        more_ = new QPushButton(QStringLiteral("..."), this);
        more_->setObjectName(QStringLiteral("expenseTagOverflow"));
        more_->setFocusPolicy(Qt::StrongFocus);
        more_->setAutoDefault(false);
        QFont type = more_->font();
        type.setPointSize(11);
        type.setWeight(QFont::Medium);
        more_->setFont(type);
        more_->hide();
        connect(more_, &QPushButton::clicked, this, [this] {
            QMessageBox box(this);
            box.setWindowTitle(tr("Expense tags"));
            box.setTextFormat(Qt::PlainText);
            box.setText(tags_.join(QLatin1Char('\n')));
            box.setStandardButtons(QMessageBox::Close);
            box.exec();
        });
    }

    void setExpense(const ExpenseRow &expense) {
        tags_ = expense.tags;
        for (auto *pill : pills_) delete pill;
        pills_.clear();
        for (const QString &tag : tags_) {
            auto *pill = new QLabel(this);
            pill->setObjectName(QStringLiteral("expenseTagPill"));
            pill->setTextFormat(Qt::PlainText);
            pill->setText(tag);
            pill->setAccessibleName(tr("Tag: %1").arg(tag));
            pill->setToolTip(tag);
            pill->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            QFont type = pill->font();
            type.setPointSize(11);
            type.setWeight(QFont::Medium);
            pill->setFont(type);
            pills_.append(pill);
        }
        more_->setAccessibleName(tr("Show all %1 tags").arg(tags_.size()));
        more_->setToolTip(tr("Show all %1 tags").arg(tags_.size()));
        arrange();
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        arrange();
    }

private:
    void arrange() {
        constexpr int horizontalPadding = 12;
        constexpr int gap = 4;
        const QFontMetrics metrics(more_->font());
        const auto pillWidth = [&](const QString &text) {
            return metrics.horizontalAdvance(text) + horizontalPadding;
        };
        const int available = qMax(0, width() - 4);
        const int overflowWidth = pillWidth(QStringLiteral("..."));
        const int y = (height() - 22) / 2;
        int x = 2;
        int shown = 0;
        int allTagsWidth = 0;
        for (int i = 0; i < tags_.size(); ++i)
            allTagsWidth += pillWidth(tags_[i]) + (i > 0 ? gap : 0);

        const bool needsOverflow = !tags_.isEmpty() && allTagsWidth > available;
        const int tagsRoom = needsOverflow ? qMax(0, available - overflowWidth - gap) : available;
        while (shown < pills_.size()) {
            const int itemWidth = pillWidth(tags_[shown]);
            const int usedWidth = x - 2;
            const int requiredWidth = itemWidth + (shown > 0 ? gap : 0);
            if (usedWidth + requiredWidth > tagsRoom) break;
            if (shown > 0) x += gap;
            pills_[shown]->setGeometry(x, y, itemWidth, 22);
            pills_[shown]->show();
            x += itemWidth;
            ++shown;
        }
        for (int i = shown; i < pills_.size(); ++i) pills_[i]->hide();

        const bool showOverflow = shown < tags_.size();
        more_->setVisible(showOverflow);
        if (showOverflow) {
            const int offset = x - 2 + (shown > 0 ? gap : 0);
            const int remaining = qMax(0, available - offset);
            const int buttonWidth = qMin(overflowWidth, remaining);
            more_->setGeometry(x + (shown > 0 ? gap : 0), y, buttonWidth, 22);
        }
    }

    QStringList tags_;
    QVector<QLabel *> pills_;
    QPushButton *more_ = nullptr;
};
