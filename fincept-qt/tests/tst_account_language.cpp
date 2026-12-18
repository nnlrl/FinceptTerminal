// Native acceptance in an isolated FINCEPT_DATA_DIR (no real credentials).
// Auth build, at 1280 and 800 px, 14 and 20 px text: submit empty sign-in,
// correct the address, retry with an empty password, check registration,
// password reset and mismatched PIN. With a test session check Profile,
// API-key confirmation (cancel), Security, plan selection and Support.
// Switch languages while composing a ticket. Verify text, category and
// priority survive, and that retrying after a failed fetch is possible.
// With FINCEPT_NO_AUTH, repeat command search for profile/support/lock and
// verify these entries, plans, security and logout are absent.
#include "auth/AuthTypes.h"

#include <QTranslator>
#include <QtTest>

class AccountLanguage : public QObject {
    Q_OBJECT

    QTranslator zh_;

  private slots:
    void initTestCase() {
        QVERIFY(zh_.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void first_launch_and_retry() {
        QCOMPARE(QCoreApplication::translate("fincept::screens::SetupScreen", "Retry failed steps"),
                 QStringLiteral("重试失败的步骤"));
        QCOMPARE(QCoreApplication::translate("fincept::python::PythonSetupManager", "Downloading %1 / %2 packages")
                     .arg(3)
                     .arg(12),
                 QStringLiteral("正在下载软件包（3 / 12）"));
    }

    void profile_and_support() {
        QCOMPARE(fincept::auth::support_type_label("PRIORITY"), QStringLiteral("优先"));
        QCOMPARE(fincept::auth::support_type_label("Partner-v2"), QStringLiteral("Partner-v2"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::ProfileScreen", "OVERVIEW"), QStringLiteral("概览"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::ProfileScreen", "BILLING"), QStringLiteral("账单"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::SupportScreen", "CLOSED"), QStringLiteral("已关闭"));
        const auto limit = QCoreApplication::translate("fincept::screens::SupportScreen",
                                                       "Descriptions are limited to 2000 characters (currently %1).");
        QCOMPARE(limit.arg(2010), QStringLiteral("描述不能超过 2000 个字符（当前为 2010 个）。"));
    }

    void email_validation_and_retry() {
        using fincept::auth::validate_email;
        QCOMPARE(validate_email({}).error, QStringLiteral("请输入邮箱地址"));
        const auto bad = validate_email("missing-domain");
        QVERIFY(!bad.valid);
        QCOMPARE(bad.error, QStringLiteral("邮箱地址格式不正确"));
        QVERIFY(validate_email("reader@example.com").valid);
        QVERIFY(qApp->removeTranslator(&zh_));
        QCOMPARE(validate_email({}).error, QStringLiteral("Email is required"));
        QVERIFY(qApp->installTranslator(&zh_));
    }
};

QTEST_GUILESS_MAIN(AccountLanguage)
#include "tst_account_language.moc"
