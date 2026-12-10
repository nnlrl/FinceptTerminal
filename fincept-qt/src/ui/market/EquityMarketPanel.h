#pragma once

#include <QDateTime>
#include <QWidget>

class QComboBox;
class QDateEdit;
class QLabel;
class QPushButton;

namespace fincept::ui::market {

class MarketOrderBook;
class MarketTimeSales;

/// The trade tape and order book used for an independent market data feed.
/// This panel has no connection to the equity order-entry ticket.
class EquityMarketPanel : public QWidget {
    Q_OBJECT
  public:
    enum class View { Trades, Book };

    explicit EquityMarketPanel(View view, QWidget* parent = nullptr);
    void set_iex_symbol(const QString& symbol);
    void set_cn_symbol(const QString& symbol);
    void retry();

  protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

  private:
    void set_symbol(const QString& symbol, bool china);
    void subscribe();
    void lookup_history();
    void refresh_china_history_dates();
    void lookup_china_history(QDate date);
    void update_heading();
    void load_history_page(const QString& page_token);
    void resume_live();
    void reset_data(const QString& message);
    void set_status(const QString& text, bool can_retry = false);

    View view_;
    QString symbol_;
    QString topic_;
    QLabel* heading_ = nullptr;
    QLabel* status_ = nullptr;
    MarketOrderBook* book_ = nullptr;
    MarketTimeSales* tape_ = nullptr;
    QComboBox* archive_dates_ = nullptr;
    QDateEdit* date_ = nullptr;
    QPushButton* history_ = nullptr;
    QPushButton* older_ = nullptr;
    QPushButton* live_ = nullptr;
    QPushButton* retry_ = nullptr;
    QDateTime history_start_;
    QDateTime history_end_;
    QString next_page_;
    bool historical_ = false;
    bool china_ = false;
    quint64 request_id_ = 0;
    quint64 archive_dates_request_id_ = 0;
};

} // namespace fincept::ui::market
