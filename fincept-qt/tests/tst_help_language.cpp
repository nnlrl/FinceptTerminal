// Native checks in each edition, isolated FINCEPT_DATA_DIR, 1280 / 800 px, 14 / 24 px:
// 1. Open a window from Launchpad, Help > Help Center > Docs. Search for 自选股, Enter,
//    then a nonexistent topic, Esc. Check that the empty message clears, and switch
//    languages with the topic open. Copy Sheet2!A1 and 'My Sheet'!B2:C9 from Excel.
// 2. Check the notification bell empty and with a long mixed-script alert, mark all read,
//    and visit About > Diagnostics. Copy system info and check version and OS are intact.
// 3. Open Action Center with no accounts. Check the empty state, history filter and
//    no-live-account warning in an isolated offline profile. Never submit orders.
#include "services/notifications/providers/DeliveryOutcome.h"
#include "ui/widgets/Requirements.h"

#include <QTranslator>
#include <QtTest>

using namespace fincept::ui;

namespace {
struct OfflineEnvironment final : RequirementEnvironment {
    bool signed_in() const override { return false; }
    bool has_secret(const QString&) const override { return false; }
    bool llm_configured() const override { return false; }
    bool python_ready() const override { return false; }
    bool broker_connected(const QString&) const override { return false; }
    double credit_balance() const override { return 0; }
};
} // namespace

class HelpLanguage : public QObject {
    Q_OBJECT
    QTranslator zh_;

  private slots:
    void initTestCase() {
        QVERIFY(zh_.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void search_and_examples() {
        constexpr auto docs = "fincept::screens::DocsScreen";
        QCOMPARE(QCoreApplication::translate(docs, "No topics match"), QStringLiteral("未找到匹配的主题"));
        QCOMPARE(QCoreApplication::translate(docs, "No topic title or page text contains \"%1\".").arg("AAPL"),
                 QStringLiteral("主题标题和正文均未包含“AAPL”。"));
        const auto tour = QCoreApplication::translate(
            "fincept::screens::OnboardingTour",
            "Tip: the command bar (Ctrl+\\) still takes function codes and verbs such as \"link panel red\".");
        QVERIFY(tour.contains(QStringLiteral("命令栏")));
        QVERIFY(tour.contains(QStringLiteral("link panel red")));
    }

    void action_feedback() {
        constexpr auto panel = "fincept::screens::PendingOrdersPanel";
        QCOMPARE(QCoreApplication::translate(panel, "No orders awaiting approval"), QStringLiteral("没有待审批订单"));
        QCOMPARE(QCoreApplication::translate(panel, "Not confirmed — nothing was done."),
                 QStringLiteral("未确认，未执行任何操作。"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::AboutScreen", "Copy System Info"),
                 QStringLiteral("复制系统信息"));
    }

    void delivery_failure() {
        using namespace fincept::notifications;
        DeliveryReply reply;
        reply.status = 429;
        reply.body = R"({"error":"limit_exceeded"})";
        const auto result = classify_delivery(DeliveryService::Generic, reply);
        QVERIFY(!result.delivered);
        QVERIFY(result.reason.contains(QStringLiteral("请求频率超限（HTTP 429）")));
        QVERIFY(result.reason.contains("limit_exceeded"));
    }

    void missing_setup() {
        const OfflineEnvironment env;
        auto status = check_requirements({Requirement::api_key("FRED_API_KEY", "FRED")}, env);
        QCOMPARE(status.title, QStringLiteral("需要 FRED API 密钥"));
        QVERIFY(status.message.contains("FRED_API_KEY"));
        QCOMPARE(status.link.section, QStringLiteral("credentials"));
        QCOMPARE(status.link.focus, QStringLiteral("FRED_API_KEY"));
        status = check_requirements({Requirement::python()}, env);
        QVERIFY(status.message.contains(QStringLiteral("Python 环境")));
        QCOMPARE(status.link.section, QStringLiteral("python_env"));
    }
};

QTEST_GUILESS_MAIN(HelpLanguage)
#include "tst_help_language.moc"
