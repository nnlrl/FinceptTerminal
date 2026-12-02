#include "auth/AuthManager.h"
#include "core/config/AppConfig.h"
#include "core/telemetry/ClientInfo.h"
#include "core/telemetry/UsageReporter.h"
#include "network/http/HttpClient.h"
#include "no_auth/Config.h"
#include "services/llm/LlmService.h"
#include "ui/theme/ThemeTokens.h"

#include <QNetworkProxy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest/QtTest>

// Keep the real HTTP transport while making the app's telemetry deterministic.
namespace fincept::telemetry {
void ClientInfo::apply_headers(QNetworkRequest& request) {
    request.setRawHeader("X-Fincept-Install", "test-install");
    request.setRawHeader("X-Fincept-Run", "test-run");
}

void UsageReporter::note_http_error(const QUrl&, int, int, const QString&) {}
} // namespace fincept::telemetry

namespace fincept::ui {
const ThemeTokens THEME_OBSIDIAN{};
}

// Isolate model discovery from unrelated account, chat and storage dependencies.
namespace fincept {
AppConfig::AppConfig() = default;
AppConfig& AppConfig::instance() {
    static AppConfig config;
    return config;
}
QString AppConfig::api_base_url() const {
    return QStringLiteral("http://configured.test");
}
} // namespace fincept
namespace fincept::auth {
AuthManager& AuthManager::instance() {
    qFatal("Unexpected account lookup in model discovery");
}
QString AuthManager::fincept_api_key() const {
    return {};
}
} // namespace fincept::auth
namespace fincept::ai_chat {
LlmService::LlmService() = default;
LlmService& LlmService::instance() {
    static LlmService service;
    return service;
}
QString parse_server_error_message(const QByteArray&) {
    return {};
}
} // namespace fincept::ai_chat

namespace {

using fincept::HttpClient;
using fincept::no_auth::kNoAuth;

constexpr auto kExpectedRejection = "no-auth build: Fincept API disabled";

struct HttpPolicyRequest {
    QByteArray method;
    QByteArray target;
    QByteArray headers;
};

// A loopback-only HTTP proxy lets Qt put the real destination host on the wire
// without DNS, TLS certificates, or any request leaving this process's machine.
class HttpPolicyProxy {
  public:
    bool start() {
        QObject::connect(&server_, &QTcpServer::newConnection, &server_, [this] {
            while (auto* socket = server_.nextPendingConnection()) {
                QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    const QByteArray request = socket->peek(socket->bytesAvailable());
                    const qsizetype end = request.indexOf("\r\n\r\n");
                    if (end < 0)
                        return;
                    const QByteArray headers = request.left(end).toLower();
                    const QByteArray length_header = "\r\ncontent-length:";
                    const qsizetype length_start = headers.indexOf(length_header);
                    if (length_start >= 0) {
                        const qsizetype value_start = length_start + length_header.size();
                        const qsizetype body_length = headers.mid(value_start).split('\r').front().toLongLong();
                        if (request.size() < end + 4 + body_length)
                            return;
                    }
                    const auto start_line = request.left(request.indexOf("\r\n")).split(' ');
                    seen.append({start_line.value(0), start_line.value(1), headers});
                    socket->readAll();
                    const auto redirect = redirects.value(seen.back().target);
                    if (redirect.first != 0) {
                        socket->write("HTTP/1.1 " + QByteArray::number(redirect.first) + " Redirect\r\nLocation: " +
                                      redirect.second + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                    } else {
                        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
                                      QByteArray::number(response_body.size()) + "\r\nConnection: close\r\n\r\n" +
                                      response_body);
                    }
                    socket->disconnectFromHost();
                });
            }
        });
        return server_.listen(QHostAddress::LocalHost);
    }

    quint16 port() const { return server_.serverPort(); }

    QList<HttpPolicyRequest> seen;
    QHash<QByteArray, QPair<int, QByteArray>> redirects;
    QByteArray response_body = "{}";

  private:
    QTcpServer server_;
};

struct HttpPolicyOutcome {
    int calls = 0;
    std::string error;
};

} // namespace

class TestNoAuthHttp : public QObject {
    Q_OBJECT

  private slots:
    void initTestCase();
    void cleanup();
    void rejects_before_sending();
    void search_omits_telemetry_identifiers();
    void redirects_recheck_the_outgoing_request_data();
    void redirects_recheck_the_outgoing_request();
    void checks_each_hop_of_a_relative_redirect();
    void model_discovery_checks_initial_url_and_redirects_data();
    void model_discovery_checks_initial_url_and_redirects();
    void model_discovery_accepts_loopback_and_other_vendor();

  private:
    HttpPolicyProxy proxy_;
};

void TestNoAuthHttp::initTestCase() {
    QVERIFY(proxy_.start());
    QNetworkProxy::setApplicationProxy({QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), proxy_.port()});
}

void TestNoAuthHttp::cleanup() {
    proxy_.seen.clear();
    proxy_.redirects.clear();
    proxy_.response_body = "{}";
    HttpClient::instance().set_base_url({});
}

void TestNoAuthHttp::rejects_before_sending() {
    auto& client = HttpClient::instance();
    client.set_base_url(QStringLiteral("http://api.fincept.in"));
    HttpPolicyOutcome result;
    QObject context;
    client.get(QStringLiteral("/health"), [&](auto reply) {
        ++result.calls;
        if (reply.is_err())
            result.error = reply.error();
    }, &context);

    QCOMPARE(result.calls, 0);
    QTRY_COMPARE(result.calls, 1);
    QCOMPARE(result.error, kNoAuth ? std::string(kExpectedRejection) : std::string());
    QCOMPARE(proxy_.seen.size(), kNoAuth ? 0 : 1);
}

void TestNoAuthHttp::search_omits_telemetry_identifiers() {
    auto& client = HttpClient::instance();
    client.set_base_url(QStringLiteral("http://api.fincept.in"));
    int calls = 0;
    QObject context;
    client.get(QStringLiteral("/market/search?q=BRK%2FB"), [&](auto reply) {
        QVERIFY(reply.is_ok());
        ++calls;
    }, &context);

    QTRY_COMPARE(calls, 1);
    QCOMPARE(proxy_.seen.size(), 1);
    const auto& request = proxy_.seen.front();
    QCOMPARE(request.target, QByteArray("http://api.fincept.in/market/search?q=BRK%2FB"));
    QCOMPARE(request.headers.contains("\r\nx-fincept-install:"), !kNoAuth);
    QCOMPARE(request.headers.contains("\r\nx-fincept-run:"), !kNoAuth);
}

void TestNoAuthHttp::redirects_recheck_the_outgoing_request_data() {
    QTest::addColumn<int>("redirect_status");
    QTest::addColumn<QByteArray>("location");
    QTest::addColumn<QByteArray>("outgoing_method");
    QTest::addColumn<bool>("allowed_on");

    const auto row = [](const char* name, int status, const char* target, const char* method, bool allowed_on) {
        QTest::newRow(name) << status << QByteArray(target) << QByteArray(method) << allowed_on;
    };
    row("302-converts-post-to-get", 302, "http://api.fincept.in/symbols/search", "GET", true);
    row("307-preserves-post", 307, "http://api.fincept.in/market/search", "POST", false);
    row("308-preserves-post", 308, "http://api.fincept.in/market/search", "POST", false);
    row("blocked-path-on-canonical-host", 302, "http://api.fincept.in/health", "GET", false);
    row("blocked-path-on-configured-host", 302, "http://configured.test/health", "GET", false);
    row("independent-host", 307, "http://other.test/health", "POST", true);
}

void TestNoAuthHttp::redirects_recheck_the_outgoing_request() {
    QFETCH(int, redirect_status);
    QFETCH(QByteArray, location);
    QFETCH(QByteArray, outgoing_method);
    QFETCH(bool, allowed_on);

    const QByteArray start = "http://independent.test/start";
    proxy_.redirects.insert(start, {redirect_status, location});
    auto& client = HttpClient::instance();
    client.set_base_url(QStringLiteral("http://configured.test"));
    HttpPolicyOutcome result;
    QObject context;
    client.post(QString::fromLatin1(start), {}, [&](auto reply) {
        ++result.calls;
        if (reply.is_err())
            result.error = reply.error();
    }, &context);

    QTRY_COMPARE(result.calls, 1);
    const bool allowed = !kNoAuth || allowed_on;
    QCOMPARE(result.error, allowed ? std::string() : std::string(kExpectedRejection));
    QCOMPARE(proxy_.seen.size(), allowed ? 2 : 1);
    QCOMPARE(proxy_.seen.front().method, QByteArray("POST"));
    QCOMPARE(proxy_.seen.front().target, start);
    if (allowed) {
        QCOMPARE(proxy_.seen.back().method, outgoing_method);
        QCOMPARE(proxy_.seen.back().target, location);
    }
}

void TestNoAuthHttp::checks_each_hop_of_a_relative_redirect() {
    proxy_.redirects.insert("http://api.fincept.in/symbols/search", {302, "/market/search?q=AAPL"});
    proxy_.redirects.insert("http://api.fincept.in/market/search?q=AAPL", {302, "/health"});
    auto& client = HttpClient::instance();
    client.set_base_url(QStringLiteral("http://api.fincept.in"));
    HttpPolicyOutcome result;
    QObject context;
    client.get_raw(QStringLiteral("/symbols/search"), [&](auto reply) {
        ++result.calls;
        if (reply.is_err())
            result.error = reply.error();
    }, &context);

    QTRY_COMPARE(result.calls, 1);
    QCOMPARE(result.error, kNoAuth ? std::string(kExpectedRejection) : std::string());
    QCOMPARE(proxy_.seen.size(), kNoAuth ? 2 : 3);
    QCOMPARE(proxy_.seen.at(1).method, QByteArray("GET"));
    QCOMPARE(proxy_.seen.at(1).target, QByteArray("http://api.fincept.in/market/search?q=AAPL"));
}

void TestNoAuthHttp::model_discovery_checks_initial_url_and_redirects_data() {
    QTest::addColumn<QString>("host");
    QTest::newRow("canonical-host") << QStringLiteral("http://api.fincept.in");
    QTest::newRow("configured-host") << QStringLiteral("http://configured.test");
}

void TestNoAuthHttp::model_discovery_checks_initial_url_and_redirects() {
    QFETCH(QString, host);
    using fincept::ai_chat::LlmService;
    auto& service = LlmService::instance();
    QSignalSpy replies(&service, &LlmService::models_fetched);
    service.fetch_models(QStringLiteral("openai"), {}, host);
    QTRY_COMPARE(replies.size(), 1);
    QCOMPARE(proxy_.seen.size(), kNoAuth ? 0 : 1);
    if (kNoAuth)
        QCOMPARE(replies.front().at(2).toString(), QString::fromLatin1(kExpectedRejection));

    proxy_.seen.clear();
    const QByteArray start = "http://independent.test/v1/models";
    const QByteArray allowed = "http://other.test/models";
    proxy_.redirects.insert(start, {302, allowed});
    proxy_.redirects.insert(allowed, {302, host.toLatin1() + "/v1/models"});
    service.fetch_models(QStringLiteral("openai"), {}, QString::fromLatin1(start));
    QTRY_COMPARE(replies.size(), 2);
    QCOMPARE(proxy_.seen.size(), kNoAuth ? 2 : 3);
    QCOMPARE(proxy_.seen.at(1).target, allowed);
    if (kNoAuth)
        QCOMPARE(replies.back().at(2).toString(), QString::fromLatin1(kExpectedRejection));
}

void TestNoAuthHttp::model_discovery_accepts_loopback_and_other_vendor() {
    using fincept::ai_chat::LlmService;
    auto& service = LlmService::instance();
    QSignalSpy replies(&service, &LlmService::models_fetched);
    proxy_.response_body = R"({"models":[{"name":"fixture:latest"}]})";
    service.fetch_models(QStringLiteral("ollama"), {}, QStringLiteral("http://127.0.0.1:%1").arg(proxy_.port()));
    QTRY_COMPARE(replies.size(), 1);
    QCOMPARE(replies.front().at(1).toStringList(), QStringList{QStringLiteral("fixture:latest")});
    QVERIFY(replies.front().at(2).toString().isEmpty());

    proxy_.response_body = R"({"data":[{"id":"fixture-model"}]})";
    proxy_.redirects.insert("http://independent.test/v1/models", {302, "http://other.test/models"});
    service.fetch_models(QStringLiteral("openai"), {}, QStringLiteral("http://independent.test"));
    QTRY_COMPARE(replies.size(), 2);
    QCOMPARE(replies.back().at(1).toStringList(), QStringList{QStringLiteral("fixture-model")});
    QVERIFY(replies.back().at(2).toString().isEmpty());
}

QTEST_GUILESS_MAIN(TestNoAuthHttp)
#include "tst_no_auth_http.moc"
