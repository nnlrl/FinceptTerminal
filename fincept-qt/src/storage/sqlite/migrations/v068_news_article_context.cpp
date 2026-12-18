// Never infer a feed grant from a publisher name or URL. Older rows remain
// original-only until a feed refresh supplies their identity. NULL detail_text
// means use the stored summary, whereas an empty string means no readable text.
#include "storage/sqlite/migrations/MigrationRunner.h"

#include <QSet>

namespace fincept {

void register_migration_v068() {
    static bool done = false;
    if (done)
        return;
    done = true;
    MigrationRunner::register_migration({68, "news_article_context", [](QSqlDatabase& db) {
        QSqlQuery query(db);
        if (!query.exec(QStringLiteral("PRAGMA table_info(news_articles)")))
            return Result<void>::err(query.lastError().text().toStdString());
        QSet<QString> columns;
        while (query.next())
            columns.insert(query.value(1).toString().toLower());
        if (columns.isEmpty())
            return Result<void>::ok(); // no v013 table in a partial schema

        for (const QString& column : {QStringLiteral("feed_id TEXT"), QStringLiteral("public_feed INTEGER DEFAULT 0"),
                                      QStringLiteral("detail_text TEXT")}) {
            if (!columns.contains(column.section(' ', 0, 0)) &&
                !query.exec(QStringLiteral("ALTER TABLE news_articles ADD COLUMN ") + column))
                return Result<void>::err(query.lastError().text().toStdString());
        }
        return Result<void>::ok();
    }});
}

} // namespace fincept
