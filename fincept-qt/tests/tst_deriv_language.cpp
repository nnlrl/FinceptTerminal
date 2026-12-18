#include "screens/derivatives/DerivChainModel.h"
#include "services/options/DerivText.h"
#include "services/options/DerivativesPricing.h"
#include "services/options/OptionModels.h"

#include <QHeaderView>
#include <QStyleOptionViewItem>
#include <QTableView>
#include <QTranslator>
#include <QtTest>

using fincept::screens::deriv::DerivChainModel;
namespace market = fincept::services::options::market;

class DerivLanguage : public QObject {
    Q_OBJECT
    QTranslator zh_;

  private slots:
    void initTestCase() {
        QVERIFY(zh_.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void pricing_units_and_validation() {
        QCOMPARE(QCoreApplication::translate("fincept::screens::deriv::DerivChainPage", "Calls | strike | puts"),
                 QStringLiteral("看涨 | 行权价 | 看跌"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::deriv::DerivCreditPage", "Buy protection"),
                 QStringLiteral("买入保护"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::deriv::DerivCurvesPage",
                                            "per 1 bp normal vol"),
                 QStringLiteral("正态波动率每变动 1 bp"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::deriv::DerivPricerPage",
                                            "Time to expiry must be positive."),
                 QStringLiteral("剩余到期时间必须大于零。"));
    }

    void strategy_and_scenarios() {
        QCOMPARE(QCoreApplication::translate("fincept::screens::deriv::DerivStrategyPage", "Short straddle"),
                 QStringLiteral("卖出跨式组合"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::deriv::DerivScenarioPage", "Rate shift"),
                 QStringLiteral("利率变动"));
        QCOMPARE(QCoreApplication::translate("fincept::services::options::FreeOptionChainService",
                                            "Choose a symbol first."),
                 QStringLiteral("请先选择标的代码。"));
    }

    void dynamic_messages() {
        namespace dt = fincept::services::options::deriv_text;
        namespace dp = fincept::services::options::derivatives;
        const auto invalid = dp::bond_price_from_ytm(QDate(2025, 1, 1), QDate(2027, 1, 1), QDate(2026, 1, 1), 5, 4, 2);
        QVERIFY(invalid.is_err());
        QCOMPARE(dt::message(QString::fromStdString(invalid.error())), QStringLiteral("结算日必须早于到期日"));
        QCOMPARE(dt::label("Rates +100 bp"), QStringLiteral("利率 +100 bp"));
        QCOMPARE(dt::message("Cboe lists no options for ABC (HTTP 404)."),
                 QStringLiteral("Cboe 未列出 ABC 的期权（HTTP 404）。"));
        QCOMPARE(dt::label("US cents per bushel"), QStringLiteral("美分/蒲式耳"));
        QCOMPARE(dt::message("X-412: unexpected provider response"), QStringLiteral("X-412: unexpected provider response"));
    }

    void normal_vega_units() {
        namespace md = fincept::services::options::models;
        // ATM Bachelier at T=1, r=0: V = sigma_n / sqrt(2*pi), exactly linear.
        const auto quote = md::bachelier_full(true, 100, 100, 1, 0, 25);
        const auto bumped = md::bachelier_price(true, 100, 100, 1, 0, 25.01);
        QVERIFY(quote.valid);
        QCOMPARE(quote.vega, 0.3989422804014327);
        QCOMPARE(bumped - quote.price, 0.003989422804014327);
        QCOMPARE(QCoreApplication::translate("fincept::screens::deriv::DerivPricerPage", "per 0.01 normal vol"),
                 QStringLiteral("正态波动率每变动 0.01"));
        QVERIFY(qApp->removeTranslator(&zh_));
        const auto english = md::bachelier_full(true, 100, 100, 1, 0, 25);
        QVERIFY(qApp->installTranslator(&zh_));
        QCOMPARE(quote.price, english.price);
        QCOMPARE(quote.vega, english.vega);
    }

    void chain_view() {
        using M = DerivChainModel;
        auto chain = std::make_shared<market::FreeChain>();
        market::FreeExpiry expiry;
        expiry.date = QDate(2027, 1, 15);
        expiry.atm_strike = 100;
        expiry.end = 2;
        chain->expiries.append(expiry);
        market::FreeOptionQuote put;
        put.strike = 100;
        put.is_call = false;
        put.iv = 0.215;
        put.feed_iv = 0.20;
        put.delta = -0.47;
        auto call = put;
        call.is_call = true;
        call.delta = 0.53;
        chain->quotes = {put, call};

        M model;
        model.set_chain(chain);
        QTableView view;
        view.setModel(&model);
        for (int width : {740, 1280}) {
            view.resize(width, 210);
            auto font = view.font();
            font.setPointSize(width == 740 ? 17 : 12);
            view.setFont(font);
            view.show();
            fincept::screens::deriv::fit_chain_columns(&view);
            qApp->processEvents();
            QCOMPARE(model.headerData(M::kStrike, Qt::Horizontal).toString(), QStringLiteral("行权价"));
            QCOMPARE(model.headerData(M::kCBid, Qt::Horizontal).toString(), QStringLiteral("看涨买价"));
            QCOMPARE(model.headerData(M::kPAsk, Qt::Horizontal).toString(), QStringLiteral("看跌卖价"));
            const auto tooltip = model.index(0, M::kPIv).data(Qt::ToolTipRole).toString();
            QVERIFY(tooltip.contains(QStringLiteral("看跌")));
            QVERIFY(tooltip.contains(QStringLiteral("21.5%")));
            QVERIFY(tooltip.contains(QStringLiteral("20.0%")));
            QVERIFY(view.columnWidth(M::kCBid) >= view.fontMetrics().horizontalAdvance(QStringLiteral("看涨买价")));
        }
        model.set_mode(M::Mode::Flat);
        model.sort(M::kFDelta);
        view.setWordWrap(false);
        view.setStyleSheet(QStringLiteral("QTableView::item { padding: 2px 10px; }"));
        const auto date = model.index(0, M::kFExpiry);
        for (int width : {740, 1440}) {
            view.resize(width, 210);
            fincept::screens::deriv::fit_chain_columns(&view);
            qApp->processEvents();
            QStyleOptionViewItem option;
            option.initFrom(&view);
            option.font = view.font();
            option.widget = &view;
            QVERIFY(view.visualRect(date).width() >= view.itemDelegateForIndex(date)->sizeHint(option, date).width());
            QCOMPARE(date.data(Qt::ToolTipRole).toString(), QStringLiteral("2027-01-15"));
        }
        QCOMPARE(model.index(0, M::kFExpiry).data().toString(), QStringLiteral("2027-01-15"));
        QCOMPARE(model.index(0, M::kFType).data().toString(), QStringLiteral("看跌"));
        QCOMPARE(model.index(1, M::kFType).data().toString(), QStringLiteral("看涨"));
        QCOMPARE(model.index(0, M::kFDelta).data(M::kNumberRole).toDouble(), -0.47);
        QVERIFY(qApp->removeTranslator(&zh_));
        QCOMPARE(model.index(0, M::kFType).data().toString(), QStringLiteral("Put"));
        QCOMPARE(model.index(0, M::kFDelta).data(M::kNumberRole).toDouble(), -0.47);
        QVERIFY(qApp->installTranslator(&zh_));

        model.set_mode(M::Mode::ByExpiry);
        fincept::screens::deriv::fit_chain_columns(&view);
        QCOMPARE(view.horizontalHeader()->sectionResizeMode(M::kCOi), QHeaderView::Stretch);
    }
};

QTEST_MAIN(DerivLanguage)
#include "tst_deriv_language.moc"
