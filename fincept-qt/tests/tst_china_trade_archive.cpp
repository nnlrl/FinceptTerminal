#include "services/equity_market_data/ChinaTradeArchiveScheduler.h"
#include "storage/ChinaTradeArchive.h"
#include "storage/sqlite/Database.h"
#include "storage/sqlite/migrations/MigrationRunner.h"

#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>

using namespace fincept;
using namespace fincept::storage;
using namespace fincept::services::equity;

class TstChinaTradeArchive : public QObject {
    Q_OBJECT

  private slots:
    void initTestCase();
    void survives_upgrade_and_reopen();
    void archives_only_verified_today_and_throttles_requests();
    void after_close_start_prunes_and_skips_existing_snapshots();
    void retries_verified_snapshot_locally_data();
    void retries_verified_snapshot_locally();
    void holidays_do_not_fetch_and_shutdown_drops_callbacks();
};

void TstChinaTradeArchive::initTestCase() {
    QCoreApplication::setOrganizationName(QStringLiteral("FinceptTests"));
    QCoreApplication::setApplicationName(QStringLiteral("tst_china_trade_archive"));
}

void TstChinaTradeArchive::survives_upgrade_and_reopen() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("test.db"));
    auto& db = Database::instance();
    register_migration_v066();
    QVERIFY(db.open(path).is_ok());
    QVERIFY(db.exec(QStringLiteral("INSERT INTO note_boards (name) VALUES ('Keep me')")).is_ok());
    db.close();

    register_migration_v067();
    const auto migrated = db.open(path);
    QVERIFY2(migrated.is_ok(), migrated.is_ok() ? "" : migrated.error().c_str());
    auto boards = db.execute(QStringLiteral("SELECT name FROM note_boards"));
    QVERIFY(boards.is_ok());
    QVERIFY(boards.value().next());
    QCOMPARE(boards.value().value(0).toString(), QStringLiteral("Keep me"));
    boards.value().finish();

    const auto symbol = QStringLiteral("600519.SS");
    const auto date = QDate(2026, 12, 9);
    trading::TradeData first{"first", symbol, "buy", 1428.25, 1, 142825, 1796799600000, "Eastmoney", {}};
    trading::TradeData second{"second", symbol, "sell", 1428.25, 2, 285650, first.timestamp, "Eastmoney", {}};
    const auto saved = ChinaTradeArchive::save(symbol, date, {first, second});
    QVERIFY2(saved.is_ok(), saved.is_ok() ? "" : saved.error().c_str());
    db.close();
    QVERIFY(db.open(path).is_ok());

    const auto loaded = ChinaTradeArchive::load(symbol, date);
    QVERIFY(loaded.is_ok());
    QVERIFY(loaded.value().has_value());
    const auto& rows = *loaded.value();
    QCOMPARE(rows.size(), 2);
    QCOMPARE(rows[0].id, first.id);
    QCOMPARE(rows[1].id, second.id);
    QCOMPARE(rows[1].timestamp, second.timestamp);
    QCOMPARE(rows[1].price, second.price);
    QCOMPARE(rows[1].side, second.side);
    QCOMPARE(rows[1].amount, second.amount);
    QCOMPARE(rows[1].source, second.source);
    QCOMPARE(rows[1].symbol, symbol);
    db.close();
}

void TstChinaTradeArchive::archives_only_verified_today_and_throttles_requests() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    auto& db = Database::instance();
    const auto opened = db.open(dir.filePath(QStringLiteral("scheduler.db")));
    QVERIFY2(opened.is_ok(), opened.is_ok() ? "" : opened.error().c_str());

    const auto sz = QStringLiteral("000001.SZ");
    const auto sh = QStringLiteral("600519.SS");
    const auto third = QStringLiteral("600000.SS");
    const QDate archive_date(2026, 12, 10);
    QDateTime now(archive_date, QTime(14, 59, 59), QTimeZone("Asia/Shanghai"));
    QStringList requested;
    ChinaArchiveCompletion respond;
    ChinaTradeArchiveScheduler scheduler([&] { return Result<QStringList>::ok({sz, sh, sz, third}); },
                                         [&](const QString& symbol, QDate date, auto reply) {
                                             QCOMPARE(date, archive_date);
                                             requested.append(symbol);
                                             respond = std::move(reply);
                                         },
                                         nullptr, [&] { return now; });
    scheduler.start();
    QVERIFY(requested.empty());
    now = now.addSecs(1801);
    scheduler.check();
    QVERIFY(requested.empty());
    now = now.addSecs(60);
    scheduler.check();
    QCOMPARE(requested, QStringList({sz}));
    now = now.addSecs(120);
    scheduler.check();
    QCOMPARE(requested, QStringList({sz}));

    auto reply = std::move(respond);
    reply(Result<VerifiedChinaTradeSession>::ok({archive_date.addDays(-1), {}}));
    scheduler.check();
    QCOMPARE(requested, QStringList({sz}));
    now = now.addSecs(2);
    scheduler.check();
    QCOMPARE(requested, QStringList({sz, sh}));
    reply = std::move(respond);
    reply(Result<VerifiedChinaTradeSession>::err("Provider could not establish coverage"));
    now = now.addSecs(2);
    scheduler.check();
    QCOMPARE(requested, QStringList({sz, sh, third}));

    const qint64 trade_time = QDateTime(archive_date, QTime(15, 0), QTimeZone("Asia/Shanghai")).toMSecsSinceEpoch();
    trading::TradeData trade{"closing", third, "neutral", 12.32, 100, 123200, trade_time, "Eastmoney", {}};
    reply = std::move(respond);
    reply(Result<VerifiedChinaTradeSession>::ok({archive_date, {trade}}));
    const auto saved = ChinaTradeArchive::load(third, archive_date);
    QVERIFY(saved.is_ok() && saved.value().has_value());
    QCOMPARE(saved.value()->front().id, trade.id);
    for (const auto& symbol : {sz, sh}) {
        const auto missing = ChinaTradeArchive::load(symbol, archive_date);
        QVERIFY(missing.is_ok() && !missing.value().has_value());
    }
    const auto skipped = ChinaTradeArchive::load(third, archive_date.addDays(-1));
    QVERIFY(skipped.is_ok() && !skipped.value().has_value());
    scheduler.check();
    QCOMPARE(requested, QStringList({sz, sh, third}));
    now.setTime(QTime(16, 15));
    scheduler.check();
    QCOMPARE(requested, QStringList({sz, sh, third, sz}));
    reply = std::move(respond);
    reply(Result<VerifiedChinaTradeSession>::err("Still unavailable"));
    now = now.addSecs(2);
    scheduler.check();
    QCOMPARE(requested, QStringList({sz, sh, third, sz, sh}));
    reply = std::move(respond);
    reply(Result<VerifiedChinaTradeSession>::err("Still unavailable"));
    now = now.addSecs(60);
    scheduler.check();
    QCOMPARE(requested.size(), 5);
    scheduler.stop();
    db.close();
}

void TstChinaTradeArchive::after_close_start_prunes_and_skips_existing_snapshots() {
    QTemporaryDir dir;
    auto& db = Database::instance();
    QVERIFY(db.open(dir.filePath(QStringLiteral("retention.db"))).is_ok());
    const QString sh = QStringLiteral("600519.SS");
    const QString sz = QStringLiteral("000001.SZ");
    const QDate today(2026, 12, 10);
    const QDate boundary(2025, 12, 10);
    const QDate too_old(2025, 12, 9);
    QVERIFY(ChinaTradeArchive::save(sh, today, {}).is_ok());
    QVERIFY(ChinaTradeArchive::save(sh, boundary, {}).is_ok());
    QVERIFY(ChinaTradeArchive::save(sh, too_old, {}).is_ok());
    QVERIFY(ChinaTradeArchive::save(sz, boundary, {}).is_ok());

    QDateTime now(today, QTime(16, 0), QTimeZone("Asia/Shanghai"));
    QStringList requested;
    int watchlist_attempts = 0;
    ChinaTradeArchiveScheduler scheduler([&] {
                                             if (++watchlist_attempts == 1)
                                                 return Result<QStringList>::err("Watchlists temporarily unavailable");
                                             return Result<QStringList>::ok({sh, sz, sz});
                                         },
                                         [&](const QString& symbol, QDate date, auto reply) {
                                             QCOMPARE(date, today);
                                             requested.append(symbol);
                                             reply(Result<VerifiedChinaTradeSession>::ok({date, {}}));
                                         },
                                         nullptr, [&] { return now; });
    scheduler.start();
    QVERIFY(requested.isEmpty());
    now = now.addSecs(60);
    scheduler.check();
    QCOMPARE(requested, QStringList({sz}));
    now = now.addSecs(60);
    scheduler.check();
    QCOMPARE(requested, QStringList({sz}));
    QCOMPARE(watchlist_attempts, 2);
    const auto dates = ChinaTradeArchive::dates(sh, too_old, today);
    QVERIFY(dates.is_ok());
    QCOMPARE(dates.value(), QSet<QDate>({today, boundary}));
    const auto gap = ChinaTradeArchive::load(sh, too_old);
    QVERIFY(gap.is_ok() && !gap.value().has_value());
    const auto empty_session = ChinaTradeArchive::load(sz, today);
    QVERIFY(empty_session.is_ok() && empty_session.value().has_value() && empty_session.value()->isEmpty());
    scheduler.stop();
    db.close();
}

void TstChinaTradeArchive::retries_verified_snapshot_locally_data() {
    QTest::addColumn<bool>("next_day");
    QTest::newRow("same Shanghai date") << false;
    QTest::newRow("next Shanghai date") << true;
}

void TstChinaTradeArchive::retries_verified_snapshot_locally() {
    QFETCH(bool, next_day);
    register_migration_v067();
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath(QStringLiteral("storage-retry.db"));
    auto& db = Database::instance();
    QVERIFY(db.open(path).is_ok());

    const QString symbol = QStringLiteral("600519.SS");
    const QDate date(2026, 12, 10);
    const QTimeZone shanghai("Asia/Shanghai");
    QDateTime now(date, next_day ? QTime(23, 59) : QTime(16, 0), shanghai);
    const auto timestamp = QDateTime(date, QTime(15, 0), shanghai).toMSecsSinceEpoch();
    const trading::TradeData print{"closing", symbol, "buy", 12.32, 2, 2464, timestamp, "TongDaXin", {}};
    int requests = 0;
    ChinaArchiveCompletion respond;
    ChinaTradeArchiveScheduler scheduler([&] { return Result<QStringList>::ok({symbol}); },
                                         [&](const QString&, QDate, auto reply) {
                                             ++requests;
                                             respond = std::move(reply);
                                         },
                                         nullptr, [&] { return now; });
    scheduler.start();
    QCOMPARE(requests, 1);

    db.close();
    respond(Result<VerifiedChinaTradeSession>::ok({date, {print}}));
    QVERIFY(db.open(path).is_ok());
    now = now.addSecs(59);
    scheduler.check();
    auto saved = ChinaTradeArchive::load(symbol, date);
    QVERIFY(saved.is_ok() && !saved.value().has_value());

    now = now.addSecs(1);
    scheduler.check();
    saved = ChinaTradeArchive::load(symbol, date);
    QVERIFY(saved.is_ok());
    QCOMPARE(saved.value().has_value(), !next_day);
    if (!next_day) {
        QCOMPARE(saved.value()->size(), 1);
        QCOMPARE(saved.value()->front().id, print.id);
    } else {
        now.setTime(QTime(16, 0));
        scheduler.check();
        const auto yesterday = ChinaTradeArchive::load(symbol, date);
        QVERIFY(yesterday.is_ok() && !yesterday.value().has_value());
    }
    QCOMPARE(requests, next_day ? 2 : 1);
    scheduler.stop();
    db.close();
}

void TstChinaTradeArchive::holidays_do_not_fetch_and_shutdown_drops_callbacks() {
    QTemporaryDir dir;
    auto& db = Database::instance();
    QVERIFY(db.open(dir.filePath(QStringLiteral("closed.db"))).is_ok());
    const QString symbol = QStringLiteral("600519.SS");
    const QTimeZone shanghai("Asia/Shanghai");
    QDateTime now(QDate(2025, 10, 8), QTime(16, 0), shanghai);
    int requests = 0;
    ChinaArchiveCompletion respond;
    ChinaTradeArchiveScheduler scheduler([&] { return Result<QStringList>::ok({symbol}); },
                                         [&](const QString&, QDate, auto reply) {
                                             ++requests;
                                             respond = std::move(reply);
                                         },
                                         nullptr, [&] { return now; });
    scheduler.start();
    QCOMPARE(requests, 0);
    now = QDateTime(QDate(2025, 10, 9), QTime(16, 0), shanghai);
    scheduler.check();
    QCOMPARE(requests, 1);
    scheduler.stop();
    respond(Result<VerifiedChinaTradeSession>::ok({now.date(), {}}));
    const auto missing = ChinaTradeArchive::load(symbol, now.date());
    QVERIFY(missing.is_ok() && !missing.value().has_value());

    now = QDateTime(QDate(2028, 2, 8), QTime(16, 0), shanghai);
    scheduler.start();
    QCOMPARE(requests, 1);
    QCOMPARE(china_archive_day(now.date(), now), ChinaArchiveDay::UnknownCalendar);
    scheduler.stop();
    db.close();
}

QTEST_GUILESS_MAIN(TstChinaTradeArchive)
#include "tst_china_trade_archive.moc"
