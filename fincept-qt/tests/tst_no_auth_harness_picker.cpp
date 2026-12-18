#include "core/config/AppSettings.h"
#include "no_auth/HarnessPicker.h"
#include "services/harness/HarnessRegistry.h"

#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTranslator>
#include <QtTest>

using fincept::harness::AuthState;
using fincept::harness::HarnessRegistry;
using fincept::no_auth::HarnessPicker;

namespace {

bool write_cli(const QString& path, const QByteArray& script) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(script) == script.size() &&
           file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

void isolate_settings(const QString& path) {
    qputenv("FINCEPT_DATA_DIR", QFile::encodeName(path));
    qputenv("HOME", QFile::encodeName(path));
    fincept::app_settings::use_store_under(path);
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, path);
}

} // namespace

static QPushButton* consent_allow_button(const QMessageBox* dialog) {
    for (auto* button : dialog->buttons())
        if (dialog->buttonRole(button) == QMessageBox::AcceptRole)
            return qobject_cast<QPushButton*>(button);
    return nullptr;
}

class TestNoAuthHarnessPicker : public QObject {
    Q_OBJECT
  private slots:
    void selection_requires_consent_and_persists();

  private:
    QTemporaryDir data_;
};

void TestNoAuthHarnessPicker::selection_requires_consent_and_persists() {
#ifdef Q_OS_WIN
    QSKIP("These fake CLIs use POSIX shell scripts, and Codex terminal chat is unavailable on Windows.");
#endif
    QVERIFY(data_.isValid());
    isolate_settings(data_.path());
    for (const char* key : {"ANTHROPIC_API_KEY", "ANTHROPIC_AUTH_TOKEN", "CLAUDE_CODE_OAUTH_TOKEN",
                            "OPENAI_API_KEY", "CODEX_API_KEY", "CLAUDE_CONFIG_DIR", "CODEX_HOME"})
        qunsetenv(key);
    const QString claude = QStringLiteral("claude");
    const QString codex = QStringLiteral("codex");
    const QString claude_cli = data_.filePath(claude);
    const QString codex_cli = data_.filePath(codex);
    QVERIFY(write_cli(claude_cli, R"(#!/bin/sh
case "$1" in
  --version) echo '2.1.325 (Claude Code)' ;;
  auth) echo '{"loggedIn":true,"authMethod":"claude.ai","subscriptionType":"pro"}' ;;
  *) exit 1 ;;
esac
)"));
    QVERIFY(write_cli(codex_cli, R"(#!/bin/sh
case "$1" in
  --version) echo 'codex-cli 0.160.0' ;;
  login) echo 'Logged in using an API key' ;;
  *) exit 1 ;;
esac
)"));
    auto& registry = HarnessRegistry::instance();
    const QString subscription_only = QString::fromLatin1(HarnessRegistry::kEnvPolicySubscriptionOnly);
    registry.set_env_policy(claude, subscription_only);
    registry.set_path_override(claude, claude_cli);
    registry.set_path_override(codex, codex_cli);

    QTranslator zh;
    QVERIFY(zh.load(QStringLiteral(FINCEPT_ZH_QM)));
    QVERIFY(qApp->installTranslator(&zh));
    HarnessPicker picker;
    picker.show();
    auto* choice = picker.findChild<QComboBox*>();
    QVERIFY(choice);
    QTRY_COMPARE(registry.status(claude).auth.state, AuthState::SignedIn);
    QTRY_COMPARE(registry.status(codex).auth.state, AuthState::SignedIn);
    QTRY_COMPARE(choice->count(), 3);
    QVERIFY(choice->currentData().toString().isEmpty());
    QVERIFY(registry.default_harness().isEmpty());
    QVERIFY(!picker.findChild<QMessageBox*>());
    QCOMPARE(choice->currentText(), QStringLiteral("不使用"));
    QVERIFY(choice->itemData(1, Qt::ToolTipRole).toString().contains(QStringLiteral("发送")));

    QTest::keyClick(choice, Qt::Key_Down);
    QPointer<QMessageBox> consent = picker.findChild<QMessageBox*>();
    QVERIFY(consent);
    QVERIFY(!choice->isEnabled());
    QVERIFY(consent->text().contains(QStringLiteral("Claude Code")));
    QVERIFY(consent->informativeText().contains(QStringLiteral("自选股、投资组合和订单详情")));
    QVERIFY(consent_allow_button(consent)->text().contains(QStringLiteral("允许")));
    QVERIFY(!registry.terminal_consent(claude));
    QVERIFY(!registry.enabled_for_terminal(claude));
    QVERIFY(registry.default_harness().isEmpty());
    QTest::mouseClick(qobject_cast<QPushButton*>(consent->button(QMessageBox::Cancel)), Qt::LeftButton);
    QTRY_VERIFY(consent.isNull());
    QVERIFY(choice->isEnabled());
    QVERIFY(choice->currentData().toString().isEmpty());
    QVERIFY(!registry.terminal_consent(claude));

    QTest::keyClick(choice, Qt::Key_Down);
    consent = picker.findChild<QMessageBox*>();
    QVERIFY(consent);
    QTest::mouseClick(consent_allow_button(consent), Qt::LeftButton);
    QTRY_VERIFY(consent.isNull());
    QCOMPARE(registry.default_harness(), claude);
    QCOMPARE(registry.env_policy(claude), subscription_only);
    QVERIFY(registry.terminal_consent(claude));
    QVERIFY(registry.enabled_for_terminal(claude));
    QCOMPARE(choice->currentData().toString(), claude);

    QTest::keyClick(choice, Qt::Key_Down);
    consent = picker.findChild<QMessageBox*>();
    QVERIFY(consent);
    QTest::mouseClick(consent_allow_button(consent), Qt::LeftButton);
    QTRY_VERIFY(consent.isNull());
    QCOMPARE(registry.default_harness(), codex);
    QVERIFY(registry.enabled_for_terminal(codex));
    QCOMPARE(choice->currentData().toString(), codex);

    auto verify_in_new_process = [this](const QString& expected) {
        auto settings = fincept::app_settings::open();
        settings.sync();
        QProcess check;
        check.start(QCoreApplication::applicationFilePath(),
                    {QStringLiteral("--check-selection"), data_.path(), expected});
        return check.waitForFinished() && check.exitStatus() == QProcess::NormalExit && check.exitCode() == 0;
    };
    QVERIFY(verify_in_new_process(codex));

    QTest::keyClick(choice, Qt::Key_Home);
    QTRY_VERIFY(registry.default_harness().isEmpty());
    QVERIFY(choice->currentData().toString().isEmpty());
    QVERIFY(registry.terminal_consent(codex));
    QVERIFY(verify_in_new_process({}));
}

int main(int argc, char** argv) {
    if (argc == 4 && QByteArray(argv[1]) == "--check-selection") {
        QCoreApplication app(argc, argv);
        const QStringList args = app.arguments();
        isolate_settings(args.at(2));
        auto& registry = HarnessRegistry::instance();
        const QString expected = args.at(3);
        if (registry.default_harness() != expected)
            return 1;
        return expected.isEmpty() || registry.enabled_for_terminal(expected) ? 0 : 2;
    }
    QApplication app(argc, argv);
    TestNoAuthHarnessPicker test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_no_auth_harness_picker.moc"
