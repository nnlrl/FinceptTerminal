#pragma once
// Time & Sales — custom-painted live trade tape

#include "ui/market/MarketTypes.h"

#include <QEvent>
#include <QMutex>
#include <QPixmap>
#include <QTimer>
#include <QTimeZone>
#include <QVector>
#include <QWidget>

class QScrollBar;

namespace fincept::ui::market {

class MarketTimeSales : public QWidget {
    Q_OBJECT
  public:
    explicit MarketTimeSales(QWidget* parent = nullptr);

    /// A live print, newest first. Dropped when the tape already holds it (a
    /// print seeded by merge_history() can arrive again on the stream).
    void add_trade(const TradeEntry& trade);
    void amend_trade(const QString& original_id, const TradeEntry& replacement);
    /// Archived sessions can be larger than the live tape's rolling limit.
    void set_trades(const QVector<TradeEntry>& trades, bool complete_session = false);
    void set_time_zone(const QTimeZone& time_zone);
    void set_minute_precision(bool enabled);
    /// Fill the tape with recent prints fetched over REST (any order) without
    /// losing or duplicating the live prints that arrived meanwhile; the result
    /// is sorted newest first.
    void merge_history(const QVector<TradeEntry>& history);
    /// The market the prints come from: its quote asset is the PRICE column's unit.
    void set_price_market(const QString& market);
    /// What the empty tape says instead of "Waiting for trades…" (e.g. why the
    /// live stream is down); empty restores the waiting text.
    void set_status_text(const QString& text);
    void set_show_trade_side(bool show);
    void set_scrollable(bool enabled);

  protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void changeEvent(QEvent* event) override;

  private:
    void rebuild_cache();

    QVector<TradeEntry> trades_;
    QTimeZone time_zone_; // invalid means system local time
    QString price_market_; // empty = unit not known yet
    QString status_text_;  // empty-tape message override ("" = waiting)
    QScrollBar* scroll_ = nullptr;
    bool show_trade_side_ = true;
    bool minute_precision_ = false;
    QPixmap cache_;
    QMutex mutex_;
    bool cache_dirty_ = true;
    QTimer* repaint_timer_ = nullptr;

    static constexpr int ROW_H = 18; // minimum; rows grow with the user's font size
};

} // namespace fincept::ui::market
