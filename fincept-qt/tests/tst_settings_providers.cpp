// Exercise both settings pages with a temporary database and no provider network access.
#include "no_auth/data_sources/DatasetSourcesSection.h"
#include "screens/settings/CredentialCatalog.h"
#include "screens/settings/CredentialsSection.h"
#include "storage/secure/SecureStorage.h"
#include "storage/sqlite/Database.h"
#include "storage/sqlite/migrations/MigrationRunner.h"

#include <QAction>
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QtTest>

using namespace fincept;
using namespace fincept::screens;
namespace sources = fincept::no_auth::data_sources;

const QList<sources::Dataset>& sources::catalog() {
    static const QList<Dataset> datasets{
        {"rates.treasury", "Dashboard · Yield curves", "Treasury yield curve", "us", "US", "public",
         {{"public", "U.S. Treasury", {}, {}, {}, {}, true},
          {"fred", "FRED", "FRED_API_KEY", {}, {}, {}, true}}},
        {"rates.euro_curve", "Dashboard · Yield curves", "Euro area yield curve", "eu", "Euro area", "ecb",
         {{"ecb", "ECB Data Portal", {}, {}, {}, {}, true}}}};
    return datasets;
}

class SettingsProvidersTest final : public QObject {
    Q_OBJECT
    QTemporaryDir dir_;

    static QList<QFrame*> visible_rows(QWidget& section) {
        auto rows = section.findChildren<QFrame*>(QStringLiteral("settingRow"));
        rows.removeIf([](QFrame* row) { return !row->isVisible(); });
        return rows;
    }

  private slots:
    void initTestCase() {
        QVERIFY(dir_.isValid());
        register_migration_v001();
        register_migration_v029();
        const auto result = Database::instance().open(dir_.filePath(QStringLiteral("settings.sqlite")));
        QVERIFY2(result.is_ok(), result.is_ok() ? "" : result.error().c_str());
    }

    void cleanupTestCase() { Database::instance().shutdown(); }

    void unique_keys_and_generated_connectors() {
        QSet<QString> keys;
        for (const auto& provider : credential_catalog::providers()) {
            QVERIFY(*provider.category && *provider.description && !provider.fields.isEmpty());
            for (const auto& field : provider.fields) {
                QVERIFY2(!keys.contains(field.key), qPrintable(field.key));
                keys.insert(field.key);
            }
        }
#define FINCEPT_KEYED_CRED(KEY, NAME) QVERIFY(keys.contains(QStringLiteral(KEY)));
#include "config/KeyedConnectorCredentials.inc"
#undef FINCEPT_KEYED_CRED
        QVERIFY(keys.contains(QStringLiteral("COINGECKO_DEMO_API_KEY")));
    }

    void atomic_failure_keeps_previous_pair() {
        auto& db = Database::instance();
        auto& store = SecureStorage::instance();
        const QMap<QString, QString> pair{{"TEST_A", "one"}, {"TEST_B", "two"}};
        QVERIFY(store.update_group(pair, {}).is_ok());
        const auto generation = store.generation();
        QVERIFY(db.exec("CREATE TRIGGER fail_save BEFORE INSERT ON secure_credentials "
                        "WHEN NEW.key='TEST_B' BEGIN SELECT RAISE(ABORT,'test'); END").is_ok());
        QVERIFY(store.update_group({{"TEST_A", "three"}, {"TEST_B", "four"}}, {}).is_err());
        QCOMPARE(store.generation(), generation);
        QCOMPARE(store.read("TEST_A").value, QStringLiteral("one"));
        QCOMPARE(store.read("TEST_B").value, QStringLiteral("two"));
        QVERIFY(db.exec("DROP TRIGGER fail_save").is_ok());
        QVERIFY(store.update_group({}, pair.keys()).is_ok());
    }

    void grouped_credentials_preserve_blanks_and_confirm_removal() {
        CredentialsSection section;
        section.resize(1450, 780);
        section.show();
        section.set_filter(QStringLiteral("APCA_API_SECRET_KEY"));
        QTRY_COMPARE(visible_rows(section).size(), 1);
        auto* row = visible_rows(section).first();
        const auto fields = row->findChildren<QLineEdit*>(QStringLiteral("credField"));
        QCOMPARE(fields.size(), 2);
        auto* save = row->findChild<QPushButton*>(QStringLiteral("credSave"));
        auto* remove = row->findChild<QPushButton*>(QStringLiteral("credRemove"));
        QVERIFY(save && remove && !save->isEnabled());
        fields[0]->setText(QStringLiteral("example-id"));
        fields[1]->setText(QStringLiteral("example-secret"));
        QVERIFY(!fields[1]->actions().isEmpty());
        auto* reveal = fields[1]->actions().first();
        reveal->trigger();
        QCOMPARE(fields[1]->echoMode(), QLineEdit::Normal);
        QVERIFY(fields[1]->property("fincept_secret").toBool());
        save->click();
        QVERIFY(!reveal->isEnabled());
        for (auto* field : fields) {
            QVERIFY(field->text().isEmpty());
            QVERIFY(field->property("fincept_secret").toBool());
            QCOMPARE(field->echoMode(), QLineEdit::Password);
        }
        fields[1]->setText(QStringLiteral("changed"));
        save->click();
        auto& store = SecureStorage::instance();
        QCOMPARE(store.read("APCA_API_KEY_ID").value, QStringLiteral("example-id"));
        QCOMPARE(store.read("APCA_API_SECRET_KEY").value, QStringLiteral("changed"));
        for (const auto answer : {QMessageBox::No, QMessageBox::Yes}) {
            QTimer::singleShot(0, [answer] {
                auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                dialog->button(answer)->click();
            });
            remove->click();
            QCOMPARE(store.read("APCA_API_KEY_ID").found(), answer == QMessageBox::No);
            QCOMPARE(store.read("APCA_API_SECRET_KEY").found(), answer == QMessageBox::No);
        }
        section.set_filter(QString());
        QTRY_COMPARE(visible_rows(section).size(), credential_catalog::providers().size());
        auto* group = section.findChild<QPushButton*>(QStringLiteral("settingGroup"));
        QVERIFY(group);
        group->click();
        QVERIFY(visible_rows(section).size() < credential_catalog::providers().size());
        section.set_filter(QStringLiteral("POLYGON_API_KEY"));
        QCOMPARE(visible_rows(section).size(), 1);
    }

    void status_category_and_text_filters_intersect() {
        auto& store = SecureStorage::instance();
        QVERIFY(store.store("APCA_API_KEY_ID", "example").is_ok());
        CredentialsSection section;
        section.resize(1450, 700);
        section.show();
        QTRY_COMPARE(visible_rows(section).size(), credential_catalog::providers().size());
        auto* scroll = section.findChild<QScrollArea*>();
        QVERIFY(scroll);
        QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
        QComboBox* status = nullptr;
        QComboBox* category = nullptr;
        for (auto* combo : section.findChildren<QComboBox*>()) {
            if (combo->findText("Incomplete") >= 0)
                status = combo;
            if (combo->findText("Market data") >= 0)
                category = combo;
        }
        QVERIFY(status && category);
        status->setCurrentText("Incomplete");
        QCOMPARE(visible_rows(section).size(), 1);
        category->setCurrentText("Nautilus backtesting");
        QVERIFY(visible_rows(section).isEmpty());
        section.set_filter("Nautilus Schwab App Secret");
        QCOMPARE(visible_rows(section).size(), 1);
        QCOMPARE(visible_rows(section).first()->findChildren<QLineEdit*>().size(), 2);
        section.set_filter("Federal Reserve");
        QCOMPARE(visible_rows(section).size(), 1);
        section.set_filter("APCA_API_KEY_ID");
        QCOMPARE(visible_rows(section).size(), 1);
        QVERIFY(store.remove("APCA_API_KEY_ID").is_ok());
    }

    void dataset_filter_selection_and_credential_link() {
        DatasetSourcesSection section;
        section.resize(1450, 700);
        section.show();
        QTRY_COMPARE(visible_rows(section).size(), 2);
        auto* search = section.findChild<QLineEdit*>();
        QVERIFY(search);
        search->setText(QStringLiteral("fred"));
        QCOMPARE(visible_rows(section).size(), 1);
        auto* row = visible_rows(section).first();
        auto* combo = row->findChild<QComboBox*>();
        auto* credentials = row->findChild<QPushButton*>();
        QVERIFY(combo && credentials && !credentials->isVisible());
        QSignalSpy spy(&section, &DatasetSourcesSection::credentials_requested);
        combo->setCurrentIndex(1);
        QVERIFY(credentials->isVisible());
        credentials->click();
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().first().toString(), QStringLiteral("FRED_API_KEY"));
        const auto selected = sources::selected_source(sources::catalog().first());
        QVERIFY(selected.is_ok());
        QCOMPARE(selected.value(), QStringLiteral("fred"));
        section.hide();
        QVERIFY(SecureStorage::instance().store("FRED_API_KEY", "example").is_ok());
        section.show();
        QTRY_VERIFY(combo->isEnabled());
        QCOMPARE(combo->currentData().toString(), QStringLiteral("fred"));
        QCOMPARE(search->text(), QStringLiteral("fred"));
        QVERIFY(row->findChild<QLabel*>(QStringLiteral("settingName")));
        bool available = false;
        for (auto* label : row->findChildren<QLabel*>())
            available |= label->text().contains(QStringLiteral("Available"));
        QVERIFY(available);
        search->setText(QStringLiteral("ECB"));
        QCOMPARE(visible_rows(section).size(), 1);
        QVERIFY(!visible_rows(section).first()->findChild<QComboBox*>()->isEnabled());
    }
};

QTEST_MAIN(SettingsProvidersTest)
#include "tst_settings_providers.moc"
