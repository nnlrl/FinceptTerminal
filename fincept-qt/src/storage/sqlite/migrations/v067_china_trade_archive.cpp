#include "storage/sqlite/migrations/MigrationRunner.h"

namespace fincept {

namespace {

Result<void> apply_china_trade_archive(QSqlDatabase& db) {
    QSqlQuery q(db);
    if (!q.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS china_trade_archive ("
                               "symbol TEXT NOT NULL, session_date TEXT NOT NULL, trades BLOB NOT NULL, "
                               "PRIMARY KEY (symbol, session_date)) WITHOUT ROWID")) ||
        !q.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_china_trade_archive_date "
                               "ON china_trade_archive(session_date)"))) {
        return Result<void>::err(q.lastError().text().toStdString());
    }
    return Result<void>::ok();
}

} // namespace

void register_migration_v067() {
    static const bool registered = [] {
        MigrationRunner::register_migration({67, "china_trade_archive", apply_china_trade_archive});
        return true;
    }();
    Q_UNUSED(registered);
}

} // namespace fincept
