#include "ImportSheet.h"

#include "SpendingWidgets.h"
#include "ThemeTokens.h"

#include <QAction>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace {
constexpr int kTouchHeight = 44;

QLabel *makeText(const QString &text, int pointSize, bool bold = false, bool muted = false) {
    auto *label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    QFont font = label->font();
    font.setPointSize(pointSize);
    font.setBold(bold);
    label->setFont(font);
    label->setProperty("muted", muted);
    return label;
}

QPushButton *makeButton(const QString &text, const QString &name) {
    auto *button = new QPushButton(text);
    button->setObjectName(name);
    button->setMinimumHeight(kTouchHeight);
    button->setAutoDefault(false);
    return button;
}

// A rounded button that stays pressed, drawn by the app stylesheet's choicePill rule.
QPushButton *makeChoice(const QString &text, const QString &name) {
    QPushButton *pill = makeButton(text, name);
    pill->setProperty("choicePill", true);
    pill->setCheckable(true);
    return pill;
}

// A button's "&" would make a shortcut, so a category like "Rent & utilities" is doubled.
QString buttonText(const QString &text) {
    return QString(text).replace(QLatin1Char('&'), QStringLiteral("&&"));
}

// A file name long enough to widen the sheet keeps its start and end.
QString shortFileName(const QString &name) {
    constexpr int kMax = 32;
    return name.size() <= kMax ? name : name.left(14) + QChar(0x2026) + name.right(kMax - 15);
}

QString countText(int count, const char *one, const char *many) {
    return QStringLiteral("%1 %2").arg(count).arg(QLatin1String(count == 1 ? one : many));
}

int columnOf(const QComboBox *box) {
    const QVariant data = box->currentData();
    return data.isValid() ? data.toInt() : -1;
}

void choose(QComboBox *box, int column) {
    const int index = box->findData(column);
    box->setCurrentIndex(index < 0 ? 0 : index);
}
}  // namespace

ImportSheet::ImportSheet(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("importSheetForm"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 14, 18, 18);
    layout->setSpacing(12);

    auto *heading = new QHBoxLayout;
    title_ = makeText(QStringLiteral("Import expenses"), 20, true);
    title_->setObjectName(QStringLiteral("importSheetTitle"));
    cancel_ = makeButton(QStringLiteral("Cancel"), QStringLiteral("importSheetCancel"));
    cancel_->setProperty("pageBack", true);
    cancel_->setFlat(true);
    heading->addWidget(title_, 1);
    heading->addWidget(cancel_, 0, Qt::AlignTop);
    layout->addLayout(heading);
    connect(cancel_, &QPushButton::clicked, this, [this] {
        if (onCancel) onCancel();
    });

    error_ = makeText(QString(), 12);
    error_->setObjectName(QStringLiteral("importSheetError"));
    error_->setProperty("negative", true);
    error_->hide();
    layout->addWidget(error_);

    // Match the columns.
    columnsStep_ = new QWidget;
    columnsStep_->setObjectName(QStringLiteral("importColumnsStep"));
    auto *columns = new QVBoxLayout(columnsStep_);
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(8);
    columns->addWidget(makeText(QStringLiteral("Pick the column for the date, the name and the "
                                               "amount."),
                                12, false, true));
    date_ = addPicker(columns, QStringLiteral("Date"), QStringLiteral("importDateColumn"));
    name_ = addPicker(columns, QStringLiteral("Name"), QStringLiteral("importNameColumn"));
    amount_ = addPicker(columns, QStringLiteral("Amount"), QStringLiteral("importAmountColumn"));

    columns->addSpacing(4);
    columns->addWidget(makeText(QStringLiteral("Spending shows as"), 13, true));
    columns->addWidget(makeText(QStringLiteral("Is money you spent a minus (-4.50) or a plus "
                                               "(4.50) in this file?"),
                                11, false, true));
    auto *signs = new QHBoxLayout;
    signs->setSpacing(10);
    spendingNegative_ = makeChoice(QStringLiteral("Negative amounts"),
                                   QStringLiteral("importSpendingNegative"));
    spendingPositive_ = makeChoice(QStringLiteral("Positive amounts"),
                                   QStringLiteral("importSpendingPositive"));
    signs->addWidget(spendingNegative_, 1);
    signs->addWidget(spendingPositive_, 1);
    columns->addLayout(signs);
    hasHeader_ = makeChoice(QStringLiteral("First row is a header"),
                            QStringLiteral("importHasHeader"));
    columns->addWidget(hasHeader_);

    columns->addSpacing(4);
    columns->addWidget(makeText(QStringLiteral("Separate money out and money in columns?"), 13,
                                true));
    columns->addWidget(makeText(QStringLiteral("Pick them here instead of Amount."), 11, false,
                                true));
    debit_ = addPicker(columns, QStringLiteral("Money out"), QStringLiteral("importDebitColumn"));
    credit_ = addPicker(columns, QStringLiteral("Money in"), QStringLiteral("importCreditColumn"));
    continue_ = makeButton(QStringLiteral("Continue"), QStringLiteral("importColumnsContinue"));
    continue_->setProperty("primary", true);
    columns->addSpacing(4);
    columns->addWidget(continue_);
    layout->addWidget(columnsStep_);

    // The list of new expenses.
    listStep_ = new QWidget;
    listStep_->setObjectName(QStringLiteral("importListStep"));
    auto *list = new QVBoxLayout(listStep_);
    list->setContentsMargins(0, 0, 0, 0);
    list->setSpacing(12);
    summary_ = makeText(QString(), 13);
    summary_->setObjectName(QStringLiteral("importSheetSummary"));
    list->addWidget(summary_);
    badNotes_ = makeText(QString(), 11, false, true);
    badNotes_->setObjectName(QStringLiteral("importSheetBadNotes"));
    list->addWidget(badNotes_);
    empty_ = makeText(QStringLiteral("There is nothing new to add from this file."), 12, false, true);
    empty_->setObjectName(QStringLiteral("importSheetEmpty"));
    list->addWidget(empty_);

    auto *rowsContent = new QWidget;
    rows_ = new QVBoxLayout(rowsContent);
    rows_->setContentsMargins(0, 0, 0, 0);
    rows_->setSpacing(0);
    rowsScroll_ = new QScrollArea;
    rowsScroll_->setObjectName(QStringLiteral("importRows"));
    rowsScroll_->setFrameShape(QFrame::NoFrame);
    rowsScroll_->setWidgetResizable(true);
    rowsScroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    rowsScroll_->viewport()->setAutoFillBackground(false);
    rowsScroll_->setWidget(rowsContent);
    // setWidget turns the content's own fill on.
    rowsContent->setAutoFillBackground(false);
    list->addWidget(rowsScroll_);

    confirm_ = makeButton(QStringLiteral("Import 0 expenses"), QStringLiteral("importConfirm"));
    confirm_->setProperty("primary", true);
    list->addWidget(confirm_);
    layout->addWidget(listStep_);

    connect(spendingNegative_, &QPushButton::clicked, this, [this] {
        spendingNegative_->setChecked(true);
        spendingPositive_->setChecked(false);
    });
    connect(spendingPositive_, &QPushButton::clicked, this, [this] {
        spendingPositive_->setChecked(true);
        spendingNegative_->setChecked(false);
    });
    connect(hasHeader_, &QPushButton::toggled, this, [this] { relabelColumns(); });
    connect(continue_, &QPushButton::clicked, this, [this] {
        if (onColumnsChosen) onColumnsChosen(chosenColumns());
    });
    connect(confirm_, &QPushButton::clicked, this, [this] {
        if (onImport) onImport(editedPreview());
    });

    columnsStep_->hide();
    listStep_->hide();
    setDark(false);
}

ImportSheet::Picker ImportSheet::addPicker(QVBoxLayout *layout, const QString &label,
                                           const QString &name) {
    layout->addWidget(makeText(label, 12, true));
    auto *box = new QComboBox;
    box->setObjectName(name);
    box->setAccessibleName(label + QStringLiteral(" column"));
    box->setMinimumHeight(kTouchHeight);
    // A long heading is cut inside the picker instead of widening the sheet.
    box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    box->setMinimumContentsLength(12);
    layout->addWidget(box);
    auto *sample = makeText(QString(), 11, false, true);
    layout->addWidget(sample);
    const Picker picker{box, sample};
    connect(box, &QComboBox::currentIndexChanged, this, [this, picker] {
        showSample(picker);
        updateContinue();
    });
    return picker;
}

void ImportSheet::showPreview(const ImportPreview &preview) {
    error_->setText(preview.error);
    error_->setVisible(!preview.error.isEmpty());
    // A file problem leaves the step as it is, so the student can pick other columns.
    if (!preview.error.isEmpty()) return;

    preview_ = preview;
    columnsStep_->setVisible(preview.needsColumns);
    listStep_->setVisible(!preview.needsColumns);
    if (preview.needsColumns) {
        title_->setText(QStringLiteral("Match the columns"));
        fillColumns();
    } else {
        title_->setText(QStringLiteral("Import expenses"));
        fillList();
    }
}

ImportPreview ImportSheet::editedPreview() const { return preview_; }

CsvColumns ImportSheet::chosenColumns() const {
    CsvColumns columns;
    columns.hasHeader = hasHeader_->isChecked();
    columns.date = columnOf(date_.box);
    columns.name = columnOf(name_.box);
    columns.amount = columnOf(amount_.box);
    columns.debit = columnOf(debit_.box);
    columns.credit = columnOf(credit_.box);
    columns.spendingNegative = spendingNegative_->isChecked();
    return columns;
}

void ImportSheet::chooseCategory(int line, const QString &category) {
    for (ImportPreviewRow &row : preview_.rows) {
        if (row.line != line) continue;
        row.category = category;
        row.fileCategory.reset();  // the student's pick replaces the file's category
        for (QPushButton *pill : findChildren<QPushButton *>(QStringLiteral("importCategoryPill")))
            if (pill->property("line").toInt() == line)
                pill->setText(buttonText(category) + QStringLiteral("  ▾"));
        return;
    }
}

void ImportSheet::setDark(bool dark) {
    dark_ = dark;
    // The app stylesheet's text colors, set here too so the sheet reads the same on its own.
    // A widget's own stylesheet wins over the window's.
    const QString text = Theme::textColor(dark).name();
    const QString muted = Theme::mutedColor(dark).name();
    const QString negative = Theme::negativeColor(dark).name();
    // Qt repolishes for a new stylesheet only once the widget is polished.
    ensurePolished();
    setStyleSheet(QStringLiteral(R"(
        QLabel { color: %1; }
        QLabel[muted="true"] { color: %2; }
        QLabel[negative="true"] { color: %3; }
    )").arg(text, muted, negative));
    update();
}

void ImportSheet::paintEvent(QPaintEvent *) {
    QPainter(this).fillRect(rect(), Theme::cardColor(dark_));
}

QString ImportSheet::columnTitle(int column) const {
    return hasHeader_->isChecked() ? preview_.columnTitles.value(column)
                                   : QStringLiteral("Column %1").arg(column + 1);
}

void ImportSheet::fillColumns() {
    const CsvColumns &guess = preview_.columns;
    {
        const QSignalBlocker blocker(hasHeader_);
        hasHeader_->setChecked(guess.hasHeader);
    }
    spendingNegative_->setChecked(guess.spendingNegative);
    spendingPositive_->setChecked(!guess.spendingNegative);
    const int guesses[] = {guess.date, guess.name, guess.amount, guess.debit, guess.credit};
    const Picker pickers[] = {date_, name_, amount_, debit_, credit_};
    for (int i = 0; i < 5; ++i) {
        QComboBox *box = pickers[i].box;
        const QSignalBlocker blocker(box);
        box->clear();
        box->addItem(QStringLiteral("None"), -1);
        for (int column = 0; column < preview_.columnTitles.size(); ++column)
            box->addItem(columnTitle(column), column);
        choose(box, guesses[i]);
        showSample(pickers[i]);
    }
    updateContinue();
}

// Without a date, and an amount or a Money out column, there is nothing to read.
void ImportSheet::updateContinue() {
    continue_->setEnabled(columnOf(date_.box) >= 0 &&
                          (columnOf(amount_.box) >= 0 || columnOf(debit_.box) >= 0));
}

// With the header turned off the first row is data, so the pickers say "Column 1".
void ImportSheet::relabelColumns() {
    for (const Picker &picker : {date_, name_, amount_, debit_, credit_})
        for (int index = 1; index < picker.box->count(); ++index)
            picker.box->setItemText(index, columnTitle(picker.box->itemData(index).toInt()));
}

void ImportSheet::showSample(const Picker &picker) {
    const int column = columnOf(picker.box);
    const QStringList values = preview_.samples.value(column);
    picker.sample->setText(values.isEmpty() ? QString()
                                            : QStringLiteral("e.g. ") + values.join(QStringLiteral(", ")));
    picker.sample->setVisible(!values.isEmpty());
}

void ImportSheet::fillList() {
    QStringList lines;
    QString found = QStringLiteral("Found %1 in %2")
                        .arg(countText(preview_.rowsFound, "row", "rows"), shortFileName(preview_.fileName));
    if (!preview_.formatName.isEmpty()) found += QStringLiteral(" (%1)").arg(preview_.formatName);
    lines << found;
    lines << countText(int(preview_.rows.size()), "new expense", "new expenses");
    if (preview_.duplicates > 0)
        lines << QStringLiteral("%1 already in Expenses, skipped").arg(preview_.duplicates);
    if (preview_.notSpending > 0)
        lines << QStringLiteral("%1, skipped — only spending is imported")
                     .arg(preview_.notSpending == 1 ? QStringLiteral("1 payment, refund or income")
                                                    : QStringLiteral("%1 payments, refunds or income")
                                                          .arg(preview_.notSpending));
    if (preview_.badRows > 0)
        lines << (preview_.badRows == 1 ? QStringLiteral("1 row couldn't be read")
                                        : QStringLiteral("%1 rows couldn't be read").arg(preview_.badRows));
    summary_->setText(lines.join(QLatin1Char('\n')));
    badNotes_->setText(preview_.badNotes.join(QLatin1Char('\n')));
    badNotes_->setVisible(!preview_.badNotes.isEmpty());

    // Deleted at once, so a new preview never shows beside the rows of the old one.
    while (QLayoutItem *item = rows_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (const ImportPreviewRow &row : preview_.rows) {
        auto *widget = new QWidget;
        widget->setObjectName(QStringLiteral("importSheetRow"));
        widget->setProperty("line", row.line);
        widget->setProperty("recentExpenseRow", true);
        auto *line = new QHBoxLayout(widget);
        line->setContentsMargins(0, 8, 0, 8);
        line->setSpacing(10);
        auto *text = new QVBoxLayout;
        text->setSpacing(2);
        // A row from the app's own export has no name, so its category is the title. The pill
        // shows that same category until the student picks another.
        const QString fileCategory = row.fileCategory.value_or(row.category);
        const QString shownCategory = fileCategory.isEmpty() ? QStringLiteral("Uncategorized") : fileCategory;
        const QString title = !row.name.isEmpty() ? row.name : shownCategory;
        auto *name = new ElidedLabel(title);
        name->setToolTip(title);
        text->addWidget(name);
        auto *detail = new ElidedLabel(row.dateText + QStringLiteral(" · ") + row.amount);
        QFont small = detail->font();
        small.setPointSize(11);
        detail->setFont(small);
        detail->setProperty("muted", true);
        text->addWidget(detail);
        line->addLayout(text, 1);
        auto *pill = makeButton(buttonText(shownCategory) + QStringLiteral("  ▾"),
                                QStringLiteral("importCategoryPill"));
        pill->setProperty("choicePill", true);
        pill->setProperty("line", row.line);
        pill->setAccessibleName(QStringLiteral("Category for %1").arg(title));
        connect(pill, &QPushButton::clicked, this,
                [this, pill, number = row.line] { openCategoryMenu(pill, number); });
        line->addWidget(pill);
        rows_->addWidget(widget);
    }
    rows_->addStretch(1);

    const int count = int(preview_.rows.size());
    // The list asks for a few rows of height, so the sheet does not squeeze it to one.
    constexpr int kRowsShown = 4;
    rowsScroll_->setMinimumHeight(
        count > 0 ? qMin(count, kRowsShown) * rows_->itemAt(0)->widget()->sizeHint().height() : 0);
    rowsScroll_->setVisible(count > 0);
    // PlaidImport::formatName; the view does not include Model headers.
    const bool fromBank = preview_.formatName == QLatin1String("Plaid sandbox");
    empty_->setText(fromBank ? QStringLiteral("There is nothing new to add from your bank.")
                             : QStringLiteral("There is nothing new to add from this file."));
    empty_->setVisible(count == 0);
    confirm_->setText(QStringLiteral("Import %1").arg(countText(count, "expense", "expenses")));
    confirm_->setEnabled(count > 0);
}

void ImportSheet::openCategoryMenu(QPushButton *pill, int line) {
    QString current;
    for (const ImportPreviewRow &row : preview_.rows)
        if (row.line == line) current = row.category;
    auto *menu = new QMenu(pill);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    for (const QString &category : preview_.categories) {
        QAction *action = menu->addAction(buttonText(category));
        action->setCheckable(true);
        action->setChecked(category == current);
        connect(action, &QAction::triggered, this,
                [this, line, category] { chooseCategory(line, category); });
    }
    menu->popup(pill->mapToGlobal(QPoint(0, pill->height())));
}
