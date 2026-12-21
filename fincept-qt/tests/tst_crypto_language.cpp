// Native spot check, isolated profile, 900/1440 px and 12/18 pt, in Chinese and English:
// open Crypto Center disconnected. Check the retry message, sample market and disabled staking.
// In PAPER only, select BTC/USDT then BTC/USDT:USDT. Try zero qty, then a limit buy and sell,
// inspect positions and cancel the pending paper order. Compare side, price, quantity and signs.
// Switch Polymarket/Kalshi views, click a bid and ask in a 0.001-tick book and check the ticket.
// Leave the prediction account disconnected. Check the error and retry with the feed offline.
#include "screens/crypto_center/CryptoCenterText.h"
#include "screens/crypto_trading/CryptoTypes.h"
#include "screens/polymarket/PolymarketCommandBar.h"
#include "screens/polymarket/PolymarketOrderBook.h"
#include "screens/crypto_trading/CryptoOrderEntry.h"
#include "services/markets/FxRateService.h"

#include <QTranslator>
#include <QtTest>

// This ticket uses USDT for both quote and balance. No FX provider is linked.
namespace fincept::services {
FxRateService& FxRateService::instance() {
    qFatal("Unexpected FX lookup for a same-currency ticket");
}
ui::formatting::ConvertedMoney FxRateService::convert_for_display(double, const QString&, const QString&) const {
    qFatal("Unexpected FX conversion for a same-currency ticket");
}
} // namespace fincept::services

class CryptoLanguage : public QObject {
    Q_OBJECT
    QTranslator zh_;

  private slots:
    void initTestCase() {
        QVERIFY(zh_.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void wallet() {
        using namespace fincept::screens::crypto_center_text;
        QCOMPARE(relative_time(0), QStringLiteral("从未更新"));
        QCOMPARE(relative_time(QDateTime::currentMSecsSinceEpoch() - 64000), QStringLiteral("1 分钟前"));
        QCOMPARE(atomic_to_ui("123456789", 9), 0.123456789);
        QCOMPARE(QCoreApplication::translate("fincept::screens::CryptoCenterScreen", "Connection not completed: %1")
                     .arg("RPC: -32603"), QStringLiteral("连接未完成：RPC: -32603"));
    }

    void contract_and_paper_trade() {
        using namespace fincept::screens::crypto;
        QJsonObject contract{{"kind", "swap"}, {"base", "BTC"}, {"settle", "USDT"}, {"contract_size", 0.0001}};
        QJsonObject row{{"symbol", "BTC/USDT:USDT"}, {"market", contract}, {"tradable", true}};
        const auto market = parse_resolved_market({{"markets", QJsonArray{row}}}, "demo", "BTC/USDT:USDT");
        QCOMPARE(market.describe(),
                 QStringLiteral("BTC/USDT:USDT — 永续合约, 正向, 以 USDT 结算, 1 张合约 = 0.0001 BTC"));
        QCOMPARE(market.kind, QStringLiteral("swap"));
        QVERIFY(market.is_contract());
        QVERIFY(market.tradable);
        const char* ticket = "fincept::screens::crypto::CryptoOrderEntry";
        QCOMPARE(QCoreApplication::translate(ticket, "BUY"), QStringLiteral("买入"));
        QCOMPARE(QCoreApplication::translate(ticket, "SELL"), QStringLiteral("卖出"));
        const char* screen = "fincept::screens::CryptoTradingScreen";
        QCOMPARE(QCoreApplication::translate(screen, "Paper order rejected:\n%1").arg("E_PRICE"),
                 QStringLiteral("模拟委托被拒绝：\nE_PRICE"));
    }

    void prediction_market() {
        using namespace fincept::screens::polymarket;
        using namespace fincept::services::prediction;
        const auto kalshi = ExchangePresentation::for_kalshi();
        PredictionMarket market;
        market.question = "Will BTC exceed $99,000?";
        market.outcomes = {{"YES", "KXBTC:YES", 0.51}, {"NO", "KXBTC:NO", 0.47}};
        market.extras = {{"status", "paused"}, {"last_price_dollars", 0.525}};
        QCOMPARE(kalshi.status_badge(market).text, QStringLiteral("暂停交易"));
        QCOMPARE(kalshi.display_probability(market, 0), 0.525);
        QCOMPARE(kalshi.display_probability(market, 1), 0.475);
        QCOMPARE(ExchangePresentation::for_polymarket().format_price(0.525), QStringLiteral("52.5¢"));
        PolymarketCommandBar bar;
        bar.set_presentation(kalshi);
        QSignalSpy views(&bar, &PolymarketCommandBar::view_changed);
        for (auto* button : bar.findChildren<QPushButton*>()) {
            if (button->text() == QStringLiteral("事件") && !button->isHidden()) {
                button->click();
                break;
            }
        }
        QCOMPARE(views.count(), 1);
        QCOMPARE(views.at(0).at(0).toString(), QStringLiteral("EVENTS"));
        PredictionOrderBook data;
        data.asset_id = market.outcomes.first().asset_id;
        data.tick_size = 0.001;
        data.asks = {{0.526, 12.25}};
        data.bids = {{0.525, 7.75}};
        PolymarketOrderBook book;
        QCOMPARE(book.accessibleName(), QStringLiteral("盘口"));
        for (int width : {260, 640}) {
            auto font = book.font();
            font.setPointSize(width == 260 ? 12 : 18);
            book.setFont(font);
            book.resize(width, 300);
            book.show();
            book.set_data(data);
            QVERIFY(!book.grab().isNull());
            QSignalSpy clicks(&book, &PolymarketOrderBook::price_clicked);
            // Scan vertically to avoid assuming any particular font or row height.
            for (int y = 1; y < book.height(); y += 8)
                QTest::mouseClick(&book, Qt::LeftButton, {}, QPoint(32, y));
            QVERIFY(clicks.size() >= 2);
            QCOMPARE(clicks.first().first().toDouble(), 0.526);
            QCOMPARE(clicks.last().first().toDouble(), 0.525);
            book.set_error("E_FEED");
            QVERIFY(!book.grab().isNull());
        }
    }

    void paper_ticket() {
        using namespace fincept::screens::crypto;
        CryptoOrderEntry ticket;
        ticket.set_mode(true);
        ticket.set_symbol("BTC/USDT");
        ticket.set_balance(1000.0, "USDT");
        ticket.set_futures_mode(true);
        ticket.set_account_leverage(2, "isolated");
        QSignalSpy requests(&ticket, &CryptoOrderEntry::order_submitted);
        // Only the spy is connected. There is no exchange or account in this test.
        for (bool buy : {false, true}) {
            ticket.prefill(buy, 0.00123456, "limit", 90123.45);
            QCOMPARE(ticket.margin_mode(), QStringLiteral("isolated"));
            for (auto* button : ticket.findChildren<QPushButton*>()) {
                if (button->accessibleName() == QStringLiteral("提交委托")) {
                    QVERIFY(button->text().contains(buy ? "买入" : "卖出"));
                    QVERIFY(button->accessibleDescription().contains("限价"));
                    button->click();
                    break;
                }
            }
            QCOMPARE(requests.size(), 1);
            const auto args = requests.takeFirst();
            QCOMPARE(args.at(0).toString(), buy ? "buy" : "sell");
            QCOMPARE(args.at(1).toString(), QStringLiteral("limit"));
            QCOMPARE(args.at(2).toDouble(), 0.00123456);
            QCOMPARE(args.at(3).toDouble(), 90123.45);
            QCOMPARE(args.at(4).toDouble(), 0.0);
        }
        QCOMPARE(order_label("long"), QStringLiteral("多头"));
        QCOMPARE(order_label("short"), QStringLiteral("空头"));
        QCOMPARE(order_label("partial"), QStringLiteral("部分成交"));
        QCOMPARE(order_label("VenueOnly"), QStringLiteral("VenueOnly"));
        QVERIFY(qApp->removeTranslator(&zh_));
        QCOMPARE(order_label("long"), QStringLiteral("LONG"));
        QCOMPARE(ticket.margin_mode(), QStringLiteral("isolated"));
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void narrow_ticket_layout_keeps_actions_visible() {
        using namespace fincept::screens::crypto;

        CryptoOrderEntry ticket;
        ticket.resize(240, 720);
        ticket.show();
        QTest::qWait(20);

        const auto type_buttons = ticket.findChildren<QPushButton*>(QStringLiteral("cryptoOeTypeBtn"));
        QCOMPARE(type_buttons.size(), 4);
        QVERIFY(type_buttons[0]->geometry().top() < type_buttons[2]->geometry().top());

        for (auto* button : type_buttons) {
            QVERIFY(button->isVisibleTo(&ticket));
            QVERIFY(button->sizeHint().width() <= button->width());
            QVERIFY(button->geometry().left() >= 0);
            QVERIFY(button->geometry().right() < ticket.width());
        }

        for (int i = 0; i < type_buttons.size(); ++i) {
            for (int j = i + 1; j < type_buttons.size(); ++j)
                QVERIFY(!type_buttons[i]->geometry().intersects(type_buttons[j]->geometry()));
        }

        const auto submit = ticket.findChild<QPushButton*>(QStringLiteral("cryptoBuySubmit"));
        QVERIFY(submit);
        QVERIFY(submit->sizeHint().width() <= submit->width());
        QVERIFY(submit->geometry().right() < ticket.width());
    }

    void order_validation() {
        const char* adapter = "fincept::services::prediction::kalshi_ns::KalshiAdapter";
        QCOMPARE(QCoreApplication::translate(adapter, "Kalshi prices are 1-99 cents, got %1 — not sent").arg(102),
                 QStringLiteral("Kalshi 价格须为 1 至 99 美分，收到 102 美分，未发送委托"));
        using namespace fincept::screens::polymarket;
        QCOMPARE(ExchangePresentation::order_label("RESTING"), QStringLiteral("已挂单"));
        QCOMPARE(ExchangePresentation::order_label("queued-v2"), QStringLiteral("queued-v2"));
        fincept::services::prediction::PredictionOrderBook data;
        data.asks = {{0.526, 12.25}, {0.527, 6.15}};
        data.bids = {{0.525, 7.75}};
        PolymarketOrderBook book;
        book.set_data(data);
        QVERIFY(book.toolTip().contains(QStringLiteral("买盘 1 档，卖盘 2 档")));
        book.set_loading();
        QVERIFY(!book.toolTip().contains(QStringLiteral("买盘 1 档")));
    }
};

QTEST_MAIN(CryptoLanguage)
#include "tst_crypto_language.moc"
