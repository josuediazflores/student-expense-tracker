#pragma once

// Budgets page parts.

#include "Theme.h"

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
