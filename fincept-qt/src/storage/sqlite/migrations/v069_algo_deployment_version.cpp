#include "storage/sqlite/migrations/MigrationRunner.h"

#include <QMap>

namespace fincept {

void register_migration_v069() {
    static bool done = false;
    if (done)
        return;
    done = true;
    MigrationRunner::register_migration({69, "algo_deployment_version", [](QSqlDatabase& db) {
        // NULL means a legacy deployment. Never claim today's library definition
        // is the one that was submitted before version capture existed.
        const QMap<QString, QString> columns{{"algo_deployments", "version_json"},
                                             {"algo_strategies", "input_rules_json"}};
        for (auto it = columns.cbegin(); it != columns.cend(); ++it) {
            if (!db.tables().contains(it.key()))
                continue;
            QSqlQuery q(db);
            if (!q.exec(QStringLiteral("PRAGMA table_info(%1)").arg(it.key())))
                return Result<void>::err(q.lastError().text().toStdString());
            bool found = false;
            while (q.next())
                found |= q.value(1).toString().compare(it.value(), Qt::CaseInsensitive) == 0;
            if (!found && !q.exec(QStringLiteral("ALTER TABLE %1 ADD COLUMN %2 TEXT").arg(it.key(), it.value())))
                return Result<void>::err(q.lastError().text().toStdString());
        }
        return Result<void>::ok();
    }});
}

} // namespace fincept
