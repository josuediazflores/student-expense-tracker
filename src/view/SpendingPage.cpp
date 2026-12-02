#include "SpendingPage.h"

#include "Theme.h"

QWidget *makeSpendingPage() {
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("spendingPage"));
    auto *layout = makePageLayout(page);
    auto *note = makeLabel(QStringLiteral("Charts of where your money goes will show here."), 15,
                           false, true);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addStretch();
    return page;
}
