// Manual UI cross-check in an isolated profile (light/dark, 12/18 px, normal/narrow):
// Repeat the example below with cash tracking on. Check the correction preview,
// transaction filters and tax lots. Negative fees and invalid FX must explain
// why the row wasn't saved. Reopen in English and check the same balances.
#include "services/portfolio/PortfolioLots.h"
#include "services/portfolio/PortfolioTxnLabels.h"
#include "storage/repositories/PortfolioRepository.h"
#include "storage/sqlite/Database.h"
#include "storage/sync/SyncOutbox.h"

#include <QTemporaryDir>
#include <QTranslator>
#include <QtTest>

namespace fincept {
void register_migration_v006();
void register_migration_v022();
void register_migration_v055();
} // namespace fincept

using namespace fincept;

class TestPortfolioLedger : public QObject {
    Q_OBJECT

  private slots:
    void corrected_transaction_survives_language_change() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("ledger.db");
        register_migration_v006();
        register_migration_v022();
        register_migration_v055();
        auto& db = Database::instance();
        SyncOutbox::ApplyGuard no_sync;
        QTranslator zh;
        QVERIFY(zh.load(FINCEPT_ZH_QM));
        QVERIFY(qApp->installTranslator(&zh));
        QVERIFY(db.open(path).is_ok());
        auto& repo = PortfolioRepository::instance();
        const auto created = repo.create_portfolio("研究 BUY", "Test", "EUR");
        QVERIFY(created.is_ok());
        const auto id = created.value();
        QVERIFY(repo.update_portfolio_settings(id, {}, std::nullopt, true, "FIFO", 365).is_ok());
        QVERIFY(repo.add_transaction(id, "", "DEPOSIT", 1000, 1, "2025-01-01").is_ok());
        const auto buy = repo.add_transaction(id, "SAP.DE", "BUY", 10, 25, "2025-01-02");
        QVERIFY(buy.is_ok());
        QVERIFY(repo.update_transaction_costs(buy.value(), 2, 1, "EUR", 1).is_ok());
        QVERIFY(repo.add_transaction(id, "SAP.DE", "SELL", 3, 30, "2025-01-03").is_ok());
        QVERIFY(repo.add_transaction(id, "", "WITHDRAWAL", 100, 1, "2025-01-04").is_ok());
        QVERIFY(repo.update_transaction(buy.value(), 10, 20, "2025-01-02", "BUY 更正").is_ok());
        const auto before = repo.get_transactions(id);
        QVERIFY(before.is_ok());
        QCOMPARE(before.value().size(), 4);
        QCOMPARE(portfolio::txn::label(before.value().front().transaction_type), QStringLiteral("出金"));
        QCOMPARE(portfolio::txn::label("Unmapped"), QStringLiteral("Unmapped"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::TradeCostsBox", "Fees must be 0 or more."),
                 QStringLiteral("费用不能为负数。"));
        db.close();
        QVERIFY(qApp->removeTranslator(&zh));
        QVERIFY(db.open(path).is_ok());
        const auto book = repo.get_portfolio(id);
        QVERIFY(book.is_ok());
        QCOMPARE(book.value().currency, "EUR");
        QCOMPARE(book.value().name, "研究 BUY");
        const auto rows = repo.get_transactions(id);
        QVERIFY(rows.is_ok());
        QCOMPARE(rows.value().size(), 4);
        QCOMPARE(portfolio::txn::label(rows.value().front().transaction_type), "WITHDRAWAL");
        const auto& corrected = rows.value().at(2);
        QCOMPARE(corrected.transaction_type, "BUY");
        QCOMPARE(corrected.currency, "EUR");
        QCOMPARE(corrected.notes, "BUY 更正");
        QCOMPARE(corrected.total_value, 200.);
        portfolio::LedgerOptions opts;
        opts.base_currency = book.value().currency;
        opts.track_cash = book.value().track_cash;
        const auto replay = portfolio::replay_ledger(rows.value(), opts);
        QCOMPARE(replay.positions.value("SAP.DE").quantity, 7.);
        QCOMPARE(replay.fees_base, 2.);
        QCOMPARE(replay.taxes_base, 1.);
        QCOMPARE(replay.cash.value("EUR"), 787.); // 1000 − 203 + 90 − 100
        QCOMPARE(replay.realized_base, 29.1);     // 90 − 3 × 20.30
    }

    void cleanup() { Database::instance().close(); }
};

QTEST_GUILESS_MAIN(TestPortfolioLedger)
#include "tst_portfolio_ledger.moc"
