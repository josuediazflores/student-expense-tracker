#include "PlaidSheets.h"

#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

namespace {
QPushButton *addNamedChoice(AskSheet &sheet, const QString &label, AskSheet::Role role,
                            const QString &name) {
    QPushButton *button = sheet.addChoice(label, role);
    button->setObjectName(name);
    return button;
}

QLineEdit *addField(AskSheet &sheet, const QString &label, const QString &name) {
    auto *field = new QLineEdit;
    field->setObjectName(name);
    field->setAccessibleName(label);
    auto *title = new QLabel(label);
    title->setBuddy(field);
    sheet.addContent(title);
    sheet.addContent(field);
    return field;
}
}  // namespace

std::unique_ptr<AskSheet> makeImportChoiceSheet(QWidget *parent, bool connected, bool keysSaved) {
    auto sheet = std::make_unique<AskSheet>(
        parent, QStringLiteral("Import expenses"),
        QStringLiteral("The Plaid sandbox is Plaid's test bank with sample data, not a real account."));
    QPushButton *csv = addNamedChoice(*sheet, QStringLiteral("From a CSV file"), AskSheet::Role::Plain,
                                      QStringLiteral("importFromCsv"));
    addNamedChoice(*sheet, QStringLiteral("From your bank (Plaid sandbox)"), AskSheet::Role::Plain,
                   QStringLiteral("importFromBank"));
    if (connected)
        addNamedChoice(*sheet, QStringLiteral("Disconnect bank"), AskSheet::Role::Destructive,
                       QStringLiteral("importDisconnectBank"));
    if (keysSaved)
        addNamedChoice(*sheet, QStringLiteral("Remove Plaid keys"), AskSheet::Role::Destructive,
                       QStringLiteral("importRemoveKeys"));
    sheet->addChoice(QStringLiteral("Cancel"), AskSheet::Role::Cancel);
    sheet->setDefaultChoice(csv);
    return sheet;
}

std::unique_ptr<AskSheet> makePlaidKeysSheet(QWidget *parent) {
    auto sheet = std::make_unique<AskSheet>(
        parent, QStringLiteral("Plaid sandbox keys"),
        QStringLiteral("Paste the sandbox client ID and secret from your Plaid dashboard. They stay on "
                       "this computer."));
    QLineEdit *clientId = addField(*sheet, QStringLiteral("Client ID"), QStringLiteral("plaidClientIdField"));
    QLineEdit *secret = addField(*sheet, QStringLiteral("Sandbox secret"), QStringLiteral("plaidSecretField"));
    secret->setEchoMode(QLineEdit::Password);
    auto *problem = new QLabel;
    problem->setObjectName(QStringLiteral("plaidKeysFeedback"));
    problem->setProperty("error", true);
    problem->setWordWrap(true);
    problem->hide();
    sheet->addContent(problem);
    sheet->addChoice(QStringLiteral("Cancel"), AskSheet::Role::Cancel);
    QPushButton *save = addNamedChoice(*sheet, QStringLiteral("Save"), AskSheet::Role::Primary,
                                       QStringLiteral("plaidKeysSave"));
    sheet->setDefaultChoice(save);
    sheet->setAcceptCheck([clientId, secret, problem](QPushButton *) {
        QLineEdit *empty = clientId->text().trimmed().isEmpty() ? clientId
                           : secret->text().trimmed().isEmpty() ? secret
                                                                 : nullptr;
        if (!empty) return true;
        problem->setText(QStringLiteral("Enter both the client ID and the secret."));
        problem->show();
        empty->setFocus();
        return false;
    });
    return sheet;
}
