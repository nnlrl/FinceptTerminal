#pragma once

// Crypto chart shell. It keeps the crypto screen's feed and timeframe contract
// while using the same KLineChartWidget backend as Equity Trading whenever the
// WebEngine runtime is available. CryptoChart remains the native fallback.

#include "trading/TradingTypes.h"

#include <QVector>
#include <QWidget>

class QLabel;
class QPushButton;

namespace fincept::ui {
class AutoLoadPane;
class KLineChartWidget;
} // namespace fincept::ui

namespace fincept::screens::crypto {

class CryptoChart;

class CryptoChartPanel : public QWidget {
    Q_OBJECT
  public:
    explicit CryptoChartPanel(QWidget* parent = nullptr);

    void set_candles(const QVector<trading::Candle>& candles);
    void append_candles(const QVector<trading::Candle>& candles);
    void clear();
    void set_price_market(const QString& market);

    QString current_timeframe() const;

    void set_loading_text(const QString& text);
    void show_feed_error(const QString& message, const QString& details = QString());
    void set_live_error(const QString& message);
    void recheck_requirements();

    bool using_kline_backend() const { return kline_ != nullptr; }

  signals:
    void timeframe_changed(const QString& tf);
    void feed_wanted(bool retry);

  private:
    void build_kline_backend();
    void set_active_tf(int idx);
    void report_feed_data();
    void set_kline_precision();

    fincept::ui::KLineChartWidget* kline_ = nullptr;
    CryptoChart* fallback_ = nullptr;
    fincept::ui::AutoLoadPane* plot_pane_ = nullptr;
    QLabel* title_label_ = nullptr;
    QPushButton* tf_buttons_[6] = {};

    int active_tf_ = 3; // default "1h"
    static constexpr const char* TF_LABELS[] = {"1m", "5m", "15m", "1h", "4h", "1d"};

    QString price_market_;
    QString live_error_;
    QVector<trading::Candle> candles_;
    bool feed_reported_ = false;
    bool feed_retry_ = false;
};

} // namespace fincept::screens::crypto
