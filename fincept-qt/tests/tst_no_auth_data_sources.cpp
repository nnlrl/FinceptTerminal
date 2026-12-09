#include "no_auth/data_sources/DataSources.h"
#include "storage/secure/SecureStorage.h"
#include "storage/sqlite/Database.h"
#include "storage/sqlite/migrations/MigrationRunner.h"

#include <QHash>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

using namespace fincept;
using namespace fincept::no_auth::data_sources;

namespace {

class TestCredentials final : public ISecretBackend {
  public:
    SecretRead read(const QString& key) override {
        return keys.contains(key) ? SecretRead::found_value(keys.value(key)) : SecretRead::not_found();
    }
    Result<void> write(const QString& key, const QString& value) override {
        keys.insert(key, value);
        return Result<void>::ok();
    }
    Result<void> erase(const QString& key) override {
        keys.remove(key);
        return Result<void>::ok();
    }
    Result<void> erase_all() override {
        keys.clear();
        return Result<void>::ok();
    }

  private:
    QHash<QString, QString> keys;
};

} // namespace

std::unique_ptr<ISecretBackend> fincept::make_default_secret_backend() {
    return std::make_unique<TestCredentials>();
}

class NoAuthDataSourcesTest final : public QObject {
    Q_OBJECT

    QTemporaryDir directory_;

  private slots:
    void initTestCase() { register_migration_v001(); }

    void selected_market_and_credential_resolve_on_the_next_request() {
        QVERIFY(directory_.isValid());
        auto& db = Database::instance();
        const auto open = [&] { return db.open(directory_.filePath(QStringLiteral("settings.sqlite"))); };
        auto opened = open();
        QVERIFY2(opened.is_ok(), opened.is_ok() ? "" : opened.error().c_str());

        int requests = 0;
        bool fail = false;
        const placeholder::LiveFn fetch = [&](const QString& key, const QObject*, placeholder::Reply reply) {
            ++requests;
            if (fail)
                reply(placeholder::request_error(QStringLiteral("Recorded upstream failure")));
            else
                reply(QJsonDocument(QJsonObject{{"success", true}, {"data", QJsonObject{{"key", key}}}}));
        };
        const Dataset us{"test.calendar", "Calendar", "Calendar", "us", "US", "public",
                         {{"public", "Public", {}, {}, fetch},
                          {"keyed", "Keyed", "TEST_MARKET_KEY", {}, fetch},
                          {"paid", "Paid", {}, "Paid access only", {}}}};
        const Dataset china{"test.calendar", "Calendar", "Calendar", "cn", "China", "china",
                            {{"china", "China", {}, {}, fetch}}};
        install_catalog({us, china});

        QJsonObject envelope;
        const auto request = [&](const QString& key) {
            envelope = {};
            placeholder::answer(us.id, key, this, [&](const QJsonDocument& result) { envelope = result.object(); });
        };
        const auto source = [&] { return envelope.value("meta").toObject().value("source").toString(); };

        request("/calendar");
        QTRY_COMPARE(source(), QStringLiteral("public"));
        QCOMPARE(requests, 1);
        QVERIFY(select_source(us, QStringLiteral("keyed")).is_ok());
        db.shutdown();
        opened = open();
        QVERIFY2(opened.is_ok(), opened.is_ok() ? "" : opened.error().c_str());

        request("/calendar");
        QTRY_COMPARE(source(), QStringLiteral("keyed"));
        QCOMPARE(envelope.value("success"), QJsonValue(false));
        QCOMPARE(envelope.value("code").toString(), QStringLiteral("source_unavailable"));
        QVERIFY(envelope.value("message").toString().contains(QStringLiteral("Settings › Credentials")));
        QCOMPARE(requests, 1);

        request("/calendar?market=cn");
        QTRY_COMPARE(source(), QStringLiteral("china"));
        QCOMPARE(envelope.value("data").toObject().value("key").toString(), QStringLiteral("/calendar?market=cn"));
        QCOMPARE(requests, 2);

        QVERIFY(SecureStorage::instance().store(QStringLiteral("TEST_MARKET_KEY"), QStringLiteral("fixture")).is_ok());
        request("/calendar");
        QTRY_COMPARE(source(), QStringLiteral("keyed"));
        QCOMPARE(envelope.value("success"), QJsonValue(true));
        QCOMPARE(requests, 3);

        fail = true;
        request("/calendar");
        QTRY_COMPARE(envelope.value("code").toString(), QStringLiteral("source_error"));
        QCOMPARE(source_status(us.sources.at(1)).status, Status::Available);
        QCOMPARE(requests, 4);

        QVERIFY(select_source(us, QStringLiteral("paid")).is_ok());
        request("/calendar");
        QTRY_COMPARE(source(), QStringLiteral("paid"));
        QVERIFY(envelope.value("message").toString().contains(QStringLiteral("Paid access only")));
        QCOMPARE(requests, 4);
    }

    void streaming_source_requires_both_credentials() {
        const Source source{"iex-fixture", "IEX fixture", "TEST_IEX_ID", {}, {}, "TEST_IEX_SECRET", true};
        auto& storage = SecureStorage::instance();
        QCOMPARE(source_status(source).status, Status::MissingKey);
        QVERIFY(storage.store(QStringLiteral("TEST_IEX_ID"), QStringLiteral("fixture")).is_ok());
        QCOMPARE(source_status(source).status, Status::MissingKey);
        QVERIFY(storage.store(QStringLiteral("TEST_IEX_SECRET"), QStringLiteral("fixture")).is_ok());
        QCOMPARE(source_status(source).status, Status::Available);
    }

    void cleanup() {
        placeholder::register_live(QStringLiteral("test.calendar"), {});
        SecureStorage::instance().set_backend_for_testing(nullptr);
        Database::instance().shutdown();
    }
};

QTEST_GUILESS_MAIN(NoAuthDataSourcesTest)
#include "tst_no_auth_data_sources.moc"
