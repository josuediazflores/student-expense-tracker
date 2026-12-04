#include "BudgetStore.h"

#include "BudgetModel.h"
#include "DecimalCents.h"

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
    QSqlQuery columns(db);
    if (!columns.exec(QStringLiteral("PRAGMA table_info(fixed_bills)")))
        return fail(error, columns.lastError().text());
    while (columns.next())
        if (columns.value(1).toString() == QLatin1String("due_day")) return true;
    return run(db, QStringLiteral("ALTER TABLE fixed_bills ADD COLUMN due_day INTEGER"), error);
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

bool readExpenses(QSqlDatabase &db, BudgetModel &model, QString *error) {
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral(
            "SELECT amount_dollars, date, category, tags, name, note FROM expenses"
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
        QString modelError;
        if (!model.addExpense(query.value(0).toString(), parseDate(query.value(1)),
                              query.value(2).toString(), tags, query.value(4).toString(),
                              query.value(5).toString(), &modelError))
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
            "INSERT INTO expenses(position, amount_dollars, date, category, tags, name, note)"
            " VALUES(?, ?, ?, ?, ?, ?, ?)")))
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

// Every save drops the old key: once folded into the plan it would only fold again.
bool deleteOldMonthlyBudget(QSqlDatabase &db, QString *error) {
    QSqlQuery setting(db);
    if (!setting.prepare(QStringLiteral("DELETE FROM app_settings WHERE key = ?")))
        return fail(error, setting.lastError().text());
    setting.bindValue(0, kMonthlyBudgetKey);
    return setting.exec() || fail(error, setting.lastError().text());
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

    // Replay into a fresh model so a rejected row leaves the caller's model untouched.
    BudgetModel saved;
    std::optional<qint64> oldMonthlyBudget;
    const auto replay = [&] {
        return ensureIncomeTables(db, error) && readBudgets(db, saved, error) &&
               readExpenses(db, saved, error) &&
               readOldMonthlyBudget(db, oldMonthlyBudget, error) &&
               readIncomePlan(db, saved, oldMonthlyBudget, error) &&
               readCategoryRules(db, saved, error) &&
               readDisabledBuiltInRules(db, saved, error);
    };
    bool replayed = false;
    if (*version == 0) {
        replayed = createSchema(db, error) && replay();
    } else if (*version > 0 && *version < kSchemaVersion) {
        // The upgrade commits only if every row is accepted; otherwise the file keeps its
        // old version, and the backup taken first is the way back either way.
        const int from = *version;
        replayed = backUpBeforeUpgrade(db, from, error) && inTransaction(db, error, [&] {
            return upgradeSchema(db, from, error) && replay();
        });
    } else if (*version == kSchemaVersion) {
        replayed = replay();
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
    const bool saved = inTransaction(db, error, [&] {
        return run(db, QStringLiteral("DELETE FROM budgets"), error) &&
               run(db, QStringLiteral("DELETE FROM expenses"), error) &&
               writeBudgets(db, model.budgets(), error) &&
               writeExpenses(db, model.expenses(), error) &&
               writeIncomePlan(db, model.incomePlan(), error) &&
               writeCategoryRules(db, model, error) &&
               deleteOldMonthlyBudget(db, error);
    });
    if (saved && error) error->clear();
    return saved;
}
