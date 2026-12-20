#include "screens/crypto_trading/CryptoChartPanel.h"

#include "screens/crypto_trading/CryptoChart.h"
#include "screens/crypto_trading/CryptoTypes.h"
#include "ui/charts/KLineChartWidget.h"
#include "ui/formatting/NumberFormat.h"
#include "ui/theme/Theme.h"
#include "ui/widgets/AutoLoadPane.h"
#include "ui/widgets/LoadingSkeleton.h"
#include "ui/widgets/Requirements.h"

#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace fincept::screens::crypto {

constexpr const char* CryptoChartPanel::TF_LABELS[];

namespace {

bool valid_candle(const trading::Candle& c) {
    return c.timestamp > 0 && c.open > 0.0 && c.high > 0.0 && c.low > 0.0 && c.close > 0.0 && c.low <= c.high &&
           c.open <= c.high && c.close <= c.high;
}

QJsonObject candle_json(const trading::Candle& c) {
    QJsonObject out;
    // Crypto Candle timestamps are epoch milliseconds. KLineChartWidget accepts
    // epoch seconds and converts them to milliseconds for klinecharts.
    out[QStringLiteral("timestamp")] = static_cast<double>(c.timestamp / 1000);
    out[QStringLiteral("open")] = c.open;
    out[QStringLiteral("high")] = c.high;
    out[QStringLiteral("low")] = c.low;
    out[QStringLiteral("close")] = c.close;
    out[QStringLiteral("volume")] = c.volume;
    return out;
}

QJsonArray candle_array(const QVector<trading::Candle>& candles) {
    QJsonArray out;
    for (const auto& c : candles) {
        if (valid_candle(c))
            out.append(candle_json(c));
    }
    return out;
}

} // namespace

CryptoChartPanel::CryptoChartPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("cryptoChartPanel"));
    setMinimumHeight(280);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    // Probe the same backend used by Equity Trading. KLineChartWidget only
    // creates WebEngine after it is shown, so this check is safe at construction.
    auto* candidate = new fincept::ui::KLineChartWidget(this);
    if (candidate->is_available()) {
        kline_ = candidate;
        build_kline_backend();
        kline_->set_timezone(QStringLiteral("UTC"));
    } else {
        delete candidate;
        fallback_ = new CryptoChart(this);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        layout->addWidget(fallback_);
        connect(fallback_, &CryptoChart::timeframe_changed, this, &CryptoChartPanel::timeframe_changed);
        connect(fallback_, &CryptoChart::feed_wanted, this, &CryptoChartPanel::feed_wanted);
    }
}

void CryptoChartPanel::build_kline_backend() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* header = new QWidget(this);
    header->setObjectName(QStringLiteral("cryptoChartHeader"));
    auto* h_layout = new QHBoxLayout(header);
    h_layout->setContentsMargins(10, 4, 10, 4);
    h_layout->setSpacing(2);

    title_label_ = new QLabel(tr("CHART"), header);
    title_label_->setObjectName(QStringLiteral("cryptoChartTitle"));
    h_layout->addWidget(title_label_);
    h_layout->addSpacing(8);

    for (int i = 0; i < 6; ++i) {
        tf_buttons_[i] = new QPushButton(QString::fromLatin1(TF_LABELS[i]), header);
        tf_buttons_[i]->setObjectName(QStringLiteral("cryptoTfBtn"));
        tf_buttons_[i]->setCursor(Qt::PointingHandCursor);
        tf_buttons_[i]->setFocusPolicy(Qt::NoFocus);
        tf_buttons_[i]->setProperty("active", i == active_tf_);
        connect(tf_buttons_[i], &QPushButton::clicked, this, [this, i]() { set_active_tf(i); });
        h_layout->addWidget(tf_buttons_[i]);
    }
    h_layout->addStretch();
    layout->addWidget(header);

    plot_pane_ = new fincept::ui::AutoLoadPane(this);
    plot_pane_->set_feed_mode(true);
    plot_pane_->skeleton()->set_shape(fincept::ui::LoadingSkeleton::Shape::Chart);
    plot_pane_->set_loading_text(tr("Loading price history…"));
    plot_pane_->set_requirements({fincept::ui::Requirement::python()});
    plot_pane_->set_content(kline_);
    layout->addWidget(plot_pane_, 1);
    plot_pane_->set_feed_subscription([this]() { emit feed_wanted(std::exchange(feed_retry_, false)); },
                                      [this]() { feed_retry_ = plot_pane_->isVisible(); });
}

QString CryptoChartPanel::current_timeframe() const {
    if (fallback_)
        return fallback_->current_timeframe();
    return QString::fromLatin1(TF_LABELS[active_tf_]);
}

void CryptoChartPanel::set_active_tf(int idx) {
    if (idx < 0 || idx >= 6)
        return;
    const bool changed = active_tf_ != idx;
    active_tf_ = idx;
    for (int i = 0; i < 6; ++i) {
        if (!tf_buttons_[i])
            continue;
        tf_buttons_[i]->setProperty("active", i == idx);
        if (auto* style = tf_buttons_[i]->style()) {
            style->unpolish(tf_buttons_[i]);
            style->polish(tf_buttons_[i]);
        }
    }
    if (changed)
        emit timeframe_changed(QString::fromLatin1(TF_LABELS[idx]));
}

void CryptoChartPanel::set_price_market(const QString& market) {
    price_market_ = market;
    if (fallback_) {
        fallback_->set_price_market(market);
        return;
    }
    set_kline_precision();
}

void CryptoChartPanel::set_kline_precision() {
    if (!kline_)
        return;
    const double reference = candles_.isEmpty() ? 1.0 : candles_.last().close;
    const int decimals = fincept::ui::formatting::price_decimals(reference, pair_price_fmt(price_market_));
    kline_->set_price_precision(decimals, 4);
}

void CryptoChartPanel::set_candles(const QVector<trading::Candle>& candles) {
    if (fallback_) {
        fallback_->set_candles(candles);
        return;
    }

    candles_ = candles;
    const QJsonArray data = candle_array(candles_);
    if (!data.isEmpty())
        kline_->set_candles(data);
    set_kline_precision();
    if (!candles_.isEmpty()) {
        feed_reported_ = false;
        report_feed_data();
    }
}

void CryptoChartPanel::append_candles(const QVector<trading::Candle>& candles) {
    if (fallback_) {
        fallback_->append_candles(candles);
        return;
    }

    bool rebuild = false;
    QVector<trading::Candle> accepted;
    accepted.reserve(candles.size());
    for (const auto& candle : candles) {
        if (!valid_candle(candle))
            continue;
        if (candles_.isEmpty() || candle.timestamp > candles_.last().timestamp) {
            candles_.append(candle);
            accepted.append(candle);
        } else if (candle.timestamp == candles_.last().timestamp) {
            candles_.last() = candle;
            accepted.append(candle);
        }
    }

    if (candles_.size() > 240) {
        candles_.remove(0, candles_.size() - 120);
        rebuild = true;
    }
    if (rebuild) {
        const QJsonArray data = candle_array(candles_);
        if (!data.isEmpty())
            kline_->set_candles(data);
    } else {
        for (const auto& candle : accepted)
            kline_->update_candle(candle_json(candle));
    }
    if (!accepted.isEmpty()) {
        set_kline_precision();
        report_feed_data();
    }
}

void CryptoChartPanel::clear() {
    candles_.clear();
    feed_reported_ = false;
    if (fallback_) {
        fallback_->clear();
        return;
    }
    kline_->clear();
}

void CryptoChartPanel::report_feed_data() {
    if (feed_reported_ || !plot_pane_)
        return;
    feed_reported_ = true;
    plot_pane_->feed_data(QJsonValue(static_cast<qint64>(candles_.size())));
    if (!live_error_.isEmpty())
        plot_pane_->feed_error(live_error_, QString(), tr("Live prices unavailable"));
}

void CryptoChartPanel::set_loading_text(const QString& text) {
    if (fallback_)
        fallback_->set_loading_text(text);
    else if (plot_pane_)
        plot_pane_->set_loading_text(text);
}

void CryptoChartPanel::show_feed_error(const QString& message, const QString& details) {
    if (fallback_) {
        fallback_->show_feed_error(message, details);
        return;
    }
    if (!plot_pane_)
        return;
    feed_reported_ = false;
    plot_pane_->feed_error(message, details, tr("No price history"));
}

void CryptoChartPanel::set_live_error(const QString& message) {
    if (fallback_) {
        fallback_->set_live_error(message);
        return;
    }
    if (!plot_pane_ || message == live_error_)
        return;
    live_error_ = message;
    feed_reported_ = false;
    if (message.isEmpty()) {
        if (!candles_.isEmpty())
            report_feed_data();
        return;
    }
    plot_pane_->feed_error(message, QString(), tr("Live prices unavailable"));
}

void CryptoChartPanel::recheck_requirements() {
    if (fallback_)
        fallback_->recheck_requirements();
    else if (plot_pane_)
        plot_pane_->recheck_requirements();
}

} // namespace fincept::screens::crypto
