// End-to-end tests: the real main window, built the way main.cpp builds it, driven only through
// what a student sees (visible text, accessible names, tooltips and placeholders). Each slot
// runs one main user flow on a fresh database and checks a visible result, so it fails if that
// feature breaks. Blocking dialogs (AskSheet, the Import file dialog) are answered by a timer
// armed before the click; the timer gives up after a few seconds so a missing dialog fails
// the test instead of hanging it.
#include "BudgetController.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "BudgetView.h"
#include "RoundedPopups.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QtTest>

#include <functional>
#include <memory>

namespace {

constexpr int kWaitMs = 5000;

QString fixturePath(const QString &name) {
    return QFileInfo(QString::fromUtf8(__FILE__)).dir().filePath(QStringLiteral("fixtures/") + name);
}

// Every widget in every window, once.
QList<QWidget *> allWidgets(QWidget *scope) {
    QList<QWidget *> out;
    QSet<QWidget *> seen;
    const QList<QWidget *> roots = scope ? QList<QWidget *>{scope} : QApplication::topLevelWidgets();
    for (QWidget *root : roots) {
        if (!seen.contains(root)) {
            seen.insert(root);
            out << root;
        }
        for (QWidget *w : root->findChildren<QWidget *>()) {
            if (seen.contains(w)) continue;
            seen.insert(w);
            out << w;
        }
    }
    return out;
}

template <class T> QList<T *> visibleWidgets(const std::function<bool(T *)> &pred, QWidget *scope = nullptr) {
    QList<T *> out;
    for (QWidget *w : allWidgets(scope)) {
        auto *t = qobject_cast<T *>(w);
        if (t && t->isVisible() && (!pred || pred(t))) out << t;
    }
    return out;
}

template <class T> T *findVisible(const std::function<bool(T *)> &pred, QWidget *scope = nullptr) {
    const QList<T *> found = visibleWidgets<T>(pred, scope);
    return found.isEmpty() ? nullptr : found.constFirst();
}

// Polls until a visible widget matches, or returns null after the timeout.
template <class T>
T *waitFor(const std::function<bool(T *)> &pred, QWidget *scope = nullptr, int timeoutMs = kWaitMs) {
    QElapsedTimer clock;
    clock.start();
    while (true) {
        if (T *t = findVisible<T>(pred, scope)) return t;
        if (clock.elapsed() > timeoutMs) return nullptr;
        QTest::qWait(20);
    }
}

// A button by what the student reads or hears: its text, accessible name or tooltip.
QAbstractButton *waitButton(const QString &label, QWidget *scope = nullptr, int timeoutMs = kWaitMs) {
    return waitFor<QAbstractButton>(
        [&](QAbstractButton *b) {
            return b->text() == label || b->accessibleName() == label || b->toolTip() == label;
        },
        scope, timeoutMs);
}

// An in-window sheet or page by its accessible name (not the button that opens it).
QWidget *waitSheet(const QString &title) {
    return waitFor<QWidget>([&](QWidget *w) {
        return w->accessibleName() == title && !qobject_cast<QAbstractButton *>(w);
    });
}

template <class T> T *waitField(const QString &accessibleName, QWidget *scope = nullptr) {
    return waitFor<T>([&](T *w) { return w->accessibleName() == accessibleName; }, scope);
}

QLabel *waitLabel(const std::function<bool(const QString &)> &matches, QWidget *scope = nullptr) {
    return waitFor<QLabel>([&](QLabel *l) { return matches(l->text()); }, scope);
}

bool labelVisible(const QString &text) {
    return findVisible<QLabel>([&](QLabel *l) { return l->text() == text; }) != nullptr;
}

// Clicks like a student: waits until the widget can take input, then clicks its center.
bool click(QWidget *w) {
    if (!w) return false;
    QElapsedTimer clock;
    clock.start();
    while (!(w->isVisible() && w->isEnabled())) {
        if (clock.elapsed() > kWaitMs) return false;
        QTest::qWait(20);
    }
    QTest::mouseClick(w, Qt::LeftButton, Qt::NoModifier, w->rect().center());
    return true;
}

// Clicks into the field, clears it with the keyboard and types the text.
bool typeInto(QLineEdit *edit, const QString &text) {
    if (!click(edit)) return false;
    QTest::keyClick(edit, Qt::Key_End);
    for (int i = edit->text().size(); i > 0; --i) QTest::keyClick(edit, Qt::Key_Backspace);
    QTest::keyClicks(edit, text);
    return edit->text() == text;
}

// Types the item's name on the closed combo box, as a keyboard user picks it.
bool chooseInCombo(QComboBox *combo, const QString &text) {
    if (!combo || combo->findText(text) < 0) return false;
    QElapsedTimer clock;
    clock.start();
    while (!combo->isEnabled()) {
        if (clock.elapsed() > kWaitMs) return false;
        QTest::qWait(20);
    }
    QTest::keyClicks(combo, text);
    return combo->currentText() == text;
}

QList<QAbstractButton *> transactionRows() {
    return visibleWidgets<QAbstractButton>(
        [](QAbstractButton *b) { return b->objectName() == QLatin1String("transactionRow"); });
}

// The amount shown beside a row name in a grid of amounts, e.g. "Budgeted  $250.00".
QString valueBeside(const QString &rowName) {
    for (QLabel *label : visibleWidgets<QLabel>([&](QLabel *l) { return l->text() == rowName; })) {
        for (QWidget *parent = label->parentWidget(); parent; parent = parent->parentWidget()) {
            for (QGridLayout *grid : parent->findChildren<QGridLayout *>()) {
                const int index = grid->indexOf(label);
                if (index < 0) continue;
                int row, column, rowSpan, columnSpan;
                grid->getItemPosition(index, &row, &column, &rowSpan, &columnSpan);
                for (int c = grid->columnCount() - 1; c > column; --c) {
                    QLayoutItem *item = grid->itemAtPosition(row, c);
                    if (auto *value = item ? qobject_cast<QLabel *>(item->widget()) : nullptr)
                        if (value->isVisible()) return value->text();
                }
            }
            if (parent->layout()) break;
        }
    }
    return {};
}

// Answers a blocking AskSheet: polls the windows for it, runs `before` while it is up, then
// clicks the choice. Gives up after kWaitMs, closing any sheet it found, so the test fails.
struct AskAnswer {
    bool answered = false;
    bool gaveUp = false;
    QString message;
};

std::shared_ptr<AskAnswer> answerAskSheet(const QString &title, const QString &choice,
                                          std::function<void()> before = {}) {
    auto state = std::make_shared<AskAnswer>();
    auto *timer = new QTimer;
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    QObject::connect(timer, &QTimer::timeout, [=] {
        QList<QDialog *> sheets;
        for (QWidget *top : QApplication::topLevelWidgets()) {
            auto *dialog = qobject_cast<QDialog *>(top);
            if (dialog && dialog->isVisible() && dialog->objectName() == QLatin1String("askSheet"))
                sheets << dialog;
        }
        for (QDialog *sheet : sheets) {
            if (!title.isEmpty() && sheet->accessibleName() != title) continue;
            QPushButton *button = nullptr;
            for (QPushButton *b : sheet->findChildren<QPushButton *>())
                if (b->isVisible() && b->isEnabled() && b->text() == choice) button = b;
            if (!button) continue;
            timer->stop();
            timer->deleteLater();
            if (auto *message = sheet->findChild<QLabel *>(QStringLiteral("askSheetMessage")))
                state->message = message->text();
            if (before) before();
            state->answered = true;
            QTest::mouseClick(button, Qt::LeftButton, Qt::NoModifier, button->rect().center());
            return;
        }
        if (clock->elapsed() > kWaitMs) {
            timer->stop();
            timer->deleteLater();
            state->gaveUp = true;
            for (QDialog *sheet : sheets) sheet->reject();
        }
    });
    timer->start(50);
    return state;
}

// Answers the Import file dialog by entering a path, then pressing Open. If a "From a CSV file"
// choice shows first, it clicks that (from its own single-shot, so a dialog it opens does not
// block this poll). The path goes into the File name box in one step, like pasting it. Typing it
// key by key is unsafe on a loaded machine: every typed prefix that is a real folder ("/", "/home",
// ...) also gets selected in the dialog's list, so the dialog ends up with a selection of
// "/", "/home", ..., "chase_three.csv", and Open takes the first entry, a folder, and just
// navigates into "/" instead of accepting the file. On every tick after entering the path: if a
// completion popup is open, press Escape in it (the dialog stays open); otherwise click Open, or
// press Return in the File name box while Open is still disabled. It counts as answered only
// once the dialog has closed; after kWaitMs it rejects every open dialog so the click that
// opened it returns and the slot fails.
struct FileAnswer {
    bool answered = false;
    bool gaveUp = false;
    bool choseCsvSource = false;
};

std::shared_ptr<FileAnswer> answerFileDialog(const QString &path) {
    auto state = std::make_shared<FileAnswer>();
    auto *timer = new QTimer;
    auto clock = std::make_shared<QElapsedTimer>();
    auto typed = std::make_shared<bool>(false);
    clock->start();
    QObject::connect(timer, &QTimer::timeout, [=] {
        // Once the path was typed, keep nudging the dialog until it closes.
        if (*typed) {
            QFileDialog *dialog = nullptr;
            for (QWidget *top : QApplication::topLevelWidgets())
                if (auto *d = qobject_cast<QFileDialog *>(top); d && d->isVisible())
                    dialog = d;
            if (!dialog) {
                timer->stop();
                timer->deleteLater();
                state->answered = true;
                return;
            }
            if (QWidget *popup = QApplication::activePopupWidget()) {
                QTest::keyClick(popup, Qt::Key_Escape);
            } else {
                QPushButton *open = nullptr;
                for (QPushButton *b : dialog->findChildren<QPushButton *>())
                    if (b->isVisible() && QString(b->text()).remove(QLatin1Char('&')) == QLatin1String("Open"))
                        open = b;
                auto *edit = dialog->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
                if (open && open->isEnabled())
                    QTest::mouseClick(open, Qt::LeftButton, Qt::NoModifier, open->rect().center());
                else if (edit)
                    QTest::keyClick(edit, Qt::Key_Return);
            }
            // Fall through to the give-up check below if the dialog stays open.
        }
        for (QWidget *top : QApplication::topLevelWidgets()) {
            auto *dialog = qobject_cast<QFileDialog *>(top);
            if (*typed || !dialog || !dialog->isVisible() ||
                dialog->windowTitle() != QLatin1String("Import CSV"))
                continue;
            // Put the full path into the File name box in one step (not key by key, see above);
            // later ticks press Open.
            auto *edit = dialog->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
            QPushButton *open = nullptr;
            for (QPushButton *b : dialog->findChildren<QPushButton *>())
                if (b->isVisible() && QString(b->text()).remove(QLatin1Char('&')) == QLatin1String("Open"))
                    open = b;
            if (!edit || !open) break;
            *typed = true;
            edit->clear();
            edit->setText(path);
            return;
        }
        if (!state->choseCsvSource) {
            if (QAbstractButton *source = findVisible<QAbstractButton>(
                    [](QAbstractButton *b) { return b->text() == QLatin1String("From a CSV file"); })) {
                state->choseCsvSource = true;
                QPointer<QAbstractButton> target(source);
                QTimer::singleShot(0, [target] {
                    if (target) QTest::mouseClick(target, Qt::LeftButton, Qt::NoModifier, target->rect().center());
                });
                return;
            }
        }
        if (clock->elapsed() > kWaitMs) {
            timer->stop();
            timer->deleteLater();
            state->gaveUp = true;
            // Close anything modal so the click that opened it returns and the slot fails.
            for (QWidget *top : QApplication::topLevelWidgets())
                if (auto *dialog = qobject_cast<QDialog *>(top); dialog && dialog->isVisible())
                    dialog->reject();
        }
    });
    timer->start(50);
    return state;
}

}  // namespace

class E2ETest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void firstRun();
    void logExpense();
    void editAndDeleteExpense();
    void importCsvAndUndo();
    void relaunchKeepsData();
    void rulesSearch();
    void deleteAllData();

private:
    void launch(const QString &path);
    void quit();
    void clickTab(const QString &name);
    void addBudget(const QString &category, const QString &amount, const QString &monthlyMoney);
    void logExpenseThroughUi(const QString &name, const QString &amount, const QString &category);
    void addSubscription(const QString &name, const QString &amount, const QString &day);
    void openSettingsAndDeleteData();

    QTemporaryDir settingsDir_;
    std::unique_ptr<QTemporaryDir> dataDir_;
    QString dbPath_;
    std::unique_ptr<BudgetStore> store_;
    std::unique_ptr<BudgetModel> model_;
    std::unique_ptr<BudgetController> controller_;
    std::unique_ptr<BudgetView> view_;
};

void E2ETest::initTestCase() {
    QVERIFY(settingsDir_.isValid());
    QCoreApplication::setApplicationName(QStringLiteral("SCU Student Budget e2e tests"));
    QCoreApplication::setOrganizationName(QStringLiteral("SCU e2e tests"));
    QStandardPaths::setTestModeEnabled(true);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir_.path());
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("SCU"),
                       QStringLiteral("Student Budget"));
    settings.setValue(QStringLiteral("navigation/animateTabChanges"), false);
    settings.sync();
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    RoundedPopups::install(*qobject_cast<QApplication *>(QCoreApplication::instance()));
}

void E2ETest::init() {
    dataDir_ = std::make_unique<QTemporaryDir>();
    QVERIFY(dataDir_->isValid());
    dbPath_ = dataDir_->filePath(QStringLiteral("budget.sqlite"));
    launch(dbPath_);
}

void E2ETest::cleanup() {
    quit();
    dataDir_.reset();
}

// The same object graph as main.cpp, minus the system alert notifier.
void E2ETest::launch(const QString &path) {
    store_ = std::make_unique<BudgetStore>(path);
    model_ = std::make_unique<BudgetModel>();
    controller_ = std::make_unique<BudgetController>(*model_);
    view_ = std::make_unique<BudgetView>(*controller_);
    controller_->setStore(store_.get());
    controller_->setDisplay(view_.get());
    controller_->loadSaved();
    view_->show();
    QVERIFY(QTest::qWaitForWindowExposed(view_.get()));
}

// Destroyed in reverse order, as main() does on exit; the store releases the file.
void E2ETest::quit() {
    view_.reset();
    controller_.reset();
    model_.reset();
    store_.reset();
    QTest::qWait(20);
}

void E2ETest::clickTab(const QString &name) {
    QTabBar *bar = waitFor<QTabBar>([&](QTabBar *b) {
        for (int i = 0; i < b->count(); ++i)
            if (b->tabText(i) == name) return true;
        return false;
    });
    QVERIFY2(bar, qPrintable(QStringLiteral("no visible tab named ") + name));
    int index = -1;
    for (int i = 0; i < bar->count(); ++i)
        if (bar->tabText(i) == name) index = i;
    QTRY_VERIFY(bar->isEnabled());
    QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, bar->tabRect(index).center());
    QTRY_COMPARE(bar->currentIndex(), index);
}

// Home's "Add a budget" (or the Budgets tab's), the budget editor, then the month sheet that
// follows the first budget.
void E2ETest::addBudget(const QString &category, const QString &amount, const QString &monthlyMoney) {
    clickTab(QStringLiteral("Budgets"));
    if (QTest::currentTestFailed()) return;
    QVERIFY(click(waitButton(QStringLiteral("Add a budget"))));
    QWidget *editor = waitFor<QWidget>(
        [](QWidget *w) { return w->objectName() == QLatin1String("budgetEditor"); });
    QVERIFY2(editor, "the budget editor did not open");
    QVERIFY(chooseInCombo(waitField<QComboBox>(QStringLiteral("Category"), editor), category));
    QVERIFY(typeInto(waitField<QLineEdit>(QStringLiteral("Amount ($)"), editor), amount));
    QVERIFY(click(waitButton(QStringLiteral("Add budget"), editor)));

    if (monthlyMoney.isEmpty()) return;
    QVERIFY2(waitSheet(QStringLiteral("Set up your month")), "the Set up your month sheet did not open");
    QLineEdit *money = waitField<QLineEdit>(QStringLiteral("Monthly money ($)"));
    QVERIFY(typeInto(money, monthlyMoney));
    QVERIFY(click(waitButton(QStringLiteral("Save"))));
    QTRY_VERIFY(!money->isVisible());
}

void E2ETest::logExpenseThroughUi(const QString &name, const QString &amount, const QString &category) {
    QVERIFY(click(waitButton(QStringLiteral("Log expense"))));
    QWidget *sheet = waitSheet(QStringLiteral("Log an expense"));
    QVERIFY2(sheet, "the Log an expense sheet did not open");
    QVERIFY(typeInto(waitField<QLineEdit>(QStringLiteral("Name"), sheet), name));
    QVERIFY(typeInto(waitField<QLineEdit>(QStringLiteral("Amount ($)"), sheet), amount));
    QVERIFY(chooseInCombo(waitField<QComboBox>(QStringLiteral("Category"), sheet), category));
    QAbstractButton *save = waitButton(QStringLiteral("Save expense"), sheet);
    QVERIFY(click(save));
    QTRY_VERIFY(!save->isVisible());
}

void E2ETest::addSubscription(const QString &name, const QString &amount, const QString &day) {
    clickTab(QStringLiteral("Budgets"));
    if (QTest::currentTestFailed()) return;
    QVERIFY(click(waitButton(QStringLiteral("Add subscription"))));
    QLineEdit *nameField = waitFor<QLineEdit>([](QLineEdit *e) {
        return e->accessibleName() == QLatin1String("Name") && e->placeholderText() == QLatin1String("Netflix");
    });
    QVERIFY2(nameField, "the subscription sheet did not open");
    QVERIFY(typeInto(nameField, name));
    QVERIFY(typeInto(waitFor<QLineEdit>([](QLineEdit *e) {
                         return e->accessibleName() == QLatin1String("Amount ($)") &&
                                e->placeholderText() == QLatin1String("0.00");
                     }),
                     amount));
    QVERIFY(typeInto(waitField<QLineEdit>(QStringLiteral("Day of month")), day));
    QAbstractButton *save = waitButton(QStringLiteral("Save"));
    QVERIFY(click(save));
    QTRY_VERIFY(!nameField->isVisible());
}

void E2ETest::openSettingsAndDeleteData() {
    QVERIFY(click(waitFor<QToolButton>(
        [](QToolButton *b) { return b->accessibleName() == QLatin1String("Settings"); })));
    QDialog *settings = waitFor<QDialog>(
        [](QDialog *d) { return d->windowTitle() == QLatin1String("Settings"); });
    QVERIFY2(settings, "the Settings sheet did not open");
    QAbstractButton *remove = waitButton(QStringLiteral("Delete Data"), settings);
    QVERIFY(remove);
    auto answer = answerAskSheet(QStringLiteral("Delete all data?"), QStringLiteral("Delete Data"));
    QVERIFY(click(remove));
    QTRY_VERIFY_WITH_TIMEOUT(answer->answered || answer->gaveUp, kWaitMs + 2000);
    QVERIFY2(answer->answered, "the Delete all data? sheet never showed");
    QVERIFY(waitLabel([](const QString &t) { return t == QLatin1String("All budgets, expenses, income and bills deleted."); },
                      settings));
    QVERIFY(click(waitButton(QStringLiteral("Done"), settings)));
    QTRY_VERIFY(!settings->isVisible());
}

// Flow 1: an empty Home, then a Groceries budget and the month question it brings.
void E2ETest::firstRun() {
    clickTab(QStringLiteral("Home"));
    QVERIFY(waitLabel([](const QString &t) { return t == QLatin1String("No budgets yet."); }));

    QVERIFY(click(waitButton(QStringLiteral("Add a budget"))));
    QWidget *editor = waitFor<QWidget>(
        [](QWidget *w) { return w->objectName() == QLatin1String("budgetEditor"); });
    QVERIFY2(editor, "Home's Add a budget did not open the budget editor");
    QVERIFY(chooseInCombo(waitField<QComboBox>(QStringLiteral("Category"), editor), QStringLiteral("Groceries")));
    QVERIFY(typeInto(waitField<QLineEdit>(QStringLiteral("Amount ($)"), editor), QStringLiteral("250.00")));
    QVERIFY(click(waitButton(QStringLiteral("Add budget"), editor)));

    QVERIFY2(waitSheet(QStringLiteral("Set up your month")), "the Set up your month sheet did not open");
    QLineEdit *money = waitField<QLineEdit>(QStringLiteral("Monthly money ($)"));
    QVERIFY(typeInto(money, QStringLiteral("1200")));
    QVERIFY(click(waitButton(QStringLiteral("Save"))));
    QTRY_VERIFY(!money->isVisible());

    clickTab(QStringLiteral("Budgets"));
    QTRY_COMPARE(valueBeside(QStringLiteral("Budgeted")), QStringLiteral("$250.00"));
    QTRY_COMPARE(valueBeside(QStringLiteral("Monthly money")), QStringLiteral("$1,200.00"));
    QVERIFY(waitFor<QAbstractButton>([](QAbstractButton *b) {
        return b->accessibleName().startsWith(QLatin1String("Groceries, ")) &&
               b->accessibleName().contains(QLatin1String("$250.00"));
    }));

    clickTab(QStringLiteral("Home"));
    QTRY_VERIFY(!labelVisible(QStringLiteral("No budgets yet.")));
}

// Flow 2: "+" logs an expense; Home's top card and the Transactions list show it.
void E2ETest::logExpense() {
    addBudget(QStringLiteral("Groceries"), QStringLiteral("250.00"), QStringLiteral("1200"));
    if (QTest::currentTestFailed()) return;
    clickTab(QStringLiteral("Home"));
    QLabel *hero = waitFor<QLabel>(
        [](QLabel *l) { return l->objectName() == QLatin1String("homeHeroAmount"); });
    QVERIFY(hero);
    QTRY_VERIFY(!hero->text().isEmpty());
    const QString before = hero->text();

    logExpenseThroughUi(QStringLiteral("Pencils"), QStringLiteral("12.34"), QStringLiteral("Groceries"));
    if (QTest::currentTestFailed()) return;
    QTRY_VERIFY2(hero->text() != before, qPrintable(QStringLiteral("Home's top card still says ") + before));

    clickTab(QStringLiteral("Transactions"));
    QTRY_COMPARE(transactionRows().size(), 1);
    const QString row = transactionRows().constFirst()->accessibleName();
    QVERIFY2(row.startsWith(QLatin1String("Pencils, Groceries, ")), qPrintable(row));
    QVERIFY2(row.endsWith(QLatin1String("$12.34")), qPrintable(row));
}

// Flow 3: open a transaction, change its category and amount, then delete it.
void E2ETest::editAndDeleteExpense() {
    addBudget(QStringLiteral("Groceries"), QStringLiteral("250.00"), QStringLiteral("1200"));
    if (QTest::currentTestFailed()) return;
    logExpenseThroughUi(QStringLiteral("Pencils"), QStringLiteral("12.34"), QStringLiteral("Groceries"));
    if (QTest::currentTestFailed()) return;
    clickTab(QStringLiteral("Transactions"));
    QTRY_COMPARE(transactionRows().size(), 1);

    QVERIFY(click(transactionRows().constFirst()));
    QComboBox *category = waitField<QComboBox>(QStringLiteral("Category"));
    QVERIFY2(category, "the transaction detail page did not open");
    QCOMPARE(category->currentText(), QStringLiteral("Groceries"));
    QVERIFY(chooseInCombo(category, QStringLiteral("Transport")));
    // Changing a category may offer a rule for this name; keep it to this expense.
    if (QAbstractButton *justThis = waitButton(QStringLiteral("Just this one"), nullptr, 1500))
        QVERIFY(click(justThis));
    QTRY_VERIFY(!waitButton(QStringLiteral("Just this one"), nullptr, 0));

    QVERIFY(click(waitButton(QStringLiteral("Edit amount and date"))));
    QAbstractButton *saveChanges = waitButton(QStringLiteral("Save changes"));
    QVERIFY2(saveChanges, "the Edit amount and date sheet did not open");
    QVERIFY(typeInto(waitField<QLineEdit>(QStringLiteral("Amount ($)")), QStringLiteral("20.00")));
    QVERIFY(click(saveChanges));
    QTRY_VERIFY(!saveChanges->isVisible());

    QTRY_COMPARE(transactionRows().size(), 1);
    const QString row = transactionRows().constFirst()->accessibleName();
    QVERIFY2(row.startsWith(QLatin1String("Pencils, Transport, ")), qPrintable(row));
    QVERIFY2(row.endsWith(QLatin1String("$20.00")), qPrintable(row));

    QVERIFY(click(transactionRows().constFirst()));
    QAbstractButton *remove = waitFor<QAbstractButton>(
        [](QAbstractButton *b) { return b->text() == QLatin1String("Delete"); });
    QVERIFY2(remove, "the transaction detail page has no Delete button");
    auto answer = answerAskSheet(QStringLiteral("Confirm delete"), QStringLiteral("Delete"));
    QVERIFY(click(remove));
    QTRY_VERIFY_WITH_TIMEOUT(answer->answered || answer->gaveUp, kWaitMs + 2000);
    QVERIFY2(answer->answered, "the Confirm delete sheet never showed");

    QVERIFY(waitLabel([](const QString &t) { return t == QLatin1String("No transactions yet"); }));
    QCOMPARE(transactionRows().size(), 0);
}

// Flow 4: import three expenses from a Chase CSV, see them listed, then undo the import.
void E2ETest::importCsvAndUndo() {
    const QString csv = fixturePath(QStringLiteral("chase_three.csv"));
    QVERIFY2(QFileInfo::exists(csv), qPrintable(csv));
    clickTab(QStringLiteral("Transactions"));
    QVERIFY(waitLabel([](const QString &t) { return t == QLatin1String("No transactions yet"); }));

    auto file = answerFileDialog(csv);
    QVERIFY(click(waitButton(QStringLiteral("Import"))));
    QTRY_VERIFY_WITH_TIMEOUT(file->answered || file->gaveUp, kWaitMs + 2000);
    QVERIFY2(file->answered, "the Import CSV file dialog never showed or did not close on Open");

    QAbstractButton *confirm = waitButton(QStringLiteral("Import 3 expenses"));
    QVERIFY2(confirm, "the import preview did not offer Import 3 expenses");

    // While "Import done" is up, the list behind it already shows the imported rows.
    QStringList rowsWhileAsked;
    auto answer = answerAskSheet(QStringLiteral("Import done"), QStringLiteral("Undo import"), [&] {
        for (QAbstractButton *row : transactionRows()) rowsWhileAsked << row->accessibleName();
    });
    QVERIFY(click(confirm));
    QTRY_VERIFY_WITH_TIMEOUT(answer->answered || answer->gaveUp, kWaitMs + 2000);
    QVERIFY2(answer->answered, "the Import done sheet never showed");

    QVERIFY2(answer->message.startsWith(QLatin1String("Added 3 expenses")), qPrintable(answer->message));
    QCOMPARE(rowsWhileAsked.size(), 3);
    const QString joined = rowsWhileAsked.join(QLatin1Char('|'));
    QVERIFY2(joined.contains(QLatin1String("$12.50")), qPrintable(joined));
    QVERIFY2(joined.contains(QLatin1String("$8.25")), qPrintable(joined));
    QVERIFY2(joined.contains(QLatin1String("$30.00")), qPrintable(joined));

    QVERIFY(waitLabel([](const QString &t) { return t == QLatin1String("No transactions yet"); }));
    QTRY_COMPARE(transactionRows().size(), 0);
}

// Flow 5: budget, monthly money, an expense and a subscription survive quitting the app.
void E2ETest::relaunchKeepsData() {
    addBudget(QStringLiteral("Groceries"), QStringLiteral("250.00"), QStringLiteral("1200"));
    if (QTest::currentTestFailed()) return;
    logExpenseThroughUi(QStringLiteral("Pencils"), QStringLiteral("12.34"), QStringLiteral("Groceries"));
    if (QTest::currentTestFailed()) return;
    addSubscription(QStringLiteral("Gym"), QStringLiteral("15.00"), QStringLiteral("5"));
    if (QTest::currentTestFailed()) return;
    QVERIFY(waitFor<QAbstractButton>(
        [](QAbstractButton *b) { return b->accessibleName().startsWith(QLatin1String("Gym, $15.00")); }));

    quit();
    launch(dbPath_);
    if (QTest::currentTestFailed()) return;

    clickTab(QStringLiteral("Budgets"));
    QTRY_COMPARE(valueBeside(QStringLiteral("Budgeted")), QStringLiteral("$250.00"));
    QTRY_COMPARE(valueBeside(QStringLiteral("Monthly money")), QStringLiteral("$1,200.00"));
    QVERIFY2(waitFor<QAbstractButton>([](QAbstractButton *b) {
                 return b->accessibleName().startsWith(QLatin1String("Groceries, "));
             }),
             "the Groceries budget row is gone after relaunch");
    QVERIFY2(waitFor<QAbstractButton>([](QAbstractButton *b) {
                 return b->accessibleName().startsWith(QLatin1String("Gym, $15.00"));
             }),
             "the Gym subscription row is gone after relaunch");

    clickTab(QStringLiteral("Transactions"));
    QTRY_COMPARE(transactionRows().size(), 1);
    const QString row = transactionRows().constFirst()->accessibleName();
    QVERIFY2(row.startsWith(QLatin1String("Pencils, Groceries, ")) && row.endsWith(QLatin1String("$12.34")),
             qPrintable(row));
}

// Flow 6: the Rules page search narrows the built-in rules and says when nothing matches.
void E2ETest::rulesSearch() {
    clickTab(QStringLiteral("Transactions"));
    QVERIFY(click(waitButton(QStringLiteral("Rules"))));
    QLineEdit *search = waitFor<QLineEdit>(
        [](QLineEdit *e) { return e->placeholderText() == QLatin1String("Search rules"); });
    QVERIFY2(search, "the Rules page did not open");
    // Before searching, rules other than Netflix are listed too.
    QTRY_VERIFY(!visibleWidgets<QCheckBox>([](QCheckBox *c) {
                     return !c->text().contains(QLatin1String("Netflix"), Qt::CaseInsensitive) &&
                            c->text().contains(QChar(0x2192));
                 }).isEmpty());

    QVERIFY(typeInto(search, QStringLiteral("netflix")));
    QVERIFY(waitFor<QCheckBox>([](QCheckBox *c) { return c->text().startsWith(QLatin1String("Netflix")); }));
    QTRY_VERIFY(visibleWidgets<QCheckBox>([](QCheckBox *c) {
                    return c->text().contains(QChar(0x2192)) &&
                           !c->text().contains(QLatin1String("Netflix"), Qt::CaseInsensitive);
                }).isEmpty());

    QVERIFY(typeInto(search, QStringLiteral("zzzz")));
    QVERIFY(waitLabel([](const QString &t) { return t.startsWith(QLatin1String("No rules match")); }));
    QTRY_VERIFY(!findVisible<QCheckBox>([](QCheckBox *c) { return c->text().startsWith(QLatin1String("Netflix")); }));
}

// Flow 7: Settings > Delete Data empties the app, and it stays empty after a relaunch.
void E2ETest::deleteAllData() {
    addBudget(QStringLiteral("Groceries"), QStringLiteral("250.00"), QStringLiteral("1200"));
    if (QTest::currentTestFailed()) return;
    logExpenseThroughUi(QStringLiteral("Pencils"), QStringLiteral("12.34"), QStringLiteral("Groceries"));
    if (QTest::currentTestFailed()) return;
    clickTab(QStringLiteral("Transactions"));
    QTRY_COMPARE(transactionRows().size(), 1);
    clickTab(QStringLiteral("Home"));
    QTRY_VERIFY(!labelVisible(QStringLiteral("No budgets yet.")));

    openSettingsAndDeleteData();
    if (QTest::currentTestFailed()) return;

    clickTab(QStringLiteral("Home"));
    QVERIFY(waitLabel([](const QString &t) { return t == QLatin1String("No budgets yet."); }));
    clickTab(QStringLiteral("Transactions"));
    QVERIFY(waitLabel([](const QString &t) { return t == QLatin1String("No transactions yet"); }));
    QCOMPARE(transactionRows().size(), 0);

    quit();
    launch(dbPath_);
    if (QTest::currentTestFailed()) return;
    clickTab(QStringLiteral("Home"));
    QVERIFY(waitLabel([](const QString &t) { return t == QLatin1String("No budgets yet."); }));
    clickTab(QStringLiteral("Transactions"));
    QVERIFY(waitLabel([](const QString &t) { return t == QLatin1String("No transactions yet"); }));
    QCOMPARE(transactionRows().size(), 0);
}

QTEST_MAIN(E2ETest)
#include "test_e2e.moc"
