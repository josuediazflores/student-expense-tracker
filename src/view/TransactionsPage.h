#pragma once

// The Transactions tab: every expense by month, with search and a filter sheet. Tapping one
// opens its detail page; the header opens the Rules page and the CSV import.

#include "PlaidClient.h"
#include "Theme.h"

#include <optional>

class BudgetPageStack;
class ExpenseSheet;
class ImportSheet;
class RulesPage;
class QToolBar;
class TransactionDetailPage;

// A borderless scroll area that shows the page or card behind it. Content wraps to the
// width, so a 390 px window never scrolls sideways.
inline QScrollArea *makeClearScroll(QWidget *content) {
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setAutoFillBackground(false);
    scroll->setWidget(content);
    // setWidget turns the content's own fill on.
    content->setAutoFillBackground(false);
    return scroll;
}

// A status line under a page's heading, hidden until there is something to say.
inline QLabel *makeFeedbackLabel(const QString &name) {
    auto *label = makeLabel(QString(), 12);
    label->setObjectName(name);
    label->setAccessibleDescription(QStringLiteral("Status"));
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->hide();
    return label;
}

// A sheet's form: the card color, the expense form's padding, and a title with Cancel.
struct SheetForm {
    QVBoxLayout *layout;  // add the fields here
    QLabel *title;
    QPushButton *cancel;
};

inline SheetForm makeSheetForm(QWidget *form, const QString &name, const QString &title) {
    form->setObjectName(name);
    form->setProperty("pageCard", true);
    auto *layout = new QVBoxLayout(form);
    layout->setContentsMargins(18, 14, 18, 18);
    layout->setSpacing(12);
    auto *heading = new QHBoxLayout;
    auto *titleLabel = makeLabel(title, 20, true);
    titleLabel->setObjectName(name + QStringLiteral("Title"));
    titleLabel->setTextFormat(Qt::PlainText);
    titleLabel->setWordWrap(true);
    heading->addWidget(titleLabel, 1);
    auto *cancel = makeButton(QStringLiteral("Cancel"));
    cancel->setObjectName(name + QStringLiteral("Cancel"));
    cancel->setProperty("pageBack", true);
    cancel->setFlat(true);
    heading->addWidget(cancel, 0, Qt::AlignTop);
    layout->addLayout(heading);
    return {layout, titleLabel, cancel};
}

// After a sheet's save worked the sheet closes, so its message moves to the page below.
inline void moveMessage(QLabel *from, QLabel *to) {
    setInlineMessage(to, from->text(), from->property("error").toBool());
    setInlineMessage(from, {}, false);
}

// The picker icon of a category, for the glyph beside a transaction.
inline QIcon categoryIcon(const QComboBox *picker, const QString &category) {
    return picker->itemIcon(picker->findText(category));
}

class TransactionsPage : public QWidget {
public:
    // The detail and Rules pages go on pages and return to mainPage; sheets cover sheetHost
    // below its header, like the expense sheet.
    TransactionsPage(BudgetController &controller, BudgetPageStack *pages, QWidget *mainPage,
                     BudgetView *sheetHost);

    // The screen changed: asks the controller again with the current search and filters,
    // and refreshes the Rules page and the detail page too.
    void refresh();
    // Shows the list with this filter, its query in the search box.
    void openWith(const TransactionFilter &filter);
    // True when this page, its detail or Rules page, or one of their sheets is showing and
    // took the message.
    bool showMessage(const QString &text, bool isError);
    // Drops the list's last message: it described an action, not what the list shows now.
    void clearMessage();
    // Reads a bank's CSV file and opens the import sheet over the list: Match the columns
    // when the layout is unknown, else the new expenses. The Import button calls it after the
    // file picker.
    void importFile(const QString &path);
    // Every sheet the page and its detail and Rules pages can open, for the window to dock
    // when it is resized.
    QList<ExpenseSheet *> sheets() const;

private:
    // Only the list, for a changed search or filter.
    void refreshList();
    void refreshFilterChips();
    QWidget *makeFilterForm();
    void openFilterSheet();
    void fillFilterForm();
    TransactionFilter filterFromForm() const;
    void applyFilterForm();
    void clearFilters(bool clearSearch);
    ImportSheet *makeImportForm();
    // The Import button: a CSV file, the Plaid sandbox bank, or forgetting the bank or keys.
    void chooseImport();
    void chooseImportFile();
    // Asks for keys when none are known, then fetches what is new from the bank.
    void importFromBank();
    void showBankImport(const PlaidFetch &fetched);
    // The import sheet over the list, or the preview's whole-file error on the page.
    void openImportSheet(const ImportPreview &preview);
    // The one summary after an import, with Undo import while the import can still be undone.
    void showImportSummary(const ImportResult &result);
    QWidget *makeMonthCard(const TransactionMonth &month);
    QWidget *makeRow(const TransactionRow &row);

    BudgetController &controller_;
    TransactionFilter filter_;
    TransactionsScreen screen_;
    QComboBox *icons_;  // never shown: the picker the glyph icons come from
    QLineEdit *search_;
    QPushButton *filtersButton_;
    QPushButton *rulesButton_;
    QPushButton *importButton_;
    QToolBar *filterChips_;
    QLabel *feedback_;
    QLabel *error_;
    QVBoxLayout *months_;
    QWidget *empty_;
    QLabel *emptyTitle_;
    QLabel *emptyHint_;
    QPushButton *emptyClear_;
    TransactionDetailPage *detail_;
    RulesPage *rules_;

    ExpenseSheet *filterSheet_;
    QLayout *categoryGrid_;
    QList<QCheckBox *> categoryChecks_;
    QWidget *tagsSection_;
    QLayout *tagGrid_;
    QList<QCheckBox *> tagChecks_;
    QCheckBox *fromEnabled_;
    QDateEdit *from_;
    QCheckBox *toEnabled_;
    QDateEdit *to_;
    QLineEdit *minAmount_;
    QLineEdit *maxAmount_;
    QLabel *filterError_;
    QPushButton *applyFilters_;

    ExpenseSheet *importSheet_;
    ImportSheet *importForm_;

    QSettings plaidSettings_ = navigationSettings();
    NetworkPlaidTransport plaidTransport_;
    PlaidClient plaidClient_{plaidTransport_, plaidSettings_};
    // The bank's cursor after the shown preview, saved once its rows are imported.
    QString bankCursor_;
    // The saved cursor from before the last kept bank import, so Undo import can put it back.
    // Empty after any later import.
    std::optional<QString> cursorBeforeBankImport_;
};
