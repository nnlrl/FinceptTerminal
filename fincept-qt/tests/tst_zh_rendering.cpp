// Run offscreen with the real Simplified Chinese catalog and bundled UI font.
// In the terminal also open Alternative Investments, switch to English and back,
// then load an equity symbol in Pricer. Verify the current counts and a single IV
// suffix after both quotes arrive, including when the chain was already cached.
#include <QApplication>
#include <QFontDatabase>
#include <QLabel>
#include <QTextLayout>
#include <QTranslator>
#include <QtTest>

class TestZhRendering : public QObject {
    Q_OBJECT

    QTranslator zh_;

  private slots:
    void initTestCase() {
        QVERIFY(zh_.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void catalog_counts_are_not_hard_coded() {
        const auto subtitle = QCoreApplication::translate(
            "fincept::screens::AltInvestmentsScreen", "%1 ANALYZERS  ·  %2 ASSET CLASSES  ·  MULTI-ASSET ANALYTICS");
        QCOMPARE(subtitle.arg(23).arg(10), QStringLiteral("23 个分析器  ·  10 个资产类别  ·  多资产分析"));
        QCOMPARE(subtitle.arg(7).arg(3), QStringLiteral("7 个分析器  ·  3 个资产类别  ·  多资产分析"));
    }

    void pricer_preserves_market_values_and_source() {
        const auto iv = QCoreApplication::translate("fincept::screens::deriv::DerivPricerPage",
                                                    "IV %1 from the %2 smile (%3)");
        const auto text = iv.arg("25.12%", "2027-06-18", "Cboe");
        QVERIFY(text.contains(QStringLiteral("隐含波动率")));
        QVERIFY(text.contains("25.12%"));
        QVERIFY(text.contains("2027-06-18"));
        QVERIFY(text.contains("Cboe"));
    }

    void mixed_script_label_uses_fallback_glyphs() {
        if (QFontDatabase::families(QFontDatabase::SimplifiedChinese).isEmpty())
            QSKIP("A Simplified Chinese system font is required to check fallback glyphs");
        const int id = QFontDatabase::addApplicationFont(QFINDTESTDATA("../resources/fonts/JetBrainsMono-Regular.ttf"));
        QVERIFY(id >= 0);
        QFont font(QFontDatabase::applicationFontFamilies(id).first());
        for (int px : {9, 14, 24}) {
            font.setPixelSize(px);
            QLabel label(QStringLiteral("沪深 300（IV） · AAPL −1.25%  ¥ € $ £ Δ Γ Θ ν ρ Ω"));
            label.setFont(font);
            label.setWordWrap(true);
            label.setFixedWidth(280);
            label.adjustSize();
            QVERIFY(!label.grab().isNull());

            // Inspect the shaped glyphs: the primary font alone cannot cover Han.
            QTextLayout layout(label.text(), label.font());
            layout.beginLayout();
            for (auto line = layout.createLine(); line.isValid(); line = layout.createLine())
                line.setLineWidth(label.width());
            layout.endLayout();
            const auto runs = layout.glyphRuns();
            QVERIFY(!runs.isEmpty());
            for (const auto& run : runs)
                QVERIFY2(!run.glyphIndexes().contains(0), qPrintable(run.rawFont().familyName()));
        }
    }
};

QTEST_MAIN(TestZhRendering)
#include "tst_zh_rendering.moc"
