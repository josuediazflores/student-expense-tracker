#include "BudgetView.h"

#include "AlertBanner.h"
#include "BudgetPageStack.h"
#include "BudgetsPage.h"
#include "DecisionSheet.h"
#include "DiningPage.h"
#include "DiningSheets.h"
#include "ExpenseSheet.h"
#include "MonthSetupSheet.h"
#include "SpendingPage.h"
#include "SubscriptionSheet.h"
#include "TransactionsPage.h"
#include "Theme.h"

#include <QDateTime>
#include <QTimer>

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
    diningPage_ = new DiningPage(
        controller_,
        {[this] { closeDiningPage(); },
         [this](QWidget *source) { diningSheets_->openSetup(source, true); },
         [this](QWidget *source) { diningSheets_->openSetup(source, false); },
         [this](QWidget *source) { diningSheets_->openBalance(source); },
         [this](QWidget *source) { diningSheets_->openPurchase(source); },
         [this](QWidget *source) { diningSheets_->openAddMoney(source); },
         [this](QWidget *source, int row) { diningSheets_->openEntry(source, row); }});
    pages_->addWidget(diningPage_);
    layout->addWidget(pages_, 1);

    auto *navigation = new NavigationTabs;
    tabs_ = navigation;
    tabs_->setObjectName(QStringLiteral("navigationTabs"));
    tabs_->setAccessibleName(QStringLiteral("Main navigation"));
    tabs_->tabBar()->setObjectName(QStringLiteral("mainNavigation"));
    tabs_->setIconSize(QSize(16, 16));
    const int homeTab = tabs_->addTab(makeHomePage(), QIcon::fromTheme(QStringLiteral("house")),
                                      QStringLiteral("Home"));
    spendingTab_ = tabs_->addTab(makeSpendingPage(), QIcon::fromTheme(QStringLiteral("chart.pie")),
                                 QStringLiteral("Budgets"));
    transactionsPage_ = new TransactionsPage(controller_, pages_, mainPage_, this);
    transactionsTab_ = tabs_->addTab(transactionsPage_,
                                     QIcon::fromTheme(QStringLiteral("list.bullet.rectangle")),
                                     QStringLiteral("Transactions"));
    // The trailing slot is an action. The three destinations share the rest of the bar.
    const int expenseSlot = tabs_->addTab(new QWidget, QString());
    tabs_->setTabEnabled(expenseSlot, false);
    auto *expenseButton = navigation->addExpenseButton(expenseSlot);
    connect(expenseButton, &QToolButton::clicked, this, [this, expenseButton] {
        openExpenseSheet(expenseButton);
    });
    connect(addBudgetAction_, &QPushButton::clicked, this, [this] {
        openBudgets();
        openBudgetEditor(-1);
    });
    connect(tabs_, &QTabWidget::currentChanged, this, [this, homeTab](int tab) {
        if (tab == homeTab) showHome(controller_.screen());
    });
    // Coming back to Transactions starts without an earlier action's message.
    connect(tabs_, &QTabWidget::currentChanged, this, [this](int tab) {
        if (tab != transactionsTab_) return;
        setInlineMessage(feedback_, {}, false);
        transactionsPage_->clearMessage();
    });
    feedback_ = new QLabel;
    feedback_->setAccessibleDescription(QStringLiteral("Status"));
    feedback_->setWordWrap(true);
    feedback_->hide();
    auto *header = new QHBoxLayout;
    header->setContentsMargins(6, 0, 4, 0);
    header->setSpacing(4);
    auto *pageTitle = makeLabel(tabs_->tabText(homeTab), 28, true);
    pageTitle->setObjectName(QStringLiteral("mainPageTitle"));
    connect(tabs_, &QTabWidget::currentChanged, pageTitle, [pageTitle, navigation](int index) {
        pageTitle->setText(navigation->tabText(index));
    });
    header->addWidget(pageTitle);
    header->addStretch();
    auto *viewBudgets = makeButton(QStringLiteral("View budgets"));
    viewBudgets->setObjectName(QStringLiteral("viewBudgets"));
    viewBudgets->setAccessibleName(QStringLiteral("View budgets"));
    viewBudgets->setProperty("pageBack", true);
    viewBudgets->hide();
    auto *spendingPosition = spendingScroll_->verticalScrollBar();
    const auto atBudgets = [this, spendingPosition] {
        const int position = spendingPosition->value();
        const int inset = spendingScroll_->viewport()->height() / 4;
        return position > 0 &&
               (position == spendingPosition->maximum() || budgetsPage_->y() - position <= inset);
    };
    const auto updateJump = [viewBudgets, atBudgets] {
        const bool showingBudgets = atBudgets();
        viewBudgets->setText(showingBudgets ? QStringLiteral("Back to top")
                                            : QStringLiteral("View budgets"));
        viewBudgets->setAccessibleName(showingBudgets ? QStringLiteral("Back to top of Budgets")
                                                      : QStringLiteral("View budgets"));
    };
    connect(spendingPosition, &QScrollBar::valueChanged, viewBudgets, updateJump);
    connect(spendingPosition, &QScrollBar::rangeChanged, viewBudgets, updateJump);
    connect(viewBudgets, &QPushButton::clicked, this, [this, atBudgets] {
        if (atBudgets()) scrollToSpending();
        else openBudgets();
    });
    header->addWidget(viewBudgets);
    newBudgetAction_ = makeButton(QStringLiteral("Add budget"));
    newBudgetAction_->setObjectName(QStringLiteral("newBudgetAction"));
    newBudgetAction_->hide();
    connect(newBudgetAction_, &QPushButton::clicked, this, [this] {
        openBudgets();
        openBudgetEditor(-1);
    });
    connect(tabs_, &QTabWidget::currentChanged, this, [this, viewBudgets](int tab) {
        viewBudgets->setVisible(tab == spendingTab_);
        newBudgetAction_->setVisible(tab == spendingTab_);
    });
    header->addWidget(newBudgetAction_);
    header->addWidget(navigation->makeSettingsButton(controller_), 0, Qt::AlignTop);
    // A new alert percent shows on Home as soon as the sheet closes.
    connect(navigation->findChild<QDialog *>(QStringLiteral("settingsSheet")), &QDialog::finished, this,
            [this] { showHome(controller_.screen()); });
    mainLayout->addLayout(header);
    mainLayout->addWidget(feedback_);
    mainLayout->addWidget(tabs_, 1);
    expenseSheet_ = new ExpenseSheet(pages_, makeExpenseForm(), this);
    monthSetup_ = new MonthSetupSheet(controller_, pages_, this, feedback_);
    // A saved sheet's message lands on the Dining page when that is showing, else under the header.
    diningSheets_ = new DiningSheets(controller_, pages_, this, [this](const QString &text, bool isError) {
        if (pages_->currentWidget() == diningPage_) diningPage_->setMessage(text, isError);
        else setInlineMessage(feedback_, text, isError);
    });
    // Its saved message lands under the header, above the scrollable Spending page.
    subscriptionSheet_ = new SubscriptionSheet(controller_, pages_, this, [this](const QString &text, bool isError) {
        setInlineMessage(feedback_, text, isError);
    });
    decision_ = new DecisionSheet;
    decision_->onChoice = [this](DecisionChoice choice) { answerDecision(choice); };
    decisionSheet_ = new ExpenseSheet(pages_, decision_, this, QStringLiteral("Decision"));
    decisionSheet_->setObjectName(QStringLiteral("decisionSheet"));
    decisionSheet_->setDismissHandler([this] { answerDecision(DecisionChoice::Dismiss); });
    // The panel is sized to fit the whole decision. On the first open the scroll area judges
    // the fit at a stale, narrow width, shows a scrollbar, and the narrower text then needs
    // it; without a scrollbar the decision lays out at the width it was measured for.
    decisionSheet_->findChild<QScrollArea *>(QStringLiteral("expenseSheetPanel"))
        ->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    pages_->installEventFilter(this);
    // Narrower than this the Budgets rows and status badges clip (they need about 386 px).
    setMinimumWidth(390);
    const QSize startupSize(500, 700);
    updateResponsiveLayout(startupSize.width());
    applyAppearance();
    decision_->setDark(appearanceIsDark());
#if defined(Q_OS_MACOS) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    if (isWindow()) {
        setWindowFlags(windowFlags() | Qt::ExpandedClientAreaHint | Qt::NoTitleBarBackgroundHint);
        // Initialize the native title bar before setting the full window size.
        create();
    }
#endif
    resize(startupSize);

    // Charges come due while the app sits closed, minimized or open overnight.
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) postDueSubscriptions();
    });
    midnightPost_ = new QTimer(this);
    midnightPost_->setSingleShot(true);
    connect(midnightPost_, &QTimer::timeout, this, [this] {
        // A post refreshes every screen; with nothing to post, "tomorrow" still turns into
        // "today" on Home, the budget chart, and the Subscriptions card. showScreen would close open pages.
        if (postDueSubscriptions() == 0) {
            showHome(controller_.screen());
            refreshSpending();
            budgetsPage_->refresh();
        }
        armMidnightPost();
    });
    armMidnightPost();
}

void BudgetView::setAlertNotifier(std::function<void(const QString &, const QString &)> notifier) {
    alertBanner_->setNotifier(std::move(notifier));
}

int BudgetView::postDueSubscriptions() { return controller_.postDueSubscriptions(QDate::currentDate()); }

void BudgetView::armMidnightPost() {
    const QDateTime now = QDateTime::currentDateTime();
    midnightPost_->start(int(now.msecsTo(QDateTime(now.date().addDays(1), QTime(0, 0)))));
}

void BudgetView::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if ((event->type() == QEvent::PaletteChange ||
         event->type() == QEvent::ApplicationPaletteChange) &&
        appearancePalette_ != QApplication::palette()) {
        applyAppearance();
        decision_->setDark(appearanceIsDark());
    }
}

bool BudgetView::eventFilter(QObject *watched, QEvent *event) {
    // A tap on Home's pace graph opens Spending; the line has no parts of its own to select.
    if (watched == homePace_ && event->type() == QEvent::MouseButtonRelease &&
        static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton)
        openSpendingMonth(-1);
    // Each sheet enables the pages when it closes, so the decision sheet closing over an
    // editor sheet would free the pages under that editor. They stay disabled while any
    // sheet takes input.
    if (watched == pages_ && event->type() == QEvent::EnabledChange && pages_->isEnabled()) {
        const QList<ExpenseSheet *> open = sheets();
        if (std::any_of(open.cbegin(), open.cend(),
                        [](const ExpenseSheet *sheet) { return sheet->acceptsInput(); }))
            pages_->setEnabled(false);
    }
    return QWidget::eventFilter(watched, event);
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
    for (ExpenseSheet *sheet : sheets()) {
        if (sheet && sheet->isVisible()) sheet->dock();
    }
}

QList<ExpenseSheet *> BudgetView::sheets() const {
    return QList<ExpenseSheet *>{expenseSheet_, monthSetup_->sheet(), decisionSheet_} +
           diningSheets_->sheets() + subscriptionSheet_->sheets() + transactionsPage_->sheets();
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

void BudgetView::showScreen(const BudgetScreen &screen) {
    // Edits and deletes can change which budget a row index refers to.
    const bool returningFromBudget = pages_->currentWidget() == budgetOverviewPage_ ||
                                     pages_->currentWidget() == budgetEditorPage_;
    if (returningFromBudget) {
        pages_->showPage(mainPage_);
    }
    overviewRow_ = -1;
    editingRow_ = -1;
    budgetOverviewSource_.clear();
    showHome(screen);
    diningPage_->refresh();
    // Deleting all data leaves nothing to show on the page.
    if (pages_->currentWidget() == diningPage_ && !diningPage_->hasQuarter()) closeDiningPage();
    refreshSpending();
    budgetsPage_->refresh();
    if (returningFromBudget && newBudgetAction_->isVisible()) {
        // Budget edits can resize both the chart legend and the list before we scroll back.
        QMetaObject::invokeMethod(this, [this] {
            if (pages_->currentWidget() != mainPage_ || tabs_->currentIndex() != spendingTab_) return;
            openBudgets();
            newBudgetAction_->setFocus();
        }, Qt::QueuedConnection);
    }
    // Also closes the detail page unless its own save caused this refresh.
    transactionsPage_->refresh();
}

void BudgetView::showMessage(const QString &text, bool isError) {
    // The expense sheet opens over the Transactions tab too, so it is asked first.
    if (expenseSheet_->acceptsInput()) {
        setInlineMessage(expenseFeedback_, text, isError);
        expenseSheet_->positionPanel();
    } else if (monthSetup_->showMessage(text, isError) || diningSheets_->showMessage(text, isError) ||
               subscriptionSheet_->showMessage(text, isError)) {
        return;
    } else if (transactionsPage_->showMessage(text, isError)) {
        return;
    } else if (pages_->currentWidget() == budgetEditorPage_) {
        setInlineMessage(editorFeedback_, text, isError);
    } else if (pages_->currentWidget() == budgetOverviewPage_) {
        setInlineMessage(overviewFeedback_, text, isError);
    } else if (pages_->currentWidget() == diningPage_) {
        diningPage_->setMessage(text, isError);
    } else {
        setInlineMessage(feedback_, text, isError);
    }
}

void BudgetView::openTransactions(const TransactionFilter &filter) {
    pages_->showPage(mainPage_);
    tabs_->setCurrentIndex(transactionsTab_);
    transactionsPage_->openWith(filter);
}

void BudgetView::askDeleteConfirmation(const QString &message) {
    // Queued so the controller's requestDelete has returned before the box's event loop starts.
    QMetaObject::invokeMethod(this, [this, message] { showDeleteConfirmation(message); },
                              Qt::QueuedConnection);
}

void BudgetView::askLinkedDelete(const LinkedDeletePrompt &prompt) {
    // Queued like the plain question, so the controller call that raised it has returned.
    QMetaObject::invokeMethod(this, [this, prompt] { showLinkedDelete(prompt); }, Qt::QueuedConnection);
}

void BudgetView::openDiningPage() {
    diningPage_->refresh();
    diningPage_->setMessage({}, false);
    pages_->showPage(diningPage_);
    diningPage_->backButton()->setFocus();
}

void BudgetView::closeDiningPage() {
    pages_->showPage(mainPage_);
    homeDiningQuarter_->setFocus();
}

void BudgetView::expectDecision(QWidget *field, std::function<bool(DecisionChoice)> resolve) {
    decisionField_ = field;
    decisionResolve_ = std::move(resolve);
}

void BudgetView::askDecision(const DecisionPrompt &prompt) {
    // Queued so the controller call has returned and its editor has handled the false.
    QMetaObject::invokeMethod(this, [this, prompt] { showDecision(prompt); },
                              Qt::QueuedConnection);
}

void BudgetView::showDecision(const DecisionPrompt &prompt) {
    decisionPrompt_ = prompt;
    decision_->setPrompt(prompt);
    decisionSheet_->setAccessibleName(prompt.title);
    // An answer can bring the next question while the last sheet is still sliding away, and
    // open() ignores a sheet that is still visible. Hiding it ends the slide; the pages stay
    // disabled, and open() takes it from there.
    if (decisionSheet_->isVisible()) decisionSheet_->hide();
    decisionSheet_->open(decisionField_, decision_);
    // It sits on top of an open editor sheet, which waits so Tab stays in the decision.
    for (ExpenseSheet *sheet : sheets()) {
        if (sheet != decisionSheet_ && sheet->isVisible()) sheet->setEnabled(false);
    }
}

void BudgetView::answerDecision(DecisionChoice choice) {
    if (!decisionSheet_->acceptsInput()) return;
    const QPointer<QWidget> field = decisionField_;
    const std::function<bool(DecisionChoice)> resolve = std::exchange(decisionResolve_, {});
    decisionField_.clear();
    // The editor and the pages take input again now, while the sheet slides away, so the
    // follow-up below can move the focus. The filter keeps the pages disabled under an open
    // editor sheet.
    for (ExpenseSheet *sheet : sheets()) sheet->setEnabled(true);
    decisionSheet_->setReturnFocus(nullptr);
    decisionSheet_->dismiss();
    pages_->setEnabled(true);

    if (resolve ? resolve(choice) : controller_.resolveDecision(choice)) {
        if (choice == DecisionChoice::Left && decisionPrompt_.leftOpensBudget) {
            openBudgets();
            // The sheet returns focus to the Add budget action.
            bool sliding = false;
            for (ExpenseSheet *sheet : sheets()) {
                if (!sheet->isVisible()) continue;
                sheet->setReturnFocus(newBudgetAction_);
                sliding = true;
            }
            // Without animations every sheet has already closed.
            if (!sliding) newBudgetAction_->setFocus();
        }
        return;
    }
    if (!field) return;
    auto *amount = qobject_cast<QLineEdit *>(field);
    if (choice != DecisionChoice::Dismiss && amount && !decisionPrompt_.fitAmount.isEmpty())
        amount->setText(decisionPrompt_.fitAmount);
    field->setFocus();
}

void BudgetView::showDeleteConfirmation(const QString &message) {
    const bool remove = confirmDeletion(this, QStringLiteral("Confirm delete"), message,
                                        QStringLiteral("Delete"));
    controller_.resolveDelete(remove ? DeleteChoice::Delete : DeleteChoice::Cancel);
}

void BudgetView::showLinkedDelete(const LinkedDeletePrompt &prompt) {
    AskSheet sheet(this, QStringLiteral("Linked Dining Plus entry"), prompt.message);
    sheet.setAnimated(sheetsAnimate(*this));
    sheet.setDefaultChoice(sheet.addChoice(QStringLiteral("Cancel"), AskSheet::Role::Cancel));
    auto *one = sheet.addChoice(prompt.oneLabel, AskSheet::Role::Plain);
    auto *both = sheet.addChoice(prompt.bothLabel, AskSheet::Role::Destructive);
    const QPushButton *answer = sheet.ask();
    controller_.resolveDelete(answer == both  ? DeleteChoice::DeleteBoth
                              : answer == one ? DeleteChoice::Delete
                                              : DeleteChoice::Cancel);
}
