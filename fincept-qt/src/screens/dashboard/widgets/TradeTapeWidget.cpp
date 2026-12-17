#include "screens/dashboard/widgets/TradeTapeWidget.h"

#include "datahub/DataHub.h"
#include "datahub/DataHubMetaTypes.h"
#include "screens/dashboard/widgets/DashboardFormat.h"
#include "services/equity_market_data/AlpacaIexService.h"
#include "services/equity_market_data/ChinaEquityService.h"
#include "trading/TradingTypes.h"
#include "ui/theme/Spacing.h"
#include "ui/theme/Theme.h"

#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimer>

#include <algorithm>

namespace fincept::screens::widgets {

namespace {
// A busy pair delivers a trade batch every ~100 ms; never redraw faster.
constexpr qint64 kTradeTapeMinRenderMs = 100;
using services::equity::ChinaEquityChannel;
using services::equity::CnTradeSnapshot;
} // namespace

TradeTapeWidget::TradeTapeWidget(const QJsonObject& cfg, QWidget* parent) : BaseWidget(tr("TRADES"), parent) {
    auto* vl = content_layout();
    vl->setContentsMargins(ui::spacing::MD, ui::spacing::SM, ui::spacing::MD, ui::spacing::SM);
    vl->setSpacing(ui::spacing::SM);

    stream_status_ = new QLabel(this);
    stream_status_->setObjectName("iexTradeTapeStatus");
    stream_status_->setWordWrap(true);
    stream_status_->hide();
    vl->addWidget(stream_status_);

    table_ = new QTableWidget(0, 3, this);
    table_->setHorizontalHeaderLabels({tr("Time"), tr("Price"), tr("Size")});
    table_->verticalHeader()->setVisible(false);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionMode(QAbstractItemView::NoSelection);
    table_->setShowGrid(false);
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    vl->addWidget(table_, 1);

    // Title-bar refresh = "retry" (it was wired to nothing). Unsubscribe +
    // subscribe makes ExchangeSessionManager re-sync the stream for this pair.
    connect(this, &BaseWidget::refresh_requested, this, [this]() {
        if (!isVisible())
            return; // showEvent() subscribes; never keep a hidden tile subscribed
        if (exchange_ == "alpaca-iex") {
            services::equity::AlpacaIexService::instance().retry();
            return;
        }
        if (exchange_ == "eastmoney") {
            services::equity::ChinaEquityService::instance().retry(
                services::equity::china_equity_topic(ChinaEquityChannel::Trades, pair_));
            return;
        }
        hub_resubscribe();
    });

    set_configurable(true);
    apply_styles();
    apply_config(cfg);
}

QJsonObject TradeTapeWidget::config() const {
    QJsonObject o;
    o.insert("exchange", exchange_);
    o.insert("pair", pair_);
    o.insert("max_rows", max_rows_);
    return o;
}

void TradeTapeWidget::apply_config(const QJsonObject& cfg) {
    exchange_ = cfg.value("exchange").toString("kraken").trimmed().toLower();
    if (exchange_ != "kraken" && exchange_ != "hyperliquid" && exchange_ != "alpaca-iex" && exchange_ != "eastmoney")
        exchange_ = "kraken";
    pair_ = cfg.value("pair").toString("BTC/USD").trimmed();
    if (exchange_ == "alpaca-iex")
        pair_ = services::equity::iex_symbol(pair_);
    else if (exchange_ == "eastmoney")
        pair_ = services::equity::china_equity_symbol(pair_);
    else if (pair_.isEmpty())
        pair_ = "BTC/USD";
    max_rows_ = qBound(5, cfg.value("max_rows").toInt(20), 200);
    // Name the stream in the title: two tapes on different pairs were both
    // just "TRADES".
    update_title();

    stream_status_->hide();
    trades_.clear();
    render_all();

    if (isVisible())
        hub_resubscribe();
}

void TradeTapeWidget::hub_resubscribe() {
    auto& hub = datahub::DataHub::instance();
    hub.unsubscribe(this);
    const bool iex = exchange_ == "alpaca-iex";
    const bool china = exchange_ == "eastmoney";
    if ((iex || china) && pair_.isEmpty()) {
        untrack_topics();
        set_error(china ? services::equity::china_equity_session_status(pair_, QDateTime::currentDateTimeUtc())
                        : tr("Choose a U.S. stock symbol."));
        return;
    }
    const QString topic = iex ? services::equity::iex_topic(services::equity::IexChannel::Trades, pair_)
                        : china ? services::equity::china_equity_topic(ChinaEquityChannel::Trades, pair_)
                                : QStringLiteral("ws:") + exchange_ + QStringLiteral(":trades:") + pair_;
    // Nothing on the tape yet: show the loading state, so a pair that never
    // trades (unknown on this exchange, stream down) ends in the watchdog's
    // "No data yet" instead of a silent empty grid.
    if (trades_.isEmpty())
        set_loading(true);
    // The stream's own error ("kraken: connection refused", "unknown pair") is
    // published on the topic's error channel: shown in place of the spinner /
    // the watchdog's generic "No data yet" while the tape is empty.
    track_topics({topic});
    on_topic_errors_changed();
    hub.subscribe(this, topic, [this, topic](const QVariant& v) {
        if (exchange_ == "eastmoney" &&
            (!services::equity::china_equity_session_open(pair_, QDateTime::currentDateTimeUtc()) ||
             !datahub::DataHub::instance().last_error(topic).isEmpty()))
            return;
        if (v.isValid())
            note_topic_value(topic);
        on_trade(v);
    });
    hub_active_ = true;
}

void TradeTapeWidget::hub_unsubscribe_all() {
    datahub::DataHub::instance().unsubscribe(this);
    hub_active_ = false;
}

void TradeTapeWidget::showEvent(QShowEvent* e) {
    BaseWidget::showEvent(e);
    if (!hub_active_)
        hub_resubscribe();
}

void TradeTapeWidget::hideEvent(QHideEvent* e) {
    BaseWidget::hideEvent(e);
    if (hub_active_)
        hub_unsubscribe_all();
}

void TradeTapeWidget::on_topic_errors_changed() {
    if (exchange_ != "alpaca-iex" && exchange_ != "eastmoney")
        return;
    const auto topic = exchange_ == "eastmoney"
                           ? services::equity::china_equity_topic(ChinaEquityChannel::Trades, pair_)
                           : services::equity::iex_topic(services::equity::IexChannel::Trades, pair_);
    const QString error = datahub::DataHub::instance().last_error(topic);
    stream_status_->setText(error);
    stream_status_->setVisible(!error.isEmpty());
    if (!error.isEmpty()) {
        trades_.clear();
        render_all();
    }
}

void TradeTapeWidget::on_trade(const QVariant& v) {
    using fincept::trading::TradeData;
    if (exchange_ == "eastmoney" && v.canConvert<CnTradeSnapshot>()) {
        // Replace the window on each poll, preserving identical rows within it.
        const auto snapshot = v.value<CnTradeSnapshot>();
        trades_.clear();
        full_render_required_ = true;
        for (auto it = snapshot.trades.crbegin(); it != snapshot.trades.crend() && trades_.size() < max_rows_; ++it)
            trades_.append({{}, it->side, it->price, it->lots, 0, it->exchange_time});
        if (trades_.isEmpty()) {
            stream_status_->setText(tr("No displayed Eastmoney split trades."));
            stream_status_->show();
            request_render();
            return;
        }
    } else if (v.metaType() == QMetaType::fromType<QVector<TradeData>>()) {
        for (const auto& td : v.value<QVector<TradeData>>())
            apply_trade(td);
    } else if (v.canConvert<TradeData>()) {
        apply_trade(v.value<TradeData>());
    } else {
        return;
    }
    stream_status_->hide();
    request_render();
}

void TradeTapeWidget::apply_trade(const fincept::trading::TradeData& td) {
    ui::market::TradeEntry entry{td.id, td.side, td.price, td.amount,
                                td.timestamp > 0 ? td.timestamp : QDateTime::currentMSecsSinceEpoch()};
    if (!td.replaces_id.isEmpty()) {
        full_render_required_ |= ui::market::amend_trade(trades_, td.replaces_id, entry);
        return;
    }
    if (exchange_ == "alpaca-iex" && !td.id.isEmpty() &&
        std::any_of(trades_.cbegin(), trades_.cend(), [&td](const auto& trade) { return trade.id == td.id; }))
        return;
    trades_.prepend(std::move(entry));
    while (trades_.size() > max_rows_)
        trades_.removeLast();
    unrendered_ = std::min(unrendered_ + 1, max_rows_);
}

void TradeTapeWidget::request_render() {
    if (render_armed_)
        return;
    render_armed_ = true;
    const qint64 since = last_render_.isValid() ? last_render_.elapsed() : kTradeTapeMinRenderMs;
    const int delay = since >= kTradeTapeMinRenderMs ? 0 : static_cast<int>(kTradeTapeMinRenderMs - since);
    // `this` as context: the pending render is dropped if the widget dies first.
    QTimer::singleShot(delay, this, [this]() {
        render_armed_ = false;
        render();
    });
}

void TradeTapeWidget::fill_row(int row, const ui::market::TradeEntry& t, const QColor& buy, const QColor& sell) {
    auto cell = [this, row](int column) {
        QTableWidgetItem* item = table_->item(row, column);
        if (!item) {
            item = new QTableWidgetItem;
            table_->setItem(row, column, item);
        }
        return item;
    };
    const QColor col = t.side.isEmpty() ? QColor(ui::colors::TEXT_PRIMARY())
                                       : t.side.compare("buy", Qt::CaseInsensitive) == 0 ? buy : sell;
    cell(0)->setText(t.display_time().toString("HH:mm:ss"));
    QTableWidgetItem* px = cell(1);
    // Shared dashboard price format: a sub-dollar coin printed "0.12" / "0.00".
    px->setText(dash_fmt::price(t.price, exchange_ == "alpaca-iex" ? pair_ + "/USD" : exchange_ == "eastmoney" ? pair_ + "/CNY" : pair_));
    px->setForeground(col);
    px->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    QTableWidgetItem* sz = cell(2);
    sz->setText((exchange_ == "alpaca-iex" || exchange_ == "eastmoney") ? dash_fmt::quantity(t.amount) : QString::number(t.amount, 'f', 4));
    sz->setForeground(col);
    sz->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
}

void TradeTapeWidget::render() {
    // The table mirrors trades_ as of the last render; since then `fresh` trades
    // were prepended and the tail trimmed to max_rows_. Shift the existing rows
    // down instead of re-creating every cell (up to 600 items per tick).
    const int n = static_cast<int>(trades_.size());
    const int fresh = std::min(unrendered_, n);
    if (full_render_required_ || fresh >= max_rows_ || fresh >= n) {
        render_all(); // every visible row is new anyway
        return;
    }
    unrendered_ = 0;
    last_render_.start();
    if (fresh > 0) {
        auto* model = table_->model();
        model->insertRows(0, fresh);
        const int overflow = table_->rowCount() - n;
        if (overflow > 0)
            model->removeRows(n, overflow);
        const QColor buy = ui::colors::POSITIVE();
        const QColor sell = ui::colors::NEGATIVE();
        for (int i = 0; i < fresh; ++i)
            fill_row(i, trades_[i], buy, sell);
    }
    set_loading(false);
}

void TradeTapeWidget::render_all() {
    full_render_required_ = false;
    unrendered_ = 0;
    last_render_.start();
    const int n = static_cast<int>(trades_.size());
    table_->setRowCount(n);
    const QColor buy = ui::colors::POSITIVE();
    const QColor sell = ui::colors::NEGATIVE();
    for (int i = 0; i < n; ++i)
        fill_row(i, trades_[i], buy, sell);
    // An empty resync (config / theme / language) must not drop the loading or
    // "No data yet" state that hub_resubscribe() / the watchdog put up.
    if (n > 0)
        set_loading(false);
}

QDialog* TradeTapeWidget::make_config_dialog(QWidget* parent) {
    auto* dlg = new QDialog(parent);
    dlg->setWindowTitle(tr("Configure — Trades"));
    auto* form = new QFormLayout(dlg);

    auto* ex = new QComboBox(dlg);
    ex->addItem("Kraken", "kraken");
    ex->addItem("Hyperliquid", "hyperliquid");
    ex->addItem(tr("U.S. stocks (Alpaca IEX)"), "alpaca-iex");
    ex->addItem(tr("China A-shares (Eastmoney)"), "eastmoney");
    ex->setCurrentIndex(ex->findData(exchange_));
    form->addRow(tr("Market"), ex);

    auto* pair = new QLineEdit(dlg);
    pair->setText(pair_);
    const auto update_placeholder = [ex, pair] {
        const auto market = ex->currentData().toString();
        pair->setPlaceholderText(market == "alpaca-iex" ? tr("e.g. AAPL")
                                : market == "eastmoney" ? tr("e.g. 000001.SZ") : tr("e.g. BTC/USD"));
    };
    update_placeholder();
    connect(ex, &QComboBox::currentIndexChanged, dlg, update_placeholder);
    form->addRow(tr("Symbol or pair"), pair);

    auto* spin = new QSpinBox(dlg);
    spin->setRange(5, 200);
    spin->setValue(max_rows_);
    form->addRow(tr("Max rows"), spin);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dlg);
    form->addRow(buttons);

    connect(buttons, &QDialogButtonBox::accepted, dlg, [this, dlg, ex, pair, spin]() {
        QJsonObject cfg;
        const auto market = ex->currentData().toString();
        if (market == "eastmoney" && services::equity::china_equity_symbol(pair->text()).isEmpty()) {
            pair->setFocus();
            return;
        }
        cfg.insert("exchange", market);
        cfg.insert("pair", pair->text().trimmed());
        cfg.insert("max_rows", spin->value());
        apply_config(cfg);
        emit config_changed(config());
        dlg->accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
    return dlg;
}

void TradeTapeWidget::on_theme_changed() {
    apply_styles();
    render_all(); // existing rows keep their buy/sell colours otherwise
}

void TradeTapeWidget::apply_styles() {
    set_css_cached(stream_status_, QStringLiteral("color:%1;").arg(ui::colors::DANGER()));
    set_css_cached(table_,
        QString("QTableWidget{background:transparent;color:%1;gridline-color:%2;font-size:" + fincept::ui::fonts::px(-4) + "px;border:none;}"
                "QHeaderView::section{background:%3;color:%4;border:none;border-bottom:1px solid %2;"
                "padding:2px 4px;font-size:" + fincept::ui::fonts::px(-5) + "px;font-weight:bold;}"
                "QTableWidget::item{padding:2px 4px;}")
            .arg(ui::colors::TEXT_PRIMARY(), ui::colors::BORDER_DIM(), ui::colors::BG_RAISED(),
                 ui::colors::TEXT_SECONDARY()));
}

void TradeTapeWidget::update_title() {
    const QString source = exchange_ == "alpaca-iex" ? services::equity::iex_trade_label()
                           : exchange_ == "eastmoney" ? services::equity::china_equity_label(ChinaEquityChannel::Trades)
                                                      : exchange_.toUpper();
    set_title(tr("TRADES · %1 · %2").arg(source, pair_));
}

void TradeTapeWidget::retranslateUi() {
    BaseWidget::retranslateUi();
    update_title();
    render_all(); // re-renders header + side labels in the new language
}

} // namespace fincept::screens::widgets
