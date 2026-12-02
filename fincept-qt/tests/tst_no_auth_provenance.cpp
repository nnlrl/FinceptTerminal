#include "no_auth/placeholder/PlaceholderBadge.h"
#include "screens/geopolitics/RelationshipPanel.h"

#include <QLabel>
#include <QtTest>

namespace {

bool shows_placeholder(const QWidget& panel) {
    for (const auto* label : panel.findChildren<QLabel*>())
        if (label->text() == QLatin1String("PLACEHOLDER") && label->isVisibleTo(&panel))
            return true;
    return false;
}

} // namespace

class TestNoAuthProvenance : public QObject {
    Q_OBJECT

  private slots:
    void relations_keep_sample_provenance_through_mixed_inputs() {
        fincept::screens::RelationshipPanel panel;
        const QString sample = QStringLiteral("placeholder");
        const QString live = QStringLiteral("fixture-live-feed");
        panel.set_page_statistics({{QStringLiteral("Germany"), 2}}, {}, 2, sample);
        QVERIFY(shows_placeholder(panel));

        panel.set_countries({{QStringLiteral("France"), 5}}, sample);
        panel.set_categories({{QStringLiteral("protest"), 4}}, live);
        QVERIFY(shows_placeholder(panel));

        panel.set_countries({{QStringLiteral("France"), 5}}, live);
        QVERIFY(!shows_placeholder(panel));
    }

    void vessel_card_badge_clears_when_a_live_result_replaces_the_sample() {
        QWidget vessel_card;
        fincept::placeholder::PlaceholderBadge badge(&vessel_card);
        badge.set_source(QStringLiteral("placeholder"));
        QVERIFY(shows_placeholder(vessel_card));
        badge.set_source(QStringLiteral("fixture-live-feed"));
        QVERIFY(!shows_placeholder(vessel_card));
    }
};

QTEST_MAIN(TestNoAuthProvenance)
#include "tst_no_auth_provenance.moc"
