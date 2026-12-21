#include "storage/sqlite/migrations/MigrationRunner.h"

namespace fincept {

void register_migration_v070() {
    static bool done = false;
    if (done)
        return;
    done = true;
    MigrationRunner::register_migration({70, "forward_ledger", [](QSqlDatabase& db) {
        QSqlQuery q(db);
        if (!q.exec("CREATE TABLE IF NOT EXISTS forward_ledger (id TEXT PRIMARY KEY, revision INTEGER NOT NULL, "
                    "payload BLOB NOT NULL, checksum BLOB NOT NULL)"))
            return Result<void>::err(q.lastError().text().toStdString());
        return Result<void>::ok();
    }});
}

} // namespace fincept
