#include "storage/sqlite/migrations/MigrationRunner.h"

#include <QSqlRecord>

namespace fincept {

void register_migration_v071() {
    static bool done = false;
    if (done)
        return;
    done = true;
    MigrationRunner::register_migration({71, "paper_order_origin", [](QSqlDatabase& db) {
        if (!db.tables().contains("pt_orders"))
            return Result<void>::ok();
        // Existing orders have no verified origin or common decision.
        const auto schema = db.record("pt_orders");
        for (const auto& column : QStringList{"origin", "decision_json"}) {
            QSqlQuery q(db);
            if (!schema.contains(column) && !q.exec("ALTER TABLE pt_orders ADD COLUMN " + column + " TEXT"))
                return Result<void>::err(q.lastError().text().toStdString());
        }
        return Result<void>::ok();
    }});
}

} // namespace fincept
