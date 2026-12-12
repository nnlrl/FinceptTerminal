#include "config/NautilusDataCredentials.h"
#include "services/market_data/SchwabOAuth.h"
#include "storage/secure/SecureStorage.h"

#include <QHash>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcessEnvironment>
#include <QTimer>
#include <QUrlQuery>
#include <QtTest/QTest>

#include <cstring>

using namespace fincept;

namespace {

class MemorySecrets final : public ISecretBackend {
  public:
    SecretRead read(const QString& key) override {
        return values_.contains(key) ? SecretRead::found_value(values_.value(key)) : SecretRead::not_found();
    }
    Result<void> write(const QString& key, const QString& value) override {
        values_.insert(key, value);
        return Result<void>::ok();
    }
    Result<void> erase(const QString& key) override {
        values_.remove(key);
        return Result<void>::ok();
    }
    Result<void> erase_all() override {
        values_.clear();
        return Result<void>::ok();
    }

  private:
    QHash<QString, QString> values_;
};

class FixtureReply final : public QNetworkReply {
  public:
    FixtureReply(int status, QByteArray body, QObject* parent) : QNetworkReply(parent), body_(std::move(body)) {
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
        QTimer::singleShot(0, this, [this]() {
            setFinished(true);
            emit finished();
        });
    }
    void abort() override {}

  protected:
    qint64 readData(char* output, qint64 max_size) override {
        const auto size = qMin<qint64>(body_.size(), max_size);
        if (!size)
            return -1;
        std::memcpy(output, body_.constData(), static_cast<std::size_t>(size));
        body_.remove(0, size);
        return size;
    }

  private:
    QByteArray body_;
};

class FixtureNetwork final : public QNetworkAccessManager {
  public:
    int calls = 0;
    int status = 200;
    QByteArray answer;
    QByteArray form;
    QNetworkRequest request;
    Operation operation = UnknownOperation;

  protected:
    QNetworkReply* createRequest(Operation method, const QNetworkRequest& value, QIODevice* body) override {
        ++calls;
        operation = method;
        request = value;
        form = body->readAll();
        return new FixtureReply(status, answer, this);
    }
};

} // namespace

std::unique_ptr<ISecretBackend> fincept::make_default_secret_backend() {
    return std::make_unique<MemorySecrets>();
}

class TestSchwabOAuth : public QObject {
    Q_OBJECT

  private slots:
    void callback_state_is_checked_and_session_refreshes_once_for_parallel_callers() {
        using namespace nautilus_data;
        auto& secure = SecureStorage::instance();
        secure.set_backend_for_testing(std::make_unique<MemorySecrets>());
        QVERIFY(secure.store(QLatin1String(kSchwabKey), QStringLiteral("fixture-key")).is_ok());
        QVERIFY(secure.store(QLatin1String(kSchwabSecret), QStringLiteral("fixture-secret")).is_ok());
        FixtureNetwork network;
        schwab::OAuth auth(network);
        QProcessEnvironment settings;
        auth.add_to_environment(settings, true);
        QCOMPARE(settings.value(QLatin1String(kSchwabStatus)), QStringLiteral("login_required"));
        QVERIFY(settings.value(QLatin1String(kSchwabAccessToken)).isEmpty());
        QVERIFY(auth.begin(QStringLiteral("https://example.test/oauth")).url.isEmpty());

        const auto attempt = auth.begin(QStringLiteral("https://127.0.0.1:8412/callback"));
        QVERIFY(!attempt.url.isEmpty());
        QCOMPARE(attempt.url.host(), QStringLiteral("api.schwabapi.com"));
        const QUrlQuery query(attempt.url);
        QCOMPARE(query.queryItemValue(QStringLiteral("state")), attempt.state);
        QVERIFY(!attempt.url.toString().contains(QStringLiteral("fixture-secret")));

        QString code;
        auto rejected = [&](QString error, QString) { code = std::move(error); };
        auth.complete(attempt, QStringLiteral("https://127.0.0.1:8412/callback?code=x&state=bad"), rejected);
        QCOMPARE(code, QStringLiteral("authorization_invalid"));
        auth.complete(attempt, QStringLiteral("https://localhost:8412/callback?code=x&state=") + attempt.state, rejected);
        QCOMPARE(code, QStringLiteral("authorization_invalid"));
        QCOMPARE(network.calls, 0);

        bool completed = false;
        auto succeeded = [&](const QString& error, const QString&) {
            QCOMPARE(error, QString{});
            completed = true;
        };
        network.answer = R"({"access_token":"access-a","refresh_token":"refresh-a","token_type":"Bearer","expires_in":1800})";
        auth.complete(attempt, QStringLiteral("https://127.0.0.1:8412/callback?code=abc%2Bdef&state=") + attempt.state, succeeded);
        QTRY_VERIFY(completed);
        QCOMPARE(network.calls, 1);
        QCOMPARE(network.operation, QNetworkAccessManager::PostOperation);
        QCOMPARE(network.request.url(), QUrl(QStringLiteral("https://api.schwabapi.com/v1/oauth/token")));
        QCOMPARE(network.request.attribute(QNetworkRequest::RedirectPolicyAttribute).toInt(),
                 static_cast<int>(QNetworkRequest::ManualRedirectPolicy));
        QVERIFY(network.form.contains("grant_type=authorization_code&code=abc%2Bdef"));
        QVERIFY(network.form.contains("redirect_uri=https%3A%2F%2F127.0.0.1%3A8412%2Fcallback"));

        QProcessEnvironment list_env;
        auth.add_to_environment(list_env, false);
        QCOMPARE(list_env.keys(), QStringList{QLatin1String(kSchwabStatus)});
        QCOMPARE(list_env.value(QLatin1String(kSchwabStatus)), QStringLiteral("available"));
        QProcessEnvironment ingest_env;
        auth.add_to_environment(ingest_env, true);
        QCOMPARE(ingest_env.value(QLatin1String(kSchwabAccessToken)), QStringLiteral("access-a"));
        QVERIFY(!ingest_env.contains(QLatin1String(kSchwabKey)));
        QVERIFY(!ingest_env.contains(QLatin1String(kSchwabSecret)));

        completed = false;
        bool second = false;
        network.answer = R"({"access_token":"access-b","refresh_token":"refresh-b","token_type":"Bearer","expires_in":1})";
        auth.refresh(succeeded);
        auth.refresh([&](const QString& error, const QString&) {
            QCOMPARE(error, QString{});
            second = true;
        });
        QTRY_VERIFY(completed && second);
        QCOMPARE(network.calls, 2);
        QCOMPARE(network.form, QByteArray("grant_type=refresh_token&refresh_token=refresh-a"));
        QProcessEnvironment stale_env;
        auth.add_to_environment(stale_env, true);
        QVERIFY(!stale_env.contains(QLatin1String(kSchwabAccessToken)));

        code.clear();
        network.status = 400;
        network.answer = R"({"error":"invalid_grant","error_description":"fixture-private-text"})";
        auth.refresh([&](QString error, const QString& message) {
            QVERIFY(!message.contains(QStringLiteral("fixture-private-text")));
            code = std::move(error);
        });
        QTRY_COMPARE(code, QStringLiteral("login_required"));
        QCOMPARE(network.form, QByteArray("grant_type=refresh_token&refresh_token=refresh-b"));
        QProcessEnvironment expired;
        auth.add_to_environment(expired, true);
        QCOMPARE(expired.value(QLatin1String(kSchwabStatus)), QStringLiteral("login_required"));
        QVERIFY(!expired.contains(QLatin1String(kSchwabAccessToken)));
    }
};

QTEST_GUILESS_MAIN(TestSchwabOAuth)
#include "tst_schwab_oauth.moc"
