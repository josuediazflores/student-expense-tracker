#include "BudgetStore.h"

#include "BudgetModel.h"
#include "CategoryRules.h"
#include "DecimalCents.h"
#include "DiningPoints.h"

#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <algorithm>
#include <functional>
#include <optional>

namespace {
const QString kDateFormat = QStringLiteral("yyyy-MM-dd");
constexpr int kSchemaVersion = 4;

bool fail(QString *error, const QString &text) {
    if (error) *error = text;
    return false;
}

bool ensureOpen(QSqlDatabase &db, QString *error) {
    return db.isOpen() || db.open() || fail(error, db.lastError().text());
}

// Runs one statement that takes no bound values.
bool run(QSqlDatabase &db, const QString &sql, QString *error) {
    QSqlQuery query(db);
    return query.exec(sql) || fail(error, query.lastError().text());
}

// Runs `work` as one transaction and rolls back if any step or the commit fails.
bool inTransaction(QSqlDatabase &db, QString *error, const std::function<bool()> &work) {
    if (!db.transaction()) return fail(error, db.lastError().text());
    if (work() && (db.commit() || fail(error, db.lastError().text()))) return true;
    // The first failure is the one worth reporting; SQLite also discards an open
    // transaction when the connection closes.
    db.rollback();
    return false;
}

std::optional<int> schemaVersion(QSqlDatabase &db, QString *error) {
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("PRAGMA user_version")) || !query.next()) {
        fail(error, query.lastError().text());
        return std::nullopt;
    }
    return query.value(0).toInt();
}

// Version 4's tables: category rules in the order the student set, and app settings as text
// by key.
bool createVersion4Tables(QSqlDatabase &db, QString *error) {
    return run(db,
               QStringLiteral("CREATE TABLE category_rules("
                              "position INTEGER PRIMARY KEY,"
                              " match_text TEXT NOT NULL CHECK(length(match_text) > 0),"
                              " category TEXT NOT NULL CHECK(length(category) > 0))"),
               error) &&
           run(db,
               QStringLiteral("CREATE TABLE app_settings("
                              "key TEXT PRIMARY KEY,"
                              " value TEXT NOT NULL)"),
               error);
}

// For a new file (version 0). Plain CREATE TABLE (not IF NOT EXISTS) fails on an
// unversioned file that already has tables, instead of guessing what it holds.
bool createSchema(QSqlDatabase &db, QString *error) {
    // Columns are exactly INTEGER or TEXT: NUMERIC affinity would turn "12.345" into a float.
    // Keep the expense columns in migration order so fresh and upgraded files match.
    return inTransaction(db, error, [&] {
        return run(db,
                   QStringLiteral("CREATE TABLE budgets("
                                  "position INTEGER PRIMARY KEY,"
                                  " category TEXT NOT NULL CHECK(length(category) > 0),"
                                  " amount_cents INTEGER NOT NULL CHECK(amount_cents >= 0),"
                                  " start_date TEXT NOT NULL,"
                                  " end_date TEXT NOT NULL)"),
                   error) &&
               run(db,
                   QStringLiteral("CREATE TABLE expenses("
                                  "position INTEGER PRIMARY KEY,"
                                  " amount_dollars TEXT NOT NULL"
                                  " CHECK(typeof(amount_dollars) = 'text'),"
                                  " date TEXT NOT NULL,"
                                  " category TEXT NOT NULL DEFAULT '',"
                                  " tags TEXT NOT NULL DEFAULT '[]',"
                                  " name TEXT NOT NULL DEFAULT '',"
                                  " note TEXT NOT NULL DEFAULT '')"),
                   error) &&
               createVersion4Tables(db, error) &&
               run(db, QStringLiteral("PRAGMA user_version = %1").arg(kSchemaVersion), error);
    });
}

// Upgrades a version 1, 2, or 3 file one step at a time, so every older file ends with the
// same columns, in the same order, as a new one.
bool upgradeSchema(QSqlDatabase &db, int fromVersion, QString *error) {
    const auto addColumn = [&](const char *column) {
        return run(db, QStringLiteral("ALTER TABLE expenses ADD COLUMN %1")
                           .arg(QLatin1String(column)),
                   error);
    };
    if (fromVersion < 2 && !addColumn("category TEXT NOT NULL DEFAULT ''")) return false;
    if (fromVersion < 3 && !addColumn("tags TEXT NOT NULL DEFAULT '[]'")) return false;
    if (fromVersion < 4 &&
        !(addColumn("name TEXT NOT NULL DEFAULT ''") &&
          addColumn("note TEXT NOT NULL DEFAULT ''") && createVersion4Tables(db, error)))
        return false;
    return run(db, QStringLiteral("PRAGMA user_version = %1").arg(kSchemaVersion), error);
}

std::optional<bool> hasColumn(QSqlDatabase &db, const QString &table, const QString &column,
                              QString *error) {
    QSqlQuery columns(db);
    if (!columns.exec(QStringLiteral("PRAGMA table_info(%1)").arg(table))) {
        fail(error, columns.lastError().text());
        return std::nullopt;
    }
    while (columns.next())
        if (columns.value(1).toString() == column) return true;
    return false;
}

// The setup's income and bills. Added beside the versioned tables without a version bump:
// older builds never read or delete these tables, so they can still open and save the file
// and leave the plan in place. IF NOT EXISTS because every load runs this.
bool ensureIncomeTables(QSqlDatabase &db, QString *error) {
    if (!run(db,
             QStringLiteral("CREATE TABLE IF NOT EXISTS income_plan("
                            "id INTEGER PRIMARY KEY CHECK(id = 1),"
                            " monthly_income_cents INTEGER"
                            " CHECK(monthly_income_cents IS NULL OR monthly_income_cents >= 0))"),
             error) ||
        !run(db,
             QStringLiteral("CREATE TABLE IF NOT EXISTS fixed_bills("
                            "position INTEGER PRIMARY KEY,"
                            " name TEXT NOT NULL CHECK(length(name) > 0),"
                            " amount_cents INTEGER NOT NULL CHECK(amount_cents >= 0))"),
             error))
        return false;

    // Due days came later, so every file gets the column here, with no due days in old rows.
    const std::optional<bool> hasDueDay =
        hasColumn(db, QStringLiteral("fixed_bills"), QStringLiteral("due_day"), error);
    if (!hasDueDay) return false;
    return *hasDueDay ||
           run(db, QStringLiteral("ALTER TABLE fixed_bills ADD COLUMN due_day INTEGER"), error);
}

// Dining points, added the same way as the income tables: no version bump, so older builds
// can still open and save the file and leave these rows alone.
bool ensureDiningTables(QSqlDatabase &db, QString *error) {
    return run(db,
               QStringLiteral("CREATE TABLE IF NOT EXISTS dining_quarters("
                              "position INTEGER PRIMARY KEY,"
                              " name TEXT NOT NULL,"
                              " plan TEXT NOT NULL,"
                              " start_date TEXT NOT NULL,"
                              " end_date TEXT NOT NULL,"
                              " starting_cents INTEGER NOT NULL,"
                              " carried_cents INTEGER NOT NULL,"
                              " set_aside_cents INTEGER NOT NULL)"),
               error) &&
           run(db,
               QStringLiteral("CREATE TABLE IF NOT EXISTS dining_entries("
                              "position INTEGER PRIMARY KEY,"
                              " wallet TEXT NOT NULL,"
                              " kind TEXT NOT NULL,"
                              " entry_date TEXT NOT NULL,"
                              " cents INTEGER NOT NULL,"
                              " place TEXT NOT NULL DEFAULT '')"),
               error) &&
           // Its own table, not a new kind in dining_entries, which an older build would refuse.
           run(db,
               QStringLiteral("CREATE TABLE IF NOT EXISTS dining_adjustments("
                              "position INTEGER PRIMARY KEY,"
                              " wallet TEXT NOT NULL,"
                              " adjust_date TEXT NOT NULL,"
                              " cents INTEGER NOT NULL)"),
               error);
}

// How each expense was paid, added the same way as due days. Older builds still open the file
// and save every expense back as card.
bool ensureExpensePayments(QSqlDatabase &db, QString *error) {
    const std::optional<bool> hasPaidWith =
        hasColumn(db, QStringLiteral("expenses"), QStringLiteral("paid_with"), error);
    if (!hasPaidWith) return false;
    return *hasPaidWith ||
           run(db,
               QStringLiteral(
                   "ALTER TABLE expenses ADD COLUMN paid_with TEXT NOT NULL DEFAULT 'card'"),
               error);
}

// True when the file still holds purchase or balance_update rows from before dining purchases
// became expenses. Read-only, so it can run before the backup.
std::optional<bool> hasOldDiningRows(QSqlDatabase &db, QString *error) {
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM sqlite_master"
                                   " WHERE type = 'table' AND name = 'dining_entries'")) ||
        !query.next()) {
        fail(error, query.lastError().text());
        return std::nullopt;
    }
    if (query.value(0).toInt() == 0) return false;
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM dining_entries"
                                   " WHERE kind IN ('purchase', 'balance_update')")) ||
        !query.next()) {
        fail(error, query.lastError().text());
        return std::nullopt;
    }
    return query.value(0).toInt() > 0;
}

// Monthly subscriptions, added the same way: no version bump, so older builds can still open
// and save the file and leave these rows alone. No CHECKs: the Model rejects bad rows on load.
bool ensureSubscriptionsTable(QSqlDatabase &db, QString *error) {
    return run(db,
               QStringLiteral("CREATE TABLE IF NOT EXISTS subscriptions("
                              "position INTEGER PRIMARY KEY,"
                              " name TEXT NOT NULL,"
                              " amount_cents INTEGER NOT NULL,"
                              " category TEXT NOT NULL DEFAULT '',"
                              " billing_day INTEGER NOT NULL,"
                              " last_charged_month TEXT NOT NULL)"),
               error);
}

std::optional<bool> hasSubscriptionsTable(QSqlDatabase &db, QString *error) {
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM sqlite_master"
                                   " WHERE type = 'table' AND name = 'subscriptions'")) ||
        !query.next()) {
        fail(error, query.lastError().text());
        return std::nullopt;
    }
    return query.value(0).toInt() > 0;
}

// The first free backup name: the plain one, else one stamped with the time, else that
// with a counter, so an existing file (even an empty one from a crash) is never replaced.
QString freeBackupName(const QString &databasePath, int version) {
    const QString prefix = databasePath + QStringLiteral(".v%1-backup").arg(version);
    const QString plain = prefix + QStringLiteral(".sqlite");
    if (!QFile::exists(plain)) return plain;
    const QString stamped =
        prefix + QStringLiteral("-") +
        QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QString candidate = stamped + QStringLiteral(".sqlite");
    for (int counter = 2; QFile::exists(candidate); ++counter)
        candidate = stamped + QStringLiteral("-%1.sqlite").arg(counter);
    return candidate;
}

// The upgrade is one-way and older builds refuse a newer file, so a copy at the old version
// is kept as the way back. The copy is written to a .tmp file and renamed, so a crash can never
// leave a half-written file at a real backup name.
bool backUpBeforeUpgrade(QSqlDatabase &db, int version, QString *error) {
    const QString backup = freeBackupName(db.databaseName(), version);
    const QString temp = backup + QStringLiteral(".tmp");
    // A leftover from an earlier crash; VACUUM INTO refuses to write over an existing file.
    QFile::remove(temp);
    QSqlQuery query(db);
    if (query.prepare(QStringLiteral("VACUUM INTO ?"))) {
        query.bindValue(0, temp);
        if (query.exec() && QFile::rename(temp, backup)) return true;
    }
    fail(error, QStringLiteral("A backup of the saved data could not be made: ") +
                    query.lastError().text());
    QFile::remove(temp);
    return false;
}

// An invalid QDate for text that is not exactly yyyy-MM-dd; the Model rejects it.
QDate parseDate(const QVariant &value) {
    return QDate::fromString(value.toString(), kDateFormat);
}

// Years outside 0..9999 would not read back as the same date.
std::optional<QString> dateText(const QDate &date) {
    const QString text = date.toString(kDateFormat);
    if (!date.isValid() || QDate::fromString(text, kDateFormat) != date) return std::nullopt;
    return text;
}

bool readBudgets(QSqlDatabase &db, BudgetModel &model, QString *error) {
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT category, amount_cents, start_date, end_date"
                                   " FROM budgets ORDER BY position")))
        return fail(error, query.lastError().text());
    for (int row = 1; query.next(); ++row) {
        const QString rejected = QStringLiteral("Saved budget %1 was rejected. ").arg(row);
        // A REAL here would be silently truncated by toLongLong, so only integers pass.
        const QVariant cents = query.value(1);
        if (cents.typeId() != QMetaType::LongLong)
            return fail(error, rejected + QStringLiteral("Its amount is not whole cents."));
        const Budget budget{query.value(0).toString(), cents.toLongLong(),
                            parseDate(query.value(2)), parseDate(query.value(3))};
        QString modelError;
        // Saved duplicates are kept as saved; the overlap rule only stops new ones.
        if (!model.restoreBudget(budget, &modelError)) return fail(error, rejected + modelError);
    }
    return !query.lastError().isValid() || fail(error, query.lastError().text());
}

QString paymentText(ExpensePayment payment) {
    switch (payment) {
    case ExpensePayment::Card: return QStringLiteral("card");
    case ExpensePayment::DiningPoints: return QStringLiteral("dining_points");
    case ExpensePayment::DiningPlus: return QStringLiteral("dining_plus");
    }
    return QString();
}

std::optional<ExpensePayment> paymentFromText(const QString &text) {
    for (ExpensePayment payment :
         {ExpensePayment::Card, ExpensePayment::DiningPoints, ExpensePayment::DiningPlus})
        if (paymentText(payment) == text) return payment;
    return std::nullopt;
}

bool readExpenses(QSqlDatabase &db, BudgetModel &model, QString *error) {
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral(
            "SELECT amount_dollars, date, category, tags, name, note, paid_with FROM expenses"
            " ORDER BY position")))
        return fail(error, query.lastError().text());
    for (int row = 1; query.next(); ++row) {
        const QString rejected = QStringLiteral("Saved expense %1 was rejected. ").arg(row);
        const QVariant serializedTags = query.value(3);
        if (serializedTags.typeId() != QMetaType::QString)
            return fail(error, rejected + QStringLiteral("Its tags are not text."));
        QJsonParseError parseError;
        const QJsonDocument document =
            QJsonDocument::fromJson(serializedTags.toString().toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isArray())
            return fail(error, rejected + QStringLiteral("Its tags are not a valid list."));
        QStringList tags;
        for (const QJsonValue &tag : document.array()) {
            if (!tag.isString())
                return fail(error, rejected + QStringLiteral("A tag is not text."));
            tags.append(tag.toString());
        }
        const std::optional<ExpensePayment> paidWith = paymentFromText(query.value(6).toString());
        if (!paidWith) return fail(error, rejected + QStringLiteral("How it was paid is unknown."));
        QString modelError;
        if (!model.addExpense(query.value(0).toString(), parseDate(query.value(1)),
                              query.value(2).toString(), tags, query.value(4).toString(),
                              query.value(5).toString(), &modelError) ||
            !model.setExpensePayment(model.expenses().size() - 1, *paidWith, &modelError))
            return fail(error, rejected + modelError);
    }
    return !query.lastError().isValid() || fail(error, query.lastError().text());
}

bool readCategoryRules(QSqlDatabase &db, BudgetModel &model, QString *error) {
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral(
            "SELECT match_text, category FROM category_rules ORDER BY position")))
        return fail(error, query.lastError().text());
    for (int row = 1; query.next(); ++row) {
        QString modelError;
        if (!model.addRule({query.value(0).toString(), query.value(1).toString()}, &modelError))
            return fail(error,
                        QStringLiteral("Saved rule %1 was rejected. %2").arg(row).arg(modelError));
    }
    return !query.lastError().isValid() || fail(error, query.lastError().text());
}

// The turned-off built-in rules, kept as a JSON list of match texts.
const QString kDisabledRulesKey = QStringLiteral("disabled_builtin_rules");

bool readDisabledBuiltInRules(QSqlDatabase &db, BudgetModel &model, QString *error) {
    const QString rejected = QStringLiteral("The saved list of turned-off rules was rejected. ");
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("SELECT value FROM app_settings WHERE key = ?")))
        return fail(error, query.lastError().text());
    query.bindValue(0, kDisabledRulesKey);
    if (!query.exec()) return fail(error, query.lastError().text());
    if (!query.next()) return !query.lastError().isValid() || fail(error, query.lastError().text());
    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(query.value(0).toString().toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isArray())
        return fail(error, rejected + QStringLiteral("It is not a valid list."));
    for (const QJsonValue &item : document.array()) {
        if (!item.isString()) return fail(error, rejected + QStringLiteral("An item is not text."));
        // A name no built-in rule has any more (a later version renamed or dropped it) is
        // skipped: the built-in list is app code, so this is not a damaged file.
        model.setBuiltInRuleEnabled(item.toString(), false);
    }
    return true;
}

// The Rules page folds: the value 1 when folded, no row when not. Any other value is ignored,
// since it is a display preference and not money data.
const QString kYourRulesCollapsedKey = QStringLiteral("rules_yours_collapsed");
const QString kBuiltInRulesCollapsedKey = QStringLiteral("rules_builtin_collapsed");

bool readFold(QSqlDatabase &db, const QString &key, bool &collapsed, QString *error) {
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("SELECT value FROM app_settings WHERE key = ?")))
        return fail(error, query.lastError().text());
    query.bindValue(0, key);
    if (!query.exec()) return fail(error, query.lastError().text());
    collapsed = query.next() && query.value(0).toString() == QStringLiteral("1");
    return !query.lastError().isValid() || fail(error, query.lastError().text());
}

bool readRulesFolds(QSqlDatabase &db, BudgetModel &model, QString *error) {
    bool yours = false;
    bool builtIn = false;
    if (!readFold(db, kYourRulesCollapsedKey, yours, error) ||
        !readFold(db, kBuiltInRulesCollapsedKey, builtIn, error))
        return false;
    model.setYourRulesCollapsed(yours);
    model.setBuiltInRulesCollapsed(builtIn);
    return true;
}

bool writeFold(QSqlDatabase &db, const QString &key, bool collapsed, QString *error) {
    QSqlQuery setting(db);
    const QString sql = collapsed
        ? QStringLiteral("INSERT OR REPLACE INTO app_settings(key, value) VALUES(?, '1')")
        : QStringLiteral("DELETE FROM app_settings WHERE key = ?");
    if (!setting.prepare(sql)) return fail(error, setting.lastError().text());
    setting.bindValue(0, key);
    return setting.exec() || fail(error, setting.lastError().text());
}

bool writeRulesFolds(QSqlDatabase &db, const BudgetModel &model, QString *error) {
    return writeFold(db, kYourRulesCollapsedKey, model.yourRulesCollapsed(), error) &&
           writeFold(db, kBuiltInRulesCollapsedKey, model.builtInRulesCollapsed(), error);
}

// No income_plan row means the setup was never answered; its bills are then not read.
// oldMonthlyBudget is what an older build saved as the monthly budget. It becomes the monthly
// money when the plan has none (the allowance path, or no plan row); a saved income wins over
// it. The fold reads and writes nothing else, so loading twice before a save agrees.
bool readIncomePlan(QSqlDatabase &db, BudgetModel &model,
                    const std::optional<qint64> &oldMonthlyBudget, QString *error) {
    const QString rejected = QStringLiteral("The saved income and bills were rejected. ");
    QSqlQuery planQuery(db);
    if (!planQuery.exec(QStringLiteral("SELECT monthly_income_cents FROM income_plan")))
        return fail(error, planQuery.lastError().text());
    IncomePlan plan;
    plan.monthlyMoneyCents = oldMonthlyBudget;
    if (!planQuery.next()) {
        if (planQuery.lastError().isValid()) return fail(error, planQuery.lastError().text());
        if (!oldMonthlyBudget) return true;
    } else {
        const QVariant income = planQuery.value(0);
        if (!income.isNull()) {
            if (income.typeId() != QMetaType::LongLong)
                return fail(error, rejected + QStringLiteral("The income is not whole cents."));
            plan.monthlyMoneyCents = income.toLongLong();
        }
        QSqlQuery bills(db);
        if (!bills.exec(
                QStringLiteral(
                    "SELECT name, amount_cents, due_day FROM fixed_bills ORDER BY position")))
            return fail(error, bills.lastError().text());
        while (bills.next()) {
            const QVariant cents = bills.value(1);
            if (cents.typeId() != QMetaType::LongLong)
                return fail(error, rejected + QStringLiteral("A bill is not whole cents."));
            std::optional<int> dueDay;
            const QVariant day = bills.value(2);
            if (!day.isNull()) {
                if (day.typeId() != QMetaType::LongLong || day.toLongLong() < 1 ||
                    day.toLongLong() > 31)
                    return fail(error, rejected + QStringLiteral("A due day is not from 1 to 31."));
                dueDay = day.toInt();
            }
            plan.bills.append({bills.value(0).toString(), cents.toLongLong(), dueDay});
        }
        if (bills.lastError().isValid()) return fail(error, bills.lastError().text());
    }
    QString modelError;
    return model.setIncomePlan(plan, &modelError) || fail(error, rejected + modelError);
}

bool writeIncomePlan(QSqlDatabase &db, const std::optional<IncomePlan> &plan, QString *error) {
    if (!run(db, QStringLiteral("DELETE FROM income_plan"), error) ||
        !run(db, QStringLiteral("DELETE FROM fixed_bills"), error))
        return false;
    if (!plan) return true;
    QSqlQuery insertPlan(db);
    if (!insertPlan.prepare(
            QStringLiteral("INSERT INTO income_plan(id, monthly_income_cents) VALUES(1, ?)")))
        return fail(error, insertPlan.lastError().text());
    // A null QVariant binds as SQL NULL: no monthly money.
    insertPlan.bindValue(0, plan->monthlyMoneyCents ? QVariant(*plan->monthlyMoneyCents)
                                                    : QVariant(QMetaType(QMetaType::LongLong)));
    if (!insertPlan.exec()) return fail(error, insertPlan.lastError().text());
    QSqlQuery insertBill(db);
    if (!insertBill.prepare(QStringLiteral(
            "INSERT INTO fixed_bills(position, name, amount_cents, due_day) VALUES(?, ?, ?, ?)")))
        return fail(error, insertBill.lastError().text());
    for (qsizetype i = 0; i < plan->bills.size(); ++i) {
        insertBill.bindValue(0, static_cast<qint64>(i));
        insertBill.bindValue(1, plan->bills.at(i).name);
        insertBill.bindValue(2, plan->bills.at(i).amountCents);
        // A null QVariant binds as SQL NULL: no due day.
        insertBill.bindValue(3, plan->bills.at(i).dueDay ? QVariant(*plan->bills.at(i).dueDay)
                                                         : QVariant(QMetaType(QMetaType::Int)));
        if (!insertBill.exec()) return fail(error, insertBill.lastError().text());
    }
    return true;
}

bool writeCategoryRules(QSqlDatabase &db, const BudgetModel &model, QString *error) {
    if (!run(db, QStringLiteral("DELETE FROM category_rules"), error)) return false;
    QSqlQuery insert(db);
    if (!insert.prepare(QStringLiteral(
            "INSERT INTO category_rules(position, match_text, category) VALUES(?, ?, ?)")))
        return fail(error, insert.lastError().text());
    for (qsizetype i = 0; i < model.rules().size(); ++i) {
        insert.bindValue(0, static_cast<qint64>(i));
        insert.bindValue(1, model.rules().at(i).matchText);
        insert.bindValue(2, model.rules().at(i).category);
        if (!insert.exec()) return fail(error, insert.lastError().text());
    }

    QSqlQuery setting(db);
    if (model.disabledBuiltInRules().isEmpty()) {
        if (!setting.prepare(QStringLiteral("DELETE FROM app_settings WHERE key = ?")))
            return fail(error, setting.lastError().text());
        setting.bindValue(0, kDisabledRulesKey);
    } else {
        if (!setting.prepare(
                QStringLiteral("INSERT OR REPLACE INTO app_settings(key, value) VALUES(?, ?)")))
            return fail(error, setting.lastError().text());
        setting.bindValue(0, kDisabledRulesKey);
        setting.bindValue(1, QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(
                                                                 model.disabledBuiltInRules()))
                                                   .toJson(QJsonDocument::Compact)));
    }
    return setting.exec() || fail(error, setting.lastError().text());
}

bool writeBudgets(QSqlDatabase &db, const QVector<Budget> &budgets, QString *error) {
    QSqlQuery insert(db);
    if (!insert.prepare(QStringLiteral("INSERT INTO budgets(position, category, amount_cents,"
                                       " start_date, end_date) VALUES(?, ?, ?, ?, ?)")))
        return fail(error, insert.lastError().text());
    for (qsizetype i = 0; i < budgets.size(); ++i) {
        const Budget &budget = budgets.at(i);
        const std::optional<QString> start = dateText(budget.startDate);
        const std::optional<QString> end = dateText(budget.endDate);
        if (!start || !end)
            return fail(error, QStringLiteral("A budget date cannot be saved as yyyy-MM-dd."));
        insert.bindValue(0, static_cast<qint64>(i));
        insert.bindValue(1, budget.category);
        insert.bindValue(2, budget.amountCents);
        insert.bindValue(3, *start);
        insert.bindValue(4, *end);
        if (!insert.exec()) return fail(error, insert.lastError().text());
    }
    return true;
}

bool writeExpenses(QSqlDatabase &db, const QVector<Expense> &expenses, QString *error) {
    QSqlQuery insert(db);
    if (!insert.prepare(QStringLiteral(
            "INSERT INTO expenses(position, amount_dollars, date, category, tags, name, note,"
            " paid_with) VALUES(?, ?, ?, ?, ?, ?, ?, ?)")))
        return fail(error, insert.lastError().text());
    for (qsizetype i = 0; i < expenses.size(); ++i) {
        const Expense &expense = expenses.at(i);
        const std::optional<QString> date = dateText(expense.date);
        if (!date)
            return fail(error, QStringLiteral("An expense date cannot be saved as yyyy-MM-dd."));
        insert.bindValue(0, static_cast<qint64>(i));
        // Exact dollar text, so 1234.5 cents is stored as "12.345".
        insert.bindValue(1, expense.amountCents.toDollarsString());
        insert.bindValue(2, *date);
        // Qt binds a null QString as SQL NULL, so "uncategorized" is written as ''.
        insert.bindValue(3, expense.category.isNull() ? QStringLiteral("") : expense.category);
        QJsonArray tags;
        for (const QString &tag : expense.tags) tags.append(tag);
        insert.bindValue(4, QString::fromUtf8(QJsonDocument(tags).toJson(QJsonDocument::Compact)));
        insert.bindValue(5, expense.name.isNull() ? QStringLiteral("") : expense.name);
        insert.bindValue(6, expense.note.isNull() ? QStringLiteral("") : expense.note);
        insert.bindValue(7, paymentText(expense.paidWith));
        if (!insert.exec()) return fail(error, insert.lastError().text());
    }
    return true;
}

// The monthly budget older builds saved as integer cents. No row means none was set.
const QString kMonthlyBudgetKey = QStringLiteral("monthly_budget_cents");

bool readOldMonthlyBudget(QSqlDatabase &db, std::optional<qint64> &cents, QString *error) {
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("SELECT value FROM app_settings WHERE key = ?")))
        return fail(error, query.lastError().text());
    query.bindValue(0, kMonthlyBudgetKey);
    if (!query.exec()) return fail(error, query.lastError().text());
    if (!query.next()) return !query.lastError().isValid() || fail(error, query.lastError().text());
    const QString text = query.value(0).toString();
    bool isNumber = false;
    const qint64 value = text.toLongLong(&isNumber);
    // Only the digits the store wrote; "+5" or " 5" would parse but are not ours.
    if (!isNumber || QString::number(value) != text || value <= 0)
        return fail(error, QStringLiteral("The saved monthly budget was rejected. It is not a "
                                          "positive whole number of cents."));
    cents = value;
    return true;
}

const QString kDiningRejected = QStringLiteral("The saved dining points were rejected. ");
const QString kDiningCardHiddenKey = QStringLiteral("dining_card_hidden");

QString walletText(DiningWallet wallet) {
    return wallet == DiningWallet::Resident ? QStringLiteral("resident")
                                            : QStringLiteral("dining_plus");
}

QString kindText(DiningEntryKind kind) {
    switch (kind) {
    case DiningEntryKind::Purchase: return QStringLiteral("purchase");
    case DiningEntryKind::BalanceUpdate: return QStringLiteral("balance_update");
    case DiningEntryKind::DiningPlusTopUp: return QStringLiteral("dining_plus_top_up");
    case DiningEntryKind::Adjustment: break;  // saved in dining_adjustments, which has no kind
    }
    return QString();
}

std::optional<DiningWallet> walletFromText(const QString &text) {
    for (DiningWallet wallet : {DiningWallet::Resident, DiningWallet::DiningPlus})
        if (walletText(wallet) == text) return wallet;
    return std::nullopt;
}

std::optional<DiningEntryKind> kindFromText(const QString &text) {
    for (DiningEntryKind kind : {DiningEntryKind::Purchase, DiningEntryKind::BalanceUpdate,
                                 DiningEntryKind::DiningPlusTopUp})
        if (kindText(kind) == text) return kind;
    return std::nullopt;
}

// Rows go through the model's add calls, so a saved row gets every rule a new one does.
bool readDining(QSqlDatabase &db, BudgetModel &model, QString *error) {
    // A REAL here would be silently truncated by toLongLong, so only integers pass.
    const auto wholeCents = [](const QVariant &value) {
        return value.typeId() == QMetaType::LongLong;
    };
    QSqlQuery quarters(db);
    if (!quarters.exec(QStringLiteral(
            "SELECT name, plan, start_date, end_date, starting_cents, carried_cents,"
            " set_aside_cents FROM dining_quarters ORDER BY position")))
        return fail(error, quarters.lastError().text());
    for (int row = 1; quarters.next(); ++row) {
        const QString rejected = kDiningRejected + QStringLiteral("Quarter %1: ").arg(row);
        if (!wholeCents(quarters.value(4)) || !wholeCents(quarters.value(5)) ||
            !wholeCents(quarters.value(6)))
            return fail(error, rejected + QStringLiteral("its points are not whole cents."));
        DiningQuarter quarter;
        quarter.name = quarters.value(0).toString();
        quarter.plan = quarters.value(1).toString();
        quarter.start = parseDate(quarters.value(2));
        quarter.end = parseDate(quarters.value(3));
        quarter.startingCents = quarters.value(4).toLongLong();
        quarter.carriedCents = quarters.value(5).toLongLong();
        quarter.setAsideCents = quarters.value(6).toLongLong();
        QString modelError;
        if (!model.addDiningQuarter(quarter, &modelError)) return fail(error, rejected + modelError);
    }
    if (quarters.lastError().isValid()) return fail(error, quarters.lastError().text());

    // Top-ups and adjustments share one position numbering; merged by it, they are diningEntries().
    QVector<std::pair<qint64, DiningEntry>> positioned;
    QSqlQuery entries(db);
    if (!entries.exec(QStringLiteral("SELECT position, wallet, kind, entry_date, cents, place"
                                     " FROM dining_entries ORDER BY position")))
        return fail(error, entries.lastError().text());
    for (int row = 1; entries.next(); ++row) {
        const QString rejected = kDiningRejected + QStringLiteral("Entry %1: ").arg(row);
        const std::optional<DiningWallet> wallet = walletFromText(entries.value(1).toString());
        if (!wallet) return fail(error, rejected + QStringLiteral("its wallet is unknown."));
        const std::optional<DiningEntryKind> kind = kindFromText(entries.value(2).toString());
        if (!kind) return fail(error, rejected + QStringLiteral("its kind is unknown."));
        if (!wholeCents(entries.value(4)))
            return fail(error, rejected + QStringLiteral("its amount is not whole cents."));
        DiningEntry entry;
        entry.wallet = *wallet;
        entry.kind = *kind;
        entry.date = parseDate(entries.value(3));
        entry.cents = entries.value(4).toLongLong();
        entry.place = entries.value(5).toString();
        positioned.append({entries.value(0).toLongLong(), entry});
    }
    if (entries.lastError().isValid()) return fail(error, entries.lastError().text());

    QSqlQuery adjustments(db);
    if (!adjustments.exec(QStringLiteral("SELECT position, wallet, adjust_date, cents"
                                         " FROM dining_adjustments ORDER BY position")))
        return fail(error, adjustments.lastError().text());
    for (int row = 1; adjustments.next(); ++row) {
        const QString rejected = kDiningRejected + QStringLiteral("Adjustment %1: ").arg(row);
        const std::optional<DiningWallet> wallet = walletFromText(adjustments.value(1).toString());
        if (!wallet) return fail(error, rejected + QStringLiteral("its wallet is unknown."));
        if (!wholeCents(adjustments.value(3)))
            return fail(error, rejected + QStringLiteral("its amount is not whole cents."));
        DiningEntry entry;
        entry.wallet = *wallet;
        entry.kind = DiningEntryKind::Adjustment;
        entry.date = parseDate(adjustments.value(2));
        entry.cents = adjustments.value(3).toLongLong();
        positioned.append({adjustments.value(0).toLongLong(), entry});
    }
    if (adjustments.lastError().isValid()) return fail(error, adjustments.lastError().text());
    std::stable_sort(positioned.begin(), positioned.end(),
                     [](const auto &a, const auto &b) { return a.first < b.first; });

    // Purchase and balance_update rows come from a build before purchases were expenses: each
    // update becomes the adjustment that gives the same balance, and each purchase an expense
    // paid with points, appended after the saved expenses in dining order.
    QVector<DiningEntry> loaded;
    for (const auto &item : positioned) loaded.append(item.second);
    loaded = diningUpdatesAsAdjustments(model.diningQuarters(), loaded);
    for (qsizetype i = 0; i < loaded.size(); ++i) {
        const DiningEntry &entry = loaded.at(i);
        const QString rejected = kDiningRejected + QStringLiteral("Entry %1: ").arg(i + 1);
        QString modelError;
        if (entry.kind != DiningEntryKind::Purchase) {
            if (!model.addDiningEntry(entry, &modelError)) return fail(error, rejected + modelError);
            continue;
        }
        const ExpensePayment paidWith = entry.wallet == DiningWallet::DiningPlus
                                            ? ExpensePayment::DiningPlus
                                            : ExpensePayment::DiningPoints;
        if (!model.addExpense(DecimalCents(entry.cents).toDollarsString(), entry.date,
                              kDiningPointsCategory, {}, entry.place, QString(), &modelError) ||
            !model.setExpensePayment(model.expenses().size() - 1, paidWith, &modelError))
            return fail(error, rejected + modelError);
    }

    QSqlQuery hidden(db);
    if (!hidden.prepare(QStringLiteral("SELECT value FROM app_settings WHERE key = ?")))
        return fail(error, hidden.lastError().text());
    hidden.bindValue(0, kDiningCardHiddenKey);
    if (!hidden.exec()) return fail(error, hidden.lastError().text());
    if (!hidden.next()) return !hidden.lastError().isValid() || fail(error, hidden.lastError().text());
    if (hidden.value(0).toString() != QStringLiteral("1"))
        return fail(error, kDiningRejected + QStringLiteral("The Home card setting is not 1."));
    model.setDiningCardHidden(true);
    return true;
}

bool writeDining(QSqlDatabase &db, const BudgetModel &model, QString *error) {
    if (!run(db, QStringLiteral("DELETE FROM dining_quarters"), error) ||
        !run(db, QStringLiteral("DELETE FROM dining_entries"), error) ||
        !run(db, QStringLiteral("DELETE FROM dining_adjustments"), error))
        return false;
    QSqlQuery insertQuarter(db);
    if (!insertQuarter.prepare(QStringLiteral(
            "INSERT INTO dining_quarters(position, name, plan, start_date, end_date,"
            " starting_cents, carried_cents, set_aside_cents) VALUES(?, ?, ?, ?, ?, ?, ?, ?)")))
        return fail(error, insertQuarter.lastError().text());
    for (qsizetype i = 0; i < model.diningQuarters().size(); ++i) {
        const DiningQuarter &quarter = model.diningQuarters().at(i);
        const std::optional<QString> start = dateText(quarter.start);
        const std::optional<QString> end = dateText(quarter.end);
        if (!start || !end)
            return fail(error, QStringLiteral("A quarter date cannot be saved as yyyy-MM-dd."));
        insertQuarter.bindValue(0, static_cast<qint64>(i));
        insertQuarter.bindValue(1, quarter.name);
        insertQuarter.bindValue(2, quarter.plan);
        insertQuarter.bindValue(3, *start);
        insertQuarter.bindValue(4, *end);
        insertQuarter.bindValue(5, quarter.startingCents);
        insertQuarter.bindValue(6, quarter.carriedCents);
        insertQuarter.bindValue(7, quarter.setAsideCents);
        if (!insertQuarter.exec()) return fail(error, insertQuarter.lastError().text());
    }
    QSqlQuery insertEntry(db);
    if (!insertEntry.prepare(QStringLiteral(
            "INSERT INTO dining_entries(position, wallet, kind, entry_date, cents, place)"
            " VALUES(?, ?, ?, ?, ?, ?)")))
        return fail(error, insertEntry.lastError().text());
    QSqlQuery insertAdjustment(db);
    if (!insertAdjustment.prepare(QStringLiteral(
            "INSERT INTO dining_adjustments(position, wallet, adjust_date, cents)"
            " VALUES(?, ?, ?, ?)")))
        return fail(error, insertAdjustment.lastError().text());
    for (qsizetype i = 0; i < model.diningEntries().size(); ++i) {
        const DiningEntry &entry = model.diningEntries().at(i);
        const std::optional<QString> date = dateText(entry.date);
        if (!date)
            return fail(error, QStringLiteral("A dining entry date cannot be saved as yyyy-MM-dd."));
        if (entry.kind == DiningEntryKind::Adjustment) {
            insertAdjustment.bindValue(0, static_cast<qint64>(i));
            insertAdjustment.bindValue(1, walletText(entry.wallet));
            insertAdjustment.bindValue(2, *date);
            insertAdjustment.bindValue(3, entry.cents);
            if (!insertAdjustment.exec()) return fail(error, insertAdjustment.lastError().text());
            continue;
        }
        insertEntry.bindValue(0, static_cast<qint64>(i));
        insertEntry.bindValue(1, walletText(entry.wallet));
        insertEntry.bindValue(2, kindText(entry.kind));
        insertEntry.bindValue(3, *date);
        insertEntry.bindValue(4, entry.cents);
        // Qt binds a null QString as SQL NULL, which the NOT NULL column refuses.
        insertEntry.bindValue(5, entry.place.isNull() ? QStringLiteral("") : entry.place);
        if (!insertEntry.exec()) return fail(error, insertEntry.lastError().text());
    }

    QSqlQuery setting(db);
    if (model.diningCardHidden()) {
        if (!setting.prepare(
                QStringLiteral("INSERT OR REPLACE INTO app_settings(key, value) VALUES(?, '1')")))
            return fail(error, setting.lastError().text());
    } else if (!setting.prepare(QStringLiteral("DELETE FROM app_settings WHERE key = ?"))) {
        return fail(error, setting.lastError().text());
    }
    setting.bindValue(0, kDiningCardHiddenKey);
    return setting.exec() || fail(error, setting.lastError().text());
}

bool readSubscriptions(QSqlDatabase &db, BudgetModel &model, QString *error) {
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT name, amount_cents, category, billing_day,"
                                   " last_charged_month FROM subscriptions ORDER BY position")))
        return fail(error, query.lastError().text());
    for (int row = 1; query.next(); ++row) {
        const QString rejected =
            QStringLiteral("The saved subscriptions were rejected. Subscription %1: ").arg(row);
        // A REAL here would be silently truncated by toLongLong, so only integers pass.
        if (query.value(1).typeId() != QMetaType::LongLong ||
            query.value(3).typeId() != QMetaType::LongLong)
            return fail(error, rejected + QStringLiteral("its amount or day is not a whole number."));
        Subscription s;
        s.name = query.value(0).toString();
        s.amountCents = query.value(1).toLongLong();
        s.category = query.value(2).toString();
        s.billingDay = query.value(3).toInt();
        s.lastChargedMonth = parseDate(query.value(4));
        QString modelError;
        if (!model.addSubscription(s, &modelError)) return fail(error, rejected + modelError);
    }
    return !query.lastError().isValid() || fail(error, query.lastError().text());
}

bool writeSubscriptions(QSqlDatabase &db, const BudgetModel &model, QString *error) {
    if (!run(db, QStringLiteral("DELETE FROM subscriptions"), error)) return false;
    QSqlQuery insert(db);
    if (!insert.prepare(QStringLiteral(
            "INSERT INTO subscriptions(position, name, amount_cents, category, billing_day,"
            " last_charged_month) VALUES(?, ?, ?, ?, ?, ?)")))
        return fail(error, insert.lastError().text());
    for (qsizetype i = 0; i < model.subscriptions().size(); ++i) {
        const Subscription &s = model.subscriptions().at(i);
        const std::optional<QString> month = dateText(s.lastChargedMonth);
        if (!month)
            return fail(error, QStringLiteral("A subscription's month cannot be saved as yyyy-MM-dd."));
        insert.bindValue(0, static_cast<qint64>(i));
        insert.bindValue(1, s.name);
        insert.bindValue(2, s.amountCents);
        // Qt binds a null QString as SQL NULL, which the NOT NULL column refuses.
        insert.bindValue(3, s.category.isNull() ? QStringLiteral("") : s.category);
        insert.bindValue(4, s.billingDay);
        insert.bindValue(5, *month);
        if (!insert.exec()) return fail(error, insert.lastError().text());
    }
    return true;
}

// The budget period's settings. Each key is absent while its value is the default: Monthly,
// no quarter money, no custom dates.
const QString kBudgetPeriodKey = QStringLiteral("budget_period");
const QString kQuarterMoneyKey = QStringLiteral("quarter_money_cents");
const QString kCustomStartKey = QStringLiteral("custom_period_start");
const QString kCustomEndKey = QStringLiteral("custom_period_end");
const QString kQuarterValue = QStringLiteral("quarter");

// The setting's text, or empty when there is no row for key.
bool readSetting(QSqlDatabase &db, const QString &key, std::optional<QString> &value,
                 QString *error) {
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("SELECT value FROM app_settings WHERE key = ?")))
        return fail(error, query.lastError().text());
    query.bindValue(0, key);
    if (!query.exec()) return fail(error, query.lastError().text());
    if (query.next()) value = query.value(0).toString();
    return !query.lastError().isValid() || fail(error, query.lastError().text());
}

// Writes the setting, or deletes its row when value is empty.
bool writeSetting(QSqlDatabase &db, const QString &key, const std::optional<QString> &value,
                  QString *error) {
    QSqlQuery setting(db);
    const QString sql = value
        ? QStringLiteral("INSERT OR REPLACE INTO app_settings(key, value) VALUES(?, ?)")
        : QStringLiteral("DELETE FROM app_settings WHERE key = ?");
    if (!setting.prepare(sql)) return fail(error, setting.lastError().text());
    setting.bindValue(0, key);
    if (value) setting.bindValue(1, *value);
    return setting.exec() || fail(error, setting.lastError().text());
}

bool readPeriodPlan(QSqlDatabase &db, BudgetModel &model, QString *error) {
    const QString rejected = QStringLiteral("The saved budget period was rejected. ");
    std::optional<QString> kind, money, start, end;
    if (!readSetting(db, kBudgetPeriodKey, kind, error) ||
        !readSetting(db, kQuarterMoneyKey, money, error) ||
        !readSetting(db, kCustomStartKey, start, error) ||
        !readSetting(db, kCustomEndKey, end, error))
        return false;

    BudgetPeriodPlan plan;
    if (kind) {
        if (*kind != kQuarterValue)
            return fail(error, rejected + QStringLiteral("The period is not quarter."));
        plan.kind = BudgetPeriodKind::Quarter;
    }
    if (money) {
        bool isNumber = false;
        const qint64 cents = money->toLongLong(&isNumber);
        // Only the digits the store wrote; "+5" or " 5" would parse but are not ours.
        if (!isNumber || QString::number(cents) != *money || cents < 0)
            return fail(error, rejected + QStringLiteral("The quarter money is not a whole "
                                                         "number of cents."));
        plan.quarterMoneyCents = cents;
    }
    if (start) plan.customStart = QDate::fromString(*start, kDateFormat);
    if (end) plan.customEnd = QDate::fromString(*end, kDateFormat);
    if ((start && !plan.customStart.isValid()) || (end && !plan.customEnd.isValid()))
        return fail(error, rejected + QStringLiteral("A custom date is not yyyy-MM-dd."));
    QString modelError;
    return model.setPeriodPlan(plan, &modelError) || fail(error, rejected + modelError);
}

bool writePeriodPlan(QSqlDatabase &db, const BudgetModel &model, QString *error) {
    const BudgetPeriodPlan &plan = model.periodPlan();
    const std::optional<QString> start = dateText(plan.customStart);
    const std::optional<QString> end = dateText(plan.customEnd);
    if (plan.customStart.isValid() && (!start || !end))
        return fail(error, QStringLiteral("A custom date cannot be saved as yyyy-MM-dd."));
    return writeSetting(db, kBudgetPeriodKey,
                        plan.kind == BudgetPeriodKind::Quarter ? std::optional(kQuarterValue)
                                                               : std::nullopt,
                        error) &&
           writeSetting(db, kQuarterMoneyKey,
                        plan.quarterMoneyCents ? std::optional(QString::number(*plan.quarterMoneyCents))
                                               : std::nullopt,
                        error) &&
           writeSetting(db, kCustomStartKey, start, error) &&
           writeSetting(db, kCustomEndKey, end, error);
}

// Every save drops the old key: once folded into the plan it would only fold again.
bool deleteOldMonthlyBudget(QSqlDatabase &db, QString *error) {
    QSqlQuery setting(db);
    if (!setting.prepare(QStringLiteral("DELETE FROM app_settings WHERE key = ?")))
        return fail(error, setting.lastError().text());
    setting.bindValue(0, kMonthlyBudgetKey);
    return setting.exec() || fail(error, setting.lastError().text());
}
bool writeAll(QSqlDatabase &db, const BudgetModel &model, QString *error) {
    return run(db, QStringLiteral("DELETE FROM budgets"), error) &&
           run(db, QStringLiteral("DELETE FROM expenses"), error) &&
           writeBudgets(db, model.budgets(), error) &&
           writeExpenses(db, model.expenses(), error) &&
           writeIncomePlan(db, model.incomePlan(), error) &&
           writeCategoryRules(db, model, error) && writeRulesFolds(db, model, error) &&
           writeDining(db, model, error) &&
           writeSubscriptions(db, model, error) && writePeriodPlan(db, model, error) &&
           deleteOldMonthlyBudget(db, error);
}

// The built-in category's name before it became Dining points.
const QString kMealPlanCategory = QStringLiteral("Meal plan");

// For each saved expense, in order, whether it is in Meal plan. Read before the rename.
bool readMealPlanExpenses(QSqlDatabase &db, QVector<bool> &wasMealPlan, QString *error) {
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("SELECT lower(category) = lower(?) FROM expenses ORDER BY position")))
        return fail(error, query.lastError().text());
    query.bindValue(0, kMealPlanCategory);
    if (!query.exec()) return fail(error, query.lastError().text());
    while (query.next()) wasMealPlan.append(query.value(0).toBool());
    return !query.lastError().isValid() || fail(error, query.lastError().text());
}

bool renameMealPlan(QSqlDatabase &db, QString *error) {
    for (const QString &table : {QStringLiteral("expenses"), QStringLiteral("budgets"),
                                 QStringLiteral("category_rules"), QStringLiteral("subscriptions")}) {
        QSqlQuery query(db);
        if (!query.prepare(QStringLiteral("UPDATE %1 SET category = ? WHERE lower(category) = lower(?)").arg(table)))
            return fail(error, query.lastError().text());
        query.bindValue(0, kDiningPointsCategory);
        query.bindValue(1, kMealPlanCategory);
        if (!query.exec()) return fail(error, query.lastError().text());
    }
    return true;
}

// Each expense that was in Meal plan is paid with points, except the card expense a Dining Plus
// top-up saved (real money going in) and one with a fraction of a cent, which stay card.
void payMealPlanWithPoints(BudgetModel &model, const QVector<bool> &wasMealPlan) {
    const QVector<qsizetype> links =
        diningTopUpLinks(model.diningEntries(), model.expenses(), kDiningPointsCategory);
    for (qsizetype i = 0; i < wasMealPlan.size(); ++i) {
        if (!wasMealPlan.at(i) || links.contains(i)) continue;
        // Refused only for a fraction of a cent, and that expense stays card.
        model.setExpensePayment(i, ExpensePayment::DiningPoints);
    }
}
}

BudgetStore::BudgetStore(const QString &databasePath)
    : lock_(databasePath + QStringLiteral(".lock")) {
    // A lock counts as stale only when its owner process is dead, never because it is old.
    lock_.setStaleLockTime(0);
    static int connectionCount = 0;
    connectionName_ = QStringLiteral("budget_store_%1").arg(++connectionCount);
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName_);
    db.setDatabaseName(databasePath);
}

BudgetStore::~BudgetStore() {
    {
        // removeDatabase needs every handle to the connection gone first.
        QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
        db.close();
    }
    QSqlDatabase::removeDatabase(connectionName_);
}

bool BudgetStore::load(BudgetModel &model, QString *error) {
    loaded_ = false;
    if (!lock_.isLocked() && !lock_.tryLock(0)) {
        switch (lock_.error()) {
        case QLockFile::LockFailedError: {
            qint64 pid = 0;
            QString hostname;
            QString appname;
            if (lock_.getLockInfo(&pid, &hostname, &appname))
                return fail(error, QStringLiteral("The budget is already open in another window."));
            return fail(error, QStringLiteral("The budget lock file could not be created or accessed."));
        }
        case QLockFile::PermissionError:
            return fail(error, QStringLiteral("The budget lock file could not be created or accessed."));
        case QLockFile::UnknownError:
        case QLockFile::NoError:
            return fail(error, QStringLiteral("The budget lock could not be acquired."));
        }
        return fail(error, QStringLiteral("The budget lock could not be acquired."));
    }
    QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
    if (!ensureOpen(db, error)) return false;
    const std::optional<int> version = schemaVersion(db, error);
    if (!version) return false;

    // Read-only checks, so the backup below is taken before anything changes. A file saved
    // before dining purchases became expenses has no paid_with column; one an older build saved
    // since may hold old purchase or balance_update rows again.
    const std::optional<bool> hasPaidWith =
        hasColumn(db, QStringLiteral("expenses"), QStringLiteral("paid_with"), error);
    const std::optional<bool> hasOldRows = hasOldDiningRows(db, error);
    if (!hasPaidWith || !hasOldRows) return false;

    // Replay into a fresh model so a rejected row leaves the caller's model untouched.
    BudgetModel saved;
    std::optional<qint64> oldMonthlyBudget;
    const auto ensureTables = [&] {
        return ensureIncomeTables(db, error) && ensureDiningTables(db, error) &&
               ensureSubscriptionsTable(db, error) && ensureExpensePayments(db, error);
    };
    const auto read = [&] {
        return readBudgets(db, saved, error) && readExpenses(db, saved, error) &&
               readOldMonthlyBudget(db, oldMonthlyBudget, error) &&
               readIncomePlan(db, saved, oldMonthlyBudget, error) &&
               readCategoryRules(db, saved, error) &&
               readDisabledBuiltInRules(db, saved, error) && readRulesFolds(db, saved, error) &&
               readDining(db, saved, error) &&
               readSubscriptions(db, saved, error) && readPeriodPlan(db, saved, error);
    };
    const auto replay = [&] { return ensureTables() && read(); };
    // Meal plan becomes Dining points and its expenses are paid with points (only for a file
    // without paid_with), readDining converts old dining rows, and the result is written back so
    // the next load finds nothing to convert. Run inside one transaction.
    QVector<bool> wasMealPlan;
    const auto convert = [&] {
        const bool rename = !*hasPaidWith;
        if (!ensureTables() ||
            (rename && !(readMealPlanExpenses(db, wasMealPlan, error) && renameMealPlan(db, error))) ||
            !read())
            return false;
        if (rename) payMealPlanWithPoints(saved, wasMealPlan);
        return writeAll(db, saved, error);
    };
    bool replayed = false;
    if (*version == 0) {
        replayed = createSchema(db, error) && replay();
    } else if (*version > 0 && *version < kSchemaVersion) {
        // The upgrade commits only if every row is accepted; otherwise the file keeps its
        // old version, and the backup taken first is the way back either way.
        const int from = *version;
        replayed = backUpBeforeUpgrade(db, from, error) && inTransaction(db, error, [&] {
            return upgradeSchema(db, from, error) && convert();
        });
    } else if (*version == kSchemaVersion) {
        // A file saved before subscriptions existed gets the table without a version bump, so
        // it is copied first, once: the table's presence marks that the copy was made. A file to
        // convert (see convert) is copied the same way; one load takes at most one copy.
        const std::optional<bool> hasSubscriptions = hasSubscriptionsTable(db, error);
        if (!hasSubscriptions) return false;
        const bool converting = !*hasPaidWith || *hasOldRows;
        replayed = ((*hasSubscriptions && !converting) ||
                    backUpBeforeUpgrade(db, kSchemaVersion, error)) &&
                   (converting ? inTransaction(db, error, convert) : replay());
    } else {
        return fail(error, QStringLiteral("Saved data is from a newer version."));
    }
    if (!replayed) return false;
    model = saved;
    loaded_ = true;
    if (error) error->clear();
    return true;
}

bool BudgetStore::save(const BudgetModel &model, QString *error) {
    if (!loaded_) {
        return fail(error, QStringLiteral(
                               "Saved data could not be loaded, so changes are not being saved."));
    }
    QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
    if (!ensureOpen(db, error)) return false;
    const bool saved = inTransaction(db, error, [&] { return writeAll(db, model, error); });
    if (saved && error) error->clear();
    return saved;
}
