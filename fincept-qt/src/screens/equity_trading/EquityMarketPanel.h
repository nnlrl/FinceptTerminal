#pragma once

#include <QDateTime>
#include <QWidget>

class QDateEdit;
class QLabel;
class QPushButton;

namespace fincept::screens::crypto {
class CryptoOrderBook;
class CryptoTimeSales;
}

namespace fincept::screens::equity {

/// The trade tape and order book used for an independent market data feed.
/// This panel has no connection to the equity order-entry ticket.
class EquityMarketPanel : public QWidget {
    Q_OBJECT
  public:
    enum class View { Trades, Book };

    explicit EquityMarketPanel(View view, QWidget* parent = nullptr);
    void set_iex_symbol(const QString& symbol);
    void retry();

  protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

  private:
    void subscribe();
    void lookup_history();
    void load_history_page(const QString& page_token);
    void resume_live();
    void reset_data(const QString& message);
    void set_status(const QString& text, bool can_retry = false);

    View view_;
    QString symbol_;
    QString topic_;
    QLabel* heading_ = nullptr;
    QLabel* status_ = nullptr;
    crypto::CryptoOrderBook* book_ = nullptr;
    crypto::CryptoTimeSales* tape_ = nullptr;
    QDateEdit* date_ = nullptr;
    QPushButton* history_ = nullptr;
    QPushButton* older_ = nullptr;
    QPushButton* live_ = nullptr;
    QPushButton* retry_ = nullptr;
    QDateTime history_start_;
    QDateTime history_end_;
    QString next_page_;
    bool historical_ = false;
    quint64 request_id_ = 0;
};

} // namespace fincept::screens::equity
