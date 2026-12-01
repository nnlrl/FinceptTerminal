#include "no_auth/Config.h"
#include "no_auth/NetPolicy.h"

#include <QtTest/QtTest>

using fincept::no_auth::kNoAuth;
using fincept::no_auth::net::allows;

class TestNoAuthNetPolicy : public QObject {
    Q_OBJECT

  private slots:
    void outgoing_request_data();
    void outgoing_request();
};

void TestNoAuthNetPolicy::outgoing_request_data() {
    QTest::addColumn<QByteArray>("method");
    QTest::addColumn<QString>("url");
    QTest::addColumn<bool>("allowed_on");
    const auto row = [](const char* name, const char* method, const char* url, bool allowed_on) {
        QTest::newRow(name) << QByteArray(method) << QString::fromLatin1(url) << allowed_on;
    };
    row("symbol-search", "GET", "https://api.fincept.in/symbols/search?q=BRK%2FB&limit=10", true);
    row("market-search", "GET", "https://api.fincept.in/market/search?q=AAPL&market=US", true);
    row("non-search", "GET", "https://api.fincept.in/health", false);
    row("different-method", "POST", "https://api.fincept.in/market/search", false);
    row("head", "HEAD", "https://api.fincept.in/symbols/search", false);
    row("path-case", "GET", "https://api.fincept.in/Market/search", false);
    row("suffix", "GET", "https://api.fincept.in/market/search/", false);
    row("prefix", "GET", "https://api.fincept.in/v1/market/search", false);
    row("encoded-separator", "GET", "https://api.fincept.in/market%2Fsearch", false);
    row("literal-dot-segments", "GET", "https://api.fincept.in/x/../market/search", false);
    row("host-case-and-port", "GET", "https://API.Fincept.In:8443/health", false);
    row("dns-root-dot", "GET", "https://api.fincept.in./health", false);
    row("other-host", "POST", "https://example.test/health", true);
    row("different-domain", "GET", "https://api.fincept.in.example.test/health", true);
    row("userinfo", "GET", "https://example.test@api.fincept.in/health", false);
}

void TestNoAuthNetPolicy::outgoing_request() {
    QFETCH(QByteArray, method);
    QFETCH(QString, url);
    QFETCH(bool, allowed_on);

    QCOMPARE(allows(method, QUrl(url)), !kNoAuth || allowed_on);
}

QTEST_APPLESS_MAIN(TestNoAuthNetPolicy)
#include "tst_no_auth_net_policy.moc"
