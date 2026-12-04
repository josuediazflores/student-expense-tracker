// The Transactions tab: month cards of expenses, the search box, and the filter sheet.
#include "TransactionsPage.h"

#include "BudgetPageStack.h"
#include "ExpenseSheet.h"
#include "ImportSheet.h"
#include "PlaidSheets.h"
#include "RulesPage.h"
#include "SpendingWidgets.h"
#include "TransactionDetailPage.h"
#include <QToolBar>

namespace {
// The category's icon, tinted its color, on a light wash of that color. Without an icon (an
// unknown category, or no icon theme) a dot of the color stands in, so the category still
// shows. It paints with the current light or dark color.
class TransactionGlyph : public QWidget {
public:
    TransactionGlyph(const QIcon &icon, const QString &category) : icon_(icon), category_(category) {
        setFixedSize(32, 32);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        const QColor color = Theme::categoryColor(category_, appearanceIsDark());
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        QColor wash = color;
        wash.setAlphaF(0.18);
        painter.setBrush(wash);
        painter.drawRoundedRect(QRectF(rect()), 10, 10);
        const QPointF center = QRectF(rect()).center();
        if (icon_.isNull()) {
            painter.setBrush(color);
            painter.drawEllipse(center, 5, 5);
            return;
        }
        constexpr int kIcon = 18;
        QPixmap glyph = icon_.pixmap(QSize(kIcon, kIcon), devicePixelRatioF());
        {
            QPainter tint(&glyph);
            tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
            tint.fillRect(glyph.rect(), color);
        }
        painter.drawPixmap(center - QPointF(kIcon / 2.0, kIcon / 2.0), glyph);
    }

private:
    QIcon icon_;
    QString category_;
};

// A checkbox label shows "&" as typed instead of making it a shortcut.
QCheckBox *makeFilterCheck(const QString &value, const QString &name, bool checked) {
    auto *check = new QCheckBox(QString(value).replace(QLatin1Char('&'), QStringLiteral("&&")));
    check->setObjectName(name);
    check->setAccessibleName(value);
    check->setProperty("filterValue", value);
    check->setChecked(checked);
    check->setMinimumHeight(44);
    return check;
}

// Checkboxes in two columns when the widest label fits twice across, else in one, so a long
// name like "Health & wellness" is never clipped at the narrowest window. Its minimum width is
// one column; the sheet asks for the height that goes with the width it has.
class CheckGrid : public QLayout {
public:
    ~CheckGrid() override { qDeleteAll(items_); }

    void addItem(QLayoutItem *item) override {
        items_.append(item);
        invalidate();
    }
    int count() const override { return int(items_.size()); }
    QLayoutItem *itemAt(int index) const override { return items_.value(index); }
    QLayoutItem *takeAt(int index) override {
        if (index < 0 || index >= items_.size()) return nullptr;
        invalidate();
        return items_.takeAt(index);
    }

    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return rowsFor(columnsFor(width)) * rowHeight(); }
    QSize sizeHint() const override { return {2 * columnWidth() + kGap, heightForWidth(2 * columnWidth() + kGap)}; }
    // The height is the shortest it can be (two columns); heightForWidth() gives the real one.
    QSize minimumSize() const override { return {columnWidth(), rowsFor(2) * rowHeight()}; }

    void setGeometry(const QRect &rect) override {
        QLayout::setGeometry(rect);
        const int columns = columnsFor(rect.width());
        const int cellWidth = (rect.width() - (columns - 1) * kGap) / columns;
        for (int i = 0; i < items_.size(); ++i)
            items_[i]->setGeometry(QRect(rect.x() + (i % columns) * (cellWidth + kGap),
                                         rect.y() + (i / columns) * rowHeight(), cellWidth,
                                         rowHeight()));
    }

private:
    static constexpr int kGap = 12;

    int columnWidth() const {
        int widest = 0;
        for (const QLayoutItem *item : items_) widest = qMax(widest, item->sizeHint().width());
        return widest;
    }
    int rowHeight() const {
        int tallest = 0;
        for (const QLayoutItem *item : items_) tallest = qMax(tallest, item->sizeHint().height());
        return tallest;
    }
    int columnsFor(int width) const { return width >= 2 * columnWidth() + kGap ? 2 : 1; }
    int rowsFor(int columns) const { return (int(items_.size()) + columns - 1) / columns; }

    QList<QLayoutItem *> items_;
};

// The checkboxes, in the order given.
QList<QCheckBox *> fillChecks(QLayout *grid, const QStringList &values, const QString &name,
                              const std::function<bool(const QString &)> &checked) {
    while (QLayoutItem *item = grid->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    QList<QCheckBox *> checks;
    for (const QString &value : values) {
        auto *check = makeFilterCheck(value, name, checked(value));
        grid->addWidget(check);
        checks.append(check);
    }
    return checks;
}

QStringList checkedValues(const QList<QCheckBox *> &checks) {
    QStringList values;
    for (const QCheckBox *check : checks)
        if (check->isChecked()) values.append(check->property("filterValue").toString());
    return values;
}

QString dateFilterLabel(const QDate &from, const QDate &to) {
    const auto dateText = [](const QDate &date) { return date.toString(kDateFormat); };
    if (!to.isValid()) return QObject::tr("From %1").arg(dateText(from));
    if (!from.isValid()) return QObject::tr("Through %1").arg(dateText(to));
    if (from == to) return dateText(from);
    if (from.day() == 1 && to == from.addMonths(1).addDays(-1))
        return from.toString(QStringLiteral("MMMM yyyy"));
    const QString start = from.year() == to.year() ? from.toString(QStringLiteral("MMM d")) : dateText(from);
    return QObject::tr("%1 to %2").arg(start, dateText(to));
}
}  // namespace

TransactionsPage::TransactionsPage(BudgetController &controller, BudgetPageStack *pages,
                                   QWidget *mainPage, BudgetView *sheetHost)
    : controller_(controller) {
    setObjectName(QStringLiteral("transactionsPage"));
    auto *layout = makePageLayout(this);
    layout->setSpacing(10);
    icons_ = makeCategoryPicker();
    icons_->setParent(this);
    icons_->hide();

    auto *header = new QHBoxLayout;
    header->setSpacing(8);
    search_ = new QLineEdit;
    search_->setObjectName(QStringLiteral("transactionSearch"));
    search_->setProperty("formField", true);
    search_->setPlaceholderText(QStringLiteral("Search by name"));
    search_->setAccessibleName(QStringLiteral("Search transactions by name"));
    search_->setClearButtonEnabled(true);
    search_->setMaxLength(kExpenseNameMaxLength);
    search_->setMinimumHeight(44);
    header->addWidget(search_, 1);
    filtersButton_ = makeButton(QStringLiteral("Filters"));
    filtersButton_->setObjectName(QStringLiteral("transactionFiltersButton"));
    filtersButton_->setMinimumHeight(44);
    header->addWidget(filtersButton_);
    rulesButton_ = makeButton(QStringLiteral("Rules"));
    rulesButton_->setObjectName(QStringLiteral("transactionRulesButton"));
    rulesButton_->setAccessibleName(QStringLiteral("Category rules"));
    rulesButton_->setMinimumHeight(44);
    header->addWidget(rulesButton_);
    importButton_ = makeButton(QStringLiteral("Import"));
    importButton_->setObjectName(QStringLiteral("transactionImportButton"));
    importButton_->setAccessibleName(QStringLiteral("Import expenses"));
    importButton_->setMinimumHeight(44);
    header->addWidget(importButton_);
    layout->addLayout(header);

    filterChips_ = new QToolBar;
    filterChips_->setObjectName(QStringLiteral("activeTransactionFilters"));
    filterChips_->setAccessibleName(tr("Active filters"));
    filterChips_->setToolButtonStyle(Qt::ToolButtonTextOnly);
    filterChips_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    filterChips_->hide();
    layout->addWidget(filterChips_);

    feedback_ = makeFeedbackLabel(QStringLiteral("transactionsFeedback"));
    layout->addWidget(feedback_);
    error_ = makeFeedbackLabel(QStringLiteral("transactionsError"));
    layout->addWidget(error_);

    auto *content = new QWidget;
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(14);
    months_ = new QVBoxLayout;
    months_->setSpacing(14);
    contentLayout->addLayout(months_);

    empty_ = new QWidget;
    empty_->setObjectName(QStringLiteral("transactionsEmpty"));
    empty_->setProperty("pageCard", true);
    auto *emptyLayout = new QVBoxLayout(empty_);
    emptyLayout->setContentsMargins(16, 24, 16, 24);
    emptyLayout->setSpacing(6);
    emptyTitle_ = makeLabel(QString(), 15, true);
    emptyTitle_->setObjectName(QStringLiteral("emptyStateTitle"));
    emptyTitle_->setAlignment(Qt::AlignCenter);
    emptyHint_ = makeLabel(QString(), 12, false, true);
    emptyHint_->setObjectName(QStringLiteral("emptyStateHint"));
    emptyHint_->setAlignment(Qt::AlignCenter);
    emptyHint_->setWordWrap(true);
    emptyClear_ = makeButton(QStringLiteral("Clear filters"));
    emptyClear_->setObjectName(QStringLiteral("clearTransactionFilters"));
    emptyClear_->setMinimumHeight(44);
    emptyLayout->addWidget(emptyTitle_);
    emptyLayout->addWidget(emptyHint_);
    emptyLayout->addSpacing(6);
    emptyLayout->addWidget(emptyClear_, 0, Qt::AlignHCenter);
    contentLayout->addWidget(empty_);
    contentLayout->addStretch(1);
    auto *scroll = makeClearScroll(content);
    scroll->setObjectName(QStringLiteral("transactionsScroll"));
    layout->addWidget(scroll, 1);

    rules_ = new RulesPage(controller_, pages, mainPage, sheetHost);
    pages->addWidget(rules_);
    detail_ = new TransactionDetailPage(controller_, pages, mainPage, sheetHost, rules_,
                                        [this](int shownRow) -> QWidget * {
        for (QPushButton *row : findChildren<QPushButton *>(QStringLiteral("transactionRow")))
            if (row->property("shownRow").toInt() == shownRow) return row;
        return search_;
    });
    pages->addWidget(detail_);
    filterSheet_ = new ExpenseSheet(pages, makeFilterForm(), sheetHost,
                                    QStringLiteral("Filter transactions"));
    filterSheet_->setObjectName(QStringLiteral("transactionFilterSheet"));
    importForm_ = makeImportForm();
    importSheet_ = new ExpenseSheet(pages, importForm_, sheetHost, QStringLiteral("Import expenses"));
    importSheet_->setObjectName(QStringLiteral("transactionImportSheet"));

    connect(search_, &QLineEdit::textChanged, this, [this](const QString &text) {
        filter_.query = text;
        clearMessage();
        refreshList();
    });
    connect(filtersButton_, &QPushButton::clicked, this, &TransactionsPage::openFilterSheet);
    connect(rulesButton_, &QPushButton::clicked, this, [this] { rules_->open(rulesButton_); });
    connect(importButton_, &QPushButton::clicked, this, &TransactionsPage::chooseImport);
    connect(emptyClear_, &QPushButton::clicked, this, [this] {
        clearFilters(true);
        search_->setFocus();
    });
}

void TransactionsPage::refresh() {
    refreshList();
    rules_->refresh();
    detail_->screenChanged();
}

void TransactionsPage::refreshList() {
    screen_ = controller_.transactionsScreen(filter_);
    filtersButton_->setText(screen_.activeFilters ? QStringLiteral("Filters (%1)").arg(screen_.activeFilters)
                                                  : QStringLiteral("Filters"));
    filtersButton_->setAccessibleName(screen_.activeFilters
                                          ? QStringLiteral("Filters, %1 in use").arg(screen_.activeFilters)
                                          : QStringLiteral("Filters"));
    setInlineMessage(error_, screen_.error, true);

    while (QLayoutItem *item = months_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (const TransactionMonth &month : screen_.months) {
        QWidget *card = makeMonthCard(month);
        months_->addWidget(card);
        // Shown at once rather than when the layout gets to it, so a row can take the focus.
        card->show();
    }

    const bool searching = !filter_.query.trimmed().isEmpty();
    const bool filtering = screen_.activeFilters > 0;
    if (screen_.totalCount == 0) {
        emptyTitle_->setText(QStringLiteral("No transactions yet"));
        emptyHint_->setText(QStringLiteral("Tap + to log your first expense."));
    } else {
        emptyTitle_->setText(QStringLiteral("No matching transactions"));
        emptyHint_->setText(QStringLiteral("Try another search or clear the filters."));
    }
    // The button says what it clears, so it never looks like it did nothing.
    emptyClear_->setText(searching && filtering ? QStringLiteral("Clear search and filters")
                         : searching             ? QStringLiteral("Clear search")
                                                 : QStringLiteral("Clear filters"));
    emptyClear_->setVisible(screen_.totalCount > 0 && (searching || filtering));
    empty_->setVisible(screen_.months.isEmpty());
}

void TransactionsPage::openWith(const TransactionFilter &filter) {
    filter_ = filter;
    {
        const QSignalBlocker blocker(search_);
        search_->setText(filter.query);
    }
    clearMessage();
    refreshFilterChips();
    refreshList();
}

void TransactionsPage::refreshFilterChips() {
    for (QAction *action : filterChips_->actions()) {
        filterChips_->removeAction(action);
        action->deleteLater();
    }
    const auto addChip = [this](const QString &label, const QString &description,
                                std::function<void(TransactionFilter &)> remove) {
        QString text = label;
        text.replace(QLatin1Char('&'), QStringLiteral("&&"));
        auto *action = filterChips_->addAction(text + QStringLiteral("  ×"));
        action->setToolTip(description);
        auto *button = filterChips_->widgetForAction(action);
        button->setProperty("filterChip", true);
        button->setFocusPolicy(Qt::StrongFocus);
        button->setAccessibleName(description);
        button->setCursor(Qt::PointingHandCursor);
        connect(action, &QAction::triggered, this, [this, remove] {
            TransactionFilter next = filter_;
            remove(next);
            openWith(next);
            filtersButton_->setFocus();
        });
    };
    for (const QString &category : filter_.categories)
        addChip(category, tr("Remove category filter: %1").arg(category),
                [category](TransactionFilter &f) { f.categories.removeAll(category); });
    for (const QString &tag : filter_.tags)
        addChip(QStringLiteral("#") + tag, tr("Remove tag filter: %1").arg(tag),
                [tag](TransactionFilter &f) { f.tags.removeAll(tag); });
    if (filter_.from.isValid() || filter_.to.isValid()) {
        const QString label = dateFilterLabel(filter_.from, filter_.to);
        addChip(label, tr("Remove date filter: %1").arg(label),
                [](TransactionFilter &f) { f.from = {}; f.to = {}; });
    }
    const QString min = filter_.minAmount.trimmed();
    const QString max = filter_.maxAmount.trimmed();
    if (!min.isEmpty() || !max.isEmpty()) {
        QString label;
        if (min.isEmpty()) label = tr("Up to $%1").arg(max);
        else if (max.isEmpty()) label = tr("From $%1").arg(min);
        else label = tr("$%1 to $%2").arg(min, max);
        addChip(label, tr("Remove amount filter: %1").arg(label),
                [](TransactionFilter &f) { f.minAmount.clear(); f.maxAmount.clear(); });
    }
    filterChips_->setVisible(!filterChips_->actions().isEmpty());
}

void TransactionsPage::clearMessage() { setInlineMessage(feedback_, {}, false); }

bool TransactionsPage::showMessage(const QString &text, bool isError) {
    // The Rules page first: its Create rule sheet can sit over the detail page.
    if (rules_->showMessage(text, isError) || detail_->showMessage(text, isError)) return true;
    if (!isVisible()) return false;
    setInlineMessage(feedback_, text, isError);
    return true;
}

QList<ExpenseSheet *> TransactionsPage::sheets() const {
    return QList<ExpenseSheet *>{filterSheet_, importSheet_} + detail_->sheets() + rules_->sheets();
}

QWidget *TransactionsPage::makeMonthCard(const TransactionMonth &month) {
    auto *card = new QWidget;
    card->setObjectName(QStringLiteral("transactionMonth"));
    card->setProperty("pageCard", true);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 12, 16, 6);
    layout->setSpacing(0);
    auto *heading = new QHBoxLayout;
    auto *title = makeLabel(month.title, 17, true);
    title->setTextFormat(Qt::PlainText);
    auto *total = makeLabel(month.total, 13, true);
    total->setTextFormat(Qt::PlainText);
    total->setAccessibleName(QStringLiteral("%1 total, %2").arg(month.title, month.total));
    heading->addWidget(title, 1);
    heading->addWidget(total);
    layout->addLayout(heading);
    layout->addSpacing(4);
    for (const TransactionRow &row : month.rows) layout->addWidget(makeRow(row));
    return card;
}

QWidget *TransactionsPage::makeRow(const TransactionRow &row) {
    auto *container = new QWidget;
    container->setProperty("recentExpenseRow", true);
    auto *outer = new QVBoxLayout(container);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *button = new BudgetCard;
    button->setObjectName(QStringLiteral("transactionRow"));
    // Drawn like a link: no button fill, and the accent border when it has focus.
    button->setProperty("pageBack", true);
    button->setCursor(Qt::PointingHandCursor);
    button->setAccessibleName(
        QStringLiteral("%1, %2, %3, %4").arg(row.title, row.category, row.date, row.amount));
    button->setToolTip(row.title);
    // The detail page finds the row again by it, once the list is rebuilt.
    button->setProperty("shownRow", row.shownRow);
    auto *line = new QHBoxLayout(button);
    line->setContentsMargins(2, 8, 2, 8);
    line->setSpacing(10);
    line->addWidget(new TransactionGlyph(categoryIcon(icons_, row.category), row.category));
    auto *text = new QVBoxLayout;
    text->setSpacing(2);
    auto *title = new ElidedLabel(row.title);
    QFont titleFont = title->font();
    titleFont.setPointSize(12);
    title->setFont(titleFont);
    text->addWidget(title);
    const QString subtitle = row.name.isEmpty() ? row.date :
        QStringLiteral("%1 · %2").arg(row.category, row.dateValue.toString(QStringLiteral("MMM d")));
    auto *metadata = new ElidedLabel(subtitle);
    QFont metadataFont = metadata->font();
    metadataFont.setPointSize(11);
    metadata->setFont(metadataFont);
    metadata->setProperty("muted", true);
    metadata->setToolTip(subtitle);
    text->addWidget(metadata);
    line->addLayout(text, 1);
    auto *amount = makeLabel(row.amount, 12, true);
    amount->setTextFormat(Qt::PlainText);
    amount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    line->addWidget(amount);
    outer->addWidget(button);
    // The pageBack style gives the button a 28 px minimum, which a long list squeezes rows
    // down to; the container keeps the whole row, and a 44 px touch target.
    container->setMinimumHeight(qMax(44, line->minimumSize().height()));
    connect(button, &QPushButton::clicked, this, [this, row] {
        clearMessage();
        detail_->open(row);
    });
    return container;
}

QWidget *TransactionsPage::makeFilterForm() {
    auto *form = new QWidget;
    const SheetForm sheet = makeSheetForm(form, QStringLiteral("transactionFilterForm"),
                                          QStringLiteral("Filters"));
    QVBoxLayout *layout = sheet.layout;
    connect(sheet.cancel, &QPushButton::clicked, this, [this] { filterSheet_->dismiss(); });

    layout->addWidget(makeLabel(QStringLiteral("Categories"), 13, true));
    categoryGrid_ = new CheckGrid;
    layout->addLayout(categoryGrid_);

    tagsSection_ = new QWidget;
    auto *tags = new QVBoxLayout(tagsSection_);
    tags->setContentsMargins(0, 0, 0, 0);
    tags->setSpacing(8);
    tags->addWidget(makeLabel(QStringLiteral("Tags"), 13, true));
    tagGrid_ = new CheckGrid;
    tags->addLayout(tagGrid_);
    layout->addWidget(tagsSection_);

    // Each end of the range is off ("Any") until its box is ticked.
    layout->addWidget(makeLabel(QStringLiteral("Date"), 13, true));
    auto *dates = new QGridLayout;
    dates->setHorizontalSpacing(10);
    dates->setVerticalSpacing(8);
    dates->setColumnStretch(1, 1);
    const auto addDate = [this, dates](int row, const QString &text, const QString &name,
                                       const QString &accessibleName, QCheckBox **enabled,
                                       QDateEdit **edit) {
        *enabled = new QCheckBox(text);
        (*enabled)->setObjectName(name + QStringLiteral("Enabled"));
        (*enabled)->setAccessibleName(accessibleName);
        (*enabled)->setAccessibleDescription(QStringLiteral("Unticked means any date."));
        (*enabled)->setMinimumHeight(44);
        *edit = makeDateEdit(QDate::currentDate());
        (*edit)->setObjectName(name);
        (*edit)->setAccessibleName(accessibleName);
        (*edit)->setMinimumHeight(44);
        (*edit)->setEnabled(false);
        dates->addWidget(*enabled, row, 0);
        dates->addWidget(*edit, row, 1);
        connect(*enabled, &QCheckBox::toggled, *edit, &QWidget::setEnabled);
    };
    addDate(0, QStringLiteral("From"), QStringLiteral("transactionFilterFrom"),
            QStringLiteral("From date"), &fromEnabled_, &from_);
    addDate(1, QStringLiteral("To"), QStringLiteral("transactionFilterTo"),
            QStringLiteral("To date"), &toEnabled_, &to_);
    layout->addLayout(dates);

    layout->addWidget(makeLabel(QStringLiteral("Amount"), 13, true));
    auto *amounts = new QHBoxLayout;
    amounts->setSpacing(10);
    const auto addAmount = [amounts](const QString &name, const QString &placeholder,
                                     const QString &accessibleName) {
        auto *edit = new QLineEdit;
        edit->setObjectName(name);
        edit->setProperty("formField", true);
        edit->setPlaceholderText(placeholder);
        edit->setAccessibleName(accessibleName);
        edit->setMinimumHeight(44);
        amounts->addWidget(edit, 1);
        return edit;
    };
    minAmount_ = addAmount(QStringLiteral("transactionFilterMin"), QStringLiteral("Min $"),
                           QStringLiteral("Minimum amount ($)"));
    maxAmount_ = addAmount(QStringLiteral("transactionFilterMax"), QStringLiteral("Max $"),
                           QStringLiteral("Maximum amount ($)"));
    layout->addLayout(amounts);

    filterError_ = makeLabel(QString(), 11);
    filterError_->setObjectName(QStringLiteral("transactionFilterError"));
    filterError_->setAccessibleDescription(QStringLiteral("Filter message"));
    filterError_->setWordWrap(true);
    filterError_->hide();
    layout->addWidget(filterError_);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    auto *clear = makeButton(QStringLiteral("Clear filters"));
    clear->setObjectName(QStringLiteral("transactionFilterClear"));
    clear->setMinimumHeight(44);
    applyFilters_ = makeButton(QStringLiteral("Apply"), true);
    applyFilters_->setObjectName(QStringLiteral("transactionFilterApply"));
    applyFilters_->setMinimumHeight(44);
    buttons->addWidget(clear, 1);
    buttons->addWidget(applyFilters_, 1);
    layout->addLayout(buttons);
    connect(clear, &QPushButton::clicked, this, [this] { clearFilters(false); });
    connect(applyFilters_, &QPushButton::clicked, this, &TransactionsPage::applyFilterForm);
    connect(minAmount_, &QLineEdit::returnPressed, applyFilters_, &QPushButton::click);
    connect(maxAmount_, &QLineEdit::returnPressed, applyFilters_, &QPushButton::click);
    return form;
}

void TransactionsPage::openFilterSheet() {
    fillFilterForm();
    filterSheet_->open(filtersButton_, categoryChecks_.isEmpty() ? static_cast<QWidget *>(minAmount_)
                                                                 : categoryChecks_.constFirst());
}

void TransactionsPage::fillFilterForm() {
    categoryChecks_ = fillChecks(categoryGrid_, screen_.categories,
                                 QStringLiteral("transactionFilterCategory"),
                                 [this](const QString &category) {
                                     return filter_.categories.contains(category, Qt::CaseInsensitive);
                                 });
    tagChecks_ = fillChecks(tagGrid_, screen_.tags, QStringLiteral("transactionFilterTag"),
                            [this](const QString &tag) {
                                return filter_.tags.contains(tag, Qt::CaseInsensitive);
                            });
    tagsSection_->setVisible(!screen_.tags.isEmpty());
    fromEnabled_->setChecked(filter_.from.isValid());
    if (filter_.from.isValid()) from_->setDate(filter_.from);
    toEnabled_->setChecked(filter_.to.isValid());
    if (filter_.to.isValid()) to_->setDate(filter_.to);
    minAmount_->setText(filter_.minAmount);
    maxAmount_->setText(filter_.maxAmount);
    setInlineMessage(filterError_, {}, false);
}

TransactionFilter TransactionsPage::filterFromForm() const {
    TransactionFilter filter;
    filter.query = filter_.query;
    filter.categories = checkedValues(categoryChecks_);
    filter.tags = checkedValues(tagChecks_);
    if (fromEnabled_->isChecked()) filter.from = from_->date();
    if (toEnabled_->isChecked()) filter.to = to_->date();
    filter.minAmount = minAmount_->text().trimmed();
    filter.maxAmount = maxAmount_->text().trimmed();
    return filter;
}

void TransactionsPage::applyFilterForm() {
    const TransactionFilter filter = filterFromForm();
    // A bad amount range stays in the sheet, so the list behind keeps working filters.
    const QString error = controller_.transactionsScreen(filter).error;
    if (!error.isEmpty()) {
        setInlineMessage(filterError_, error, true);
        filterSheet_->positionPanel();
        return;
    }
    openWith(filter);
    filterSheet_->dismiss();
}

void TransactionsPage::clearFilters(bool clearSearch) {
    TransactionFilter cleared;
    if (!clearSearch) cleared.query = filter_.query;
    openWith(cleared);
    filterSheet_->dismiss();
}

ImportSheet *TransactionsPage::makeImportForm() {
    auto *form = new ImportSheet;
    form->onCancel = [this] { importSheet_->dismiss(); };
    form->onColumnsChosen = [this](const CsvColumns &columns) {
        // The file's path travels in the preview the sheet is showing.
        const ImportPreview preview =
            controller_.previewCsvImport(importForm_->editedPreview().path, columns);
        importForm_->showPreview(preview);
        importSheet_->positionPanel();
        if (auto *confirm = importForm_->findChild<QPushButton *>(QStringLiteral("importConfirm")))
            confirm->setFocus();
    };
    form->onImport = [this](const ImportPreview &preview) {
        const ImportResult result = controller_.importCsvRows(preview, QDate::currentDate());
        importSheet_->dismiss();
        // A failed import says why on the page's own message line and has no summary.
        if (result.message.isEmpty()) return;
        // Only the latest import can be undone, so a CSV import forgets an earlier bank cursor.
        cursorBeforeBankImport_.reset();
        // A kept bank import moves the cursor on, so the next one fetches only what is new.
        if (preview.formatName == QLatin1String("Plaid sandbox")) {
            cursorBeforeBankImport_ = PlaidSettings::cursor(plaidSettings_);
            PlaidSettings::saveCursor(plaidSettings_, bankCursor_);
        }
        showImportSummary(result);
    };
    return form;
}

void TransactionsPage::chooseImportFile() {
    QFileDialog dialog(this, QStringLiteral("Import CSV"));
    dialog.setAcceptMode(QFileDialog::AcceptOpen);
    dialog.setFileMode(QFileDialog::ExistingFile);
    dialog.setNameFilter(QStringLiteral("CSV files (*.csv)"));
    dialog.setDirectory(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    if (dialog.exec() != QDialog::Accepted) return;
    importFile(dialog.selectedFiles().constFirst());
}

void TransactionsPage::chooseImport() {
    std::unique_ptr<AskSheet> sheet = makeImportChoiceSheet(
        this, PlaidSettings::connected(plaidSettings_), PlaidSettings::hasSavedKeys(plaidSettings_));
    sheet->setAnimated(sheetsAnimate(*this));
    const QPushButton *clicked = sheet->ask();
    const QString choice = clicked ? clicked->objectName() : QString();
    sheet.reset();
    if (choice == QLatin1String("importFromCsv")) {
        chooseImportFile();
    } else if (choice == QLatin1String("importFromBank")) {
        importFromBank();
    } else if (choice == QLatin1String("importDisconnectBank")) {
        PlaidSettings::disconnect(plaidSettings_);
        setInlineMessage(feedback_, QStringLiteral("Bank disconnected. Imported expenses stay."), false);
    } else if (choice == QLatin1String("importRemoveKeys")) {
        PlaidSettings::removeKeys(plaidSettings_);
        setInlineMessage(feedback_, QStringLiteral("Plaid keys removed from this computer."), false);
    }
}

void TransactionsPage::importFromBank() {
    if (PlaidSettings::keys(plaidSettings_).isEmpty()) {
        std::unique_ptr<AskSheet> sheet = makePlaidKeysSheet(this);
        sheet->setAnimated(sheetsAnimate(*this));
        const QPushButton *clicked = sheet->ask();
        if (!clicked || clicked->objectName() != QLatin1String("plaidKeysSave")) return;
        PlaidSettings::saveKeys(
            plaidSettings_,
            sheet->findChild<QLineEdit *>(QStringLiteral("plaidClientIdField"))->text().trimmed(),
            sheet->findChild<QLineEdit *>(QStringLiteral("plaidSecretField"))->text().trimmed());
    }
    clearMessage();
    importButton_->setEnabled(false);
    importButton_->setText(QStringLiteral("Connecting…"));
    plaidClient_.fetch([this](const PlaidFetch &fetched) { showBankImport(fetched); });
}

void TransactionsPage::showBankImport(const PlaidFetch &fetched) {
    importButton_->setText(QStringLiteral("Import"));
    importButton_->setEnabled(true);
    if (!fetched.error.isEmpty()) {
        QString message = fetched.error;
        // Rejected saved keys would fail the same way every time, so ask for them again.
        if (message == kInvalidApiKeysSentence && !PlaidSettings::keys(plaidSettings_).fromEnvironment) {
            PlaidSettings::removeKeys(plaidSettings_);
            message += QStringLiteral(" Enter them again on the next import.");
        }
        AskSheet sheet(this, QStringLiteral("Bank import"), message);
        sheet.setAnimated(sheetsAnimate(*this));
        sheet.setDefaultChoice(sheet.addChoice(QStringLiteral("OK"), AskSheet::Role::Primary));
        sheet.ask();
        return;
    }
    const ImportPreview preview = controller_.previewBankImport(fetched.added);
    bankCursor_ = fetched.nextCursor;
    // Nothing new to keep, so there is no import to wait for before moving the cursor on.
    if (preview.error.isEmpty() && preview.rows.isEmpty())
        PlaidSettings::saveCursor(plaidSettings_, bankCursor_);
    openImportSheet(preview);
}

void TransactionsPage::importFile(const QString &path) {
    openImportSheet(controller_.previewCsvImport(path));
}

void TransactionsPage::openImportSheet(const ImportPreview &preview) {
    if (!preview.error.isEmpty()) {
        setInlineMessage(feedback_, preview.error, true);
        return;
    }
    clearMessage();
    importForm_->setDark(appearanceIsDark());
    importForm_->showPreview(preview);
    const QString firstField = preview.needsColumns ? QStringLiteral("importColumnsContinue")
                               : !preview.rows.isEmpty() ? QStringLiteral("importConfirm")
                                                         : QStringLiteral("importSheetCancel");
    importSheet_->open(importButton_, importForm_->findChild<QPushButton *>(firstField));
}

void TransactionsPage::showImportSummary(const ImportResult &result) {
    AskSheet sheet(this, QStringLiteral("Import done"), result.message,
                   result.added > 0 ? QStringLiteral("Tagged %1.").arg(result.tag) : QString());
    sheet.setAnimated(sheetsAnimate(*this));
    auto *done = sheet.addChoice(QStringLiteral("Done"), AskSheet::Role::Primary);
    QPushButton *undo = result.canUndo ? sheet.addChoice(QStringLiteral("Undo import"),
                                                         AskSheet::Role::Destructive)
                                       : nullptr;
    sheet.setDefaultChoice(done);
    const QPushButton *clicked = sheet.ask();
    if (undo && clicked == undo && controller_.undoLastImport() && cursorBeforeBankImport_)
        PlaidSettings::saveCursor(plaidSettings_, *cursorBeforeBankImport_);
}
