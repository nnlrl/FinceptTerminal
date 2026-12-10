#include "ui/market/EquityMarketPanel.h"

#include "datahub/DataHub.h"
#include "services/equity_market_data/AlpacaIexService.h"
#include "services/equity_market_data/ChinaEquityService.h"
#include "services/equity_market_data/ChinaTradeArchiveScheduler.h"
#include "storage/ChinaTradeArchive.h"
#include "ui/market/MarketOrderBook.h"
#include "ui/market/MarketTimeSales.h"
#include "ui/theme/Spacing.h"

#include <QComboBox>
#include <QDateEdit>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimeZone>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace fincept::ui::market {
namespace {

constexpr int kHistoryRows = 80;
using services::equity::IexChannel;
using services::equity::ChinaEquityChannel;
using services::equity::ChinaArchiveDay;
using services::equity::china_archive_day;
using services::equity::china_archive_today;
using services::equity::china_archive_read_pool;
using services::equity::CnTradeSnapshot;
using storage::ChinaTradeArchive;

class ArchiveDatesCombo final : public QComboBox {
    Q_OBJECT
  public:
    ArchiveDatesCombo(std::function<void()> refresh, QWidget* parent)
        : QComboBox(parent), refresh_(std::move(refresh)) {}

    void showPopup() override {
        refresh_();
        QComboBox::showPopup();
    }

  private:
    std::function<void()> refresh_;
};

TradeEntry as_tape_entry(const trading::TradeData& print) {
    return {print.id, print.side, print.price, print.amount, print.timestamp};
}

} // namespace

EquityMarketPanel::EquityMarketPanel(View view, QWidget* parent) : QWidget(parent), view_(view) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(spacing::SM, spacing::XS, spacing::SM, spacing::XS);
    layout->setSpacing(spacing::SM);

    heading_ = new QLabel(this);
    heading_->setWordWrap(true);
    heading_->setObjectName("equityMarketSource");
    layout->addWidget(heading_);

    if (view_ == View::Trades) {
        auto* controls = new QHBoxLayout;
        controls->setSpacing(spacing::SM);
        archive_dates_ = new ArchiveDatesCombo([this] { refresh_china_history_dates(); }, this);
        archive_dates_->setAccessibleName(tr("A-share split-trade session"));
        archive_dates_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        archive_dates_->setMinimumContentsLength(26);
        archive_dates_->hide();
        controls->addWidget(archive_dates_);
        connect(archive_dates_, &QComboBox::activated, this, [this](int index) {
            const auto date = archive_dates_->itemData(index).toDate();
            if (date.isValid())
                lookup_china_history(date);
            else
                resume_live();
        });

        date_ = new QDateEdit(QDateTime::currentDateTimeUtc()
                                  .toTimeZone(QTimeZone("America/New_York")).date(), this);
        date_->setCalendarPopup(true);
        date_->setDisplayFormat("yyyy-MM-dd");
        date_->setAccessibleName(tr("Trading date in New York"));
        history_ = new QPushButton(tr("Load session"), this);
        older_ = new QPushButton(tr("Older trades"), this);
        older_->setEnabled(false);
        live_ = new QPushButton(tr("Live"), this);
        live_->setEnabled(false);
        controls->addWidget(date_);
        controls->addWidget(history_);
        controls->addWidget(older_);
        controls->addWidget(live_);
        controls->addStretch();
        layout->addLayout(controls);
        connect(history_, &QPushButton::clicked, this, &EquityMarketPanel::lookup_history);
        connect(older_, &QPushButton::clicked, this, [this] { load_history_page(next_page_); });
        connect(date_, &QDateEdit::dateChanged, this, [this] { resume_live(); });
        connect(live_, &QPushButton::clicked, this, &EquityMarketPanel::resume_live);

        tape_ = new MarketTimeSales(this);
        tape_->setObjectName("equityIexTradeTape");
        tape_->setMinimumHeight(70);
        tape_->set_show_trade_side(false);
        layout->addWidget(tape_, 1);
    } else {
        book_ = new MarketOrderBook(this);
        book_->setObjectName("equityIexTopOfBook");
        book_->set_book_only();
        book_->setMinimumHeight(78);
        layout->addWidget(book_, 1);
    }

    status_ = new QLabel(this);
    status_->setObjectName("equityMarketStatus");
    status_->setWordWrap(true);
    auto* status_row = new QHBoxLayout;
    status_row->setSpacing(spacing::SM);
    status_row->addWidget(status_, 1);
    retry_ = new QPushButton(tr("Retry"), this);
    status_row->addWidget(retry_);
    layout->addLayout(status_row);
    connect(retry_, &QPushButton::clicked, this, &EquityMarketPanel::retry);
    set_status({});
}

void EquityMarketPanel::set_iex_symbol(const QString& ticker) {
    set_symbol(services::equity::iex_symbol(ticker), false);
}

void EquityMarketPanel::set_cn_symbol(const QString& ticker) {
    set_symbol(services::equity::china_equity_symbol(ticker), true);
}

void EquityMarketPanel::set_symbol(const QString& next, bool china) {
    if (next == symbol_ && china == china_ && !topic_.isEmpty())
        return;
    datahub::DataHub::instance().unsubscribe(this);
    symbol_ = next;
    china_ = china;
    const auto cn_channel = view_ == View::Trades ? ChinaEquityChannel::Trades : ChinaEquityChannel::Book;
    if (symbol_.isEmpty())
        topic_.clear();
    else if (china_)
        topic_ = services::equity::china_equity_topic(cn_channel, symbol_);
    else
        topic_ = services::equity::iex_topic(view_ == View::Trades ? IexChannel::Trades : IexChannel::Book, symbol_);
    const auto market = symbol_ + (china_ ? "/CNY" : "/USD");
    ++request_id_;
    ++archive_dates_request_id_;
    historical_ = false;
    if (tape_) {
        tape_->set_scrollable(false);
        older_->setEnabled(false);
        next_page_.clear();
        history_->setEnabled(!symbol_.isEmpty());
        live_->setEnabled(false);
        date_->setEnabled(!symbol_.isEmpty());
        date_->setVisible(!china_);
        archive_dates_->setVisible(china_ && !symbol_.isEmpty());
        archive_dates_->clear();
        if (china_ && !symbol_.isEmpty()) {
            archive_dates_->addItem(tr("Live"));
            refresh_china_history_dates();
        }
        history_->setVisible(!china_);
        older_->setVisible(!china_);
        live_->setVisible(!china_);
        tape_->set_show_trade_side(china_);
        tape_->set_status_text({});
        tape_->set_time_zone(china_ ? QTimeZone("Asia/Shanghai") : QTimeZone());
        tape_->set_price_market(market);
    } else {
        book_->set_price_market(market);
    }
    update_heading();
    if (china_) {
        const auto pause = services::equity::china_equity_session_status(symbol_, QDateTime::currentDateTimeUtc());
        reset_data(pause.isEmpty() ? tr("Waiting for A-share data…") : pause);
    } else {
        reset_data(symbol_.isEmpty() ? tr("IEX data is available for U.S. equities.")
                                     : tr("Waiting for IEX data…"));
    }
    if (isVisible())
        subscribe();
}

void EquityMarketPanel::update_heading() {
    if (tape_)
        tape_->set_minute_precision(china_ && historical_);
    const auto channel = tape_ ? ChinaEquityChannel::Trades : ChinaEquityChannel::Book;
    const auto label = china_ ? services::equity::china_equity_label(channel)
                              : (tape_ ? services::equity::iex_trade_label() : services::equity::iex_book_label());
    if (china_ && tape_) {
        heading_->setText(historical_ ? tr("%1 · Local split-trade archive · Shanghai time · Size in lots").arg(symbol_)
                                      : tr("%1 · %2").arg(symbol_, label));
    } else {
        heading_->setText(tape_ ? tr("%1 · %2 · Time in local timezone").arg(symbol_, label)
                               : tr("%1 · %2").arg(symbol_, label));
    }
}

void EquityMarketPanel::reset_data(const QString& message) {
    if (tape_)
        tape_->set_trades({});
    else
        book_->clear();
    set_status(message);
}

void EquityMarketPanel::set_status(const QString& text, bool can_retry) {
    status_->setText(text);
    status_->setVisible(!text.isEmpty());
    retry_->setVisible(can_retry);
}

void EquityMarketPanel::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (china_ && tape_ && !symbol_.isEmpty()) {
        refresh_china_history_dates();
        const auto date = archive_dates_->currentData().toDate();
        if (historical_ && date.isValid())
            lookup_china_history(date);
    }
    if (!historical_)
        subscribe();
}

void EquityMarketPanel::hideEvent(QHideEvent* event) {
    datahub::DataHub::instance().unsubscribe(this);
    QWidget::hideEvent(event);
}

void EquityMarketPanel::subscribe() {
    if (topic_.isEmpty() || historical_)
        return;
    auto& hub = datahub::DataHub::instance();
    hub.subscribe_errors(this, topic_, [this](const QString& error) {
        if (historical_)
            return;
        reset_data({});
        set_status(error, !china_ ||
                              services::equity::china_equity_session_open(symbol_, QDateTime::currentDateTimeUtc()));
    });
    hub.subscribe(this, topic_, [this](const QVariant& value) {
        if (historical_)
            return;
        if (china_ && (!services::equity::china_equity_session_open(symbol_, QDateTime::currentDateTimeUtc()) ||
                       !datahub::DataHub::instance().last_error(topic_).isEmpty()))
            return;
        if (tape_ && china_ && value.canConvert<CnTradeSnapshot>()) {
            const auto snapshot = value.value<CnTradeSnapshot>();
            const auto& trades = snapshot.trades;
            QVector<TradeEntry> entries;
            entries.reserve(trades.size());
            for (auto it = trades.crbegin(); it != trades.crend(); ++it)
                entries.append({{}, it->side, it->price, it->lots, 0, it->exchange_time});
            tape_->set_trades(entries);
            set_status(entries.isEmpty() ? tr("No displayed Eastmoney split trades.") : QString());
        } else if (tape_ && !china_ && value.canConvert<QVector<trading::TradeData>>()) {
            const auto trades = value.value<QVector<trading::TradeData>>();
            for (const auto& print : trades) {
                if (print.replaces_id.isEmpty())
                    tape_->add_trade(as_tape_entry(print));
                else
                    tape_->amend_trade(print.replaces_id, as_tape_entry(print));
            }
            if (!trades.isEmpty())
                set_status({});
        } else if (book_ && value.canConvert<trading::OrderBookData>()) {
            const auto quote = value.value<trading::OrderBookData>();
            book_->set_data(quote.bids, quote.asks, quote.spread, quote.spread_pct);
            set_status(quote.bids.isEmpty() && quote.asks.isEmpty()
                           ? (china_ ? tr("No displayed Tencent quote.") : tr("No displayed IEX quote."))
                           : QString());
        }
    });
}

void EquityMarketPanel::retry() {
    if (china_) {
        const auto pause = services::equity::china_equity_session_status(symbol_, QDateTime::currentDateTimeUtc());
        set_status(pause.isEmpty() ? tr("Waiting for A-share data…") : pause);
        services::equity::ChinaEquityService::instance().retry(topic_);
    } else {
        set_status(tr("Waiting for IEX data…"));
        services::equity::AlpacaIexService::instance().retry();
    }
}

void EquityMarketPanel::refresh_china_history_dates() {
    const auto now = QDateTime::currentDateTimeUtc();
    const auto today = china_archive_today(now);
    if (symbol_.isEmpty() || !today.isValid())
        return;
    const auto first = today.addYears(-1);
    const auto id = ++archive_dates_request_id_;
    QtConcurrent::run(&china_archive_read_pool(), [symbol = symbol_, first, today] {
        return ChinaTradeArchive::dates(symbol, first, today);
    }).then(this, [this, id, first, today, now](const Result<QSet<QDate>>& archived) {
        if (id != archive_dates_request_id_)
            return;
        const auto selected = archive_dates_->currentData().toDate();
        const auto previous_label = archive_dates_->currentText();
        int row = 1; // The first row is always Live.
        for (auto date = today; date >= first; date = date.addDays(-1)) {
            const auto state = china_archive_day(date, now);
            const bool saved = archived.is_ok() && archived.value().contains(date);
            if (!saved && state == ChinaArchiveDay::Closed)
                continue;
            const auto day = date.toString(Qt::ISODate);
            auto label = day;
            if (archived.is_err())
                label = tr("%1 · Archive unavailable").arg(day);
            else if (!saved) {
                switch (state) {
                    case ChinaArchiveDay::Ended:
                        label = tr("%1 · Missing archive").arg(day);
                        break;
                    case ChinaArchiveDay::AwaitingClose:
                        label = tr("%1 · Awaiting close").arg(day);
                        break;
                    case ChinaArchiveDay::UnknownCalendar:
                        label = tr("%1 · Calendar unverified").arg(day);
                        break;
                    case ChinaArchiveDay::Closed:
                        break;
                }
            }
            if (archive_dates_->itemData(row).toDate() == date) {
                if (archive_dates_->itemText(row) != label)
                    archive_dates_->setItemText(row, label);
            } else {
                archive_dates_->insertItem(row, label, date);
            }
            ++row;
        }
        while (archive_dates_->count() > row)
            archive_dates_->removeItem(row);
        const int index = archive_dates_->findData(selected);
        if (index >= 0) {
            archive_dates_->setCurrentIndex(index);
            if (historical_ && selected.isValid() && archive_dates_->itemText(index) != previous_label)
                lookup_china_history(selected);
        } else if (historical_) {
            resume_live();
        }
    });
}

void EquityMarketPanel::lookup_china_history(QDate date) {
    const auto id = ++request_id_;
    historical_ = true;
    datahub::DataHub::instance().unsubscribe(this);
    tape_->set_scrollable(true);
    tape_->set_status_text({});
    update_heading();
    const auto day = date.toString(Qt::ISODate);
    reset_data(tr("%1 · Loading local archive…").arg(day));

    QtConcurrent::run(&china_archive_read_pool(), [symbol = symbol_, date] {
        return ChinaTradeArchive::load(symbol, date);
    }).then(this, [this, date, day, id](const Result<std::optional<ChinaTradeArchive::Trades>>& archived) {
        if (id != request_id_)
            return;
        tape_->set_status_text(tr("No saved split trades."));
        if (archived.is_err()) {
            set_status(tr("The local archive for %1 could not be read.").arg(day));
            return;
        }
        if (!archived.value()) {
            switch (china_archive_day(date, QDateTime::currentDateTimeUtc())) {
                case ChinaArchiveDay::Closed:
                    set_status(tr("%1 · Market closed.").arg(day));
                    break;
                case ChinaArchiveDay::AwaitingClose:
                    set_status(tr("%1 · Waiting for the post-close archive.").arg(day));
                    break;
                case ChinaArchiveDay::UnknownCalendar:
                    set_status(tr("%1 · Trading calendar unverified.").arg(day));
                    break;
                case ChinaArchiveDay::Ended:
                    set_status(tr("%1 · Missing local archive.").arg(day));
                    break;
            }
            return;
        }

        const auto& trades = *archived.value();
        QVector<TradeEntry> entries;
        entries.reserve(trades.size());
        for (auto it = trades.crbegin(); it != trades.crend(); ++it)
            entries.append(as_tape_entry(*it));
        tape_->set_trades(entries, true);
        if (entries.isEmpty()) {
            tape_->set_status_text(tr("Saved session with no split trades."));
            set_status(day);
        } else {
            const auto source = trades.front().source == "TongDaXin" ? tr("TongDaXin") : trades.front().source;
            set_status(tr("%1 · %2 · %n archived split trade(s)", nullptr, static_cast<int>(entries.size()))
                           .arg(day, source));
        }
    });
}

void EquityMarketPanel::lookup_history() {
    if (symbol_.isEmpty() || china_)
        return;
    const QTimeZone ny("America/New_York");
    const QDate trading_date = date_->date();
    const QDateTime start(trading_date, QTime(0, 0), ny);
    const QDateTime end = qMin(QDateTime(trading_date.addDays(1), QTime(0, 0), ny),
                               QDateTime::currentDateTimeUtc());
    if (start >= end) {
        set_status(tr("Choose a trading date up to today in New York."));
        return;
    }

    historical_ = true;
    tape_->set_scrollable(true);
    live_->setEnabled(true);
    datahub::DataHub::instance().unsubscribe(this);
    history_start_ = start;
    history_end_ = end;
    next_page_.clear();
    load_history_page({});
}

void EquityMarketPanel::load_history_page(const QString& page_token) {
    older_->setEnabled(false);
    reset_data(tr("Loading IEX session…"));
    const auto id = ++request_id_;
    const auto trading_date = history_start_.date();
    services::equity::AlpacaIexService::instance().history(
        symbol_, history_start_, history_end_, kHistoryRows, page_token, this,
        [this, id, trading_date](auto prints, const QString& next_page, const QString& error) {
            if (id != request_id_)
                return;
            if (!error.isEmpty()) {
                set_status(error);
                older_->setEnabled(!next_page_.isEmpty());
                return;
            }
            next_page_ = next_page;
            older_->setEnabled(!next_page_.isEmpty());
            QVector<TradeEntry> entries;
            entries.reserve(prints.size());
            for (const auto& print : prints)
                entries.append(as_tape_entry(print));
            tape_->set_trades(entries);
            set_status(entries.isEmpty() ? tr("No IEX trades in this page for %1.").arg(trading_date.toString(Qt::ISODate))
                                         : tr("%1 ET · %2 trades").arg(trading_date.toString(Qt::ISODate))
                                                                  .arg(entries.size()));
        });
}

void EquityMarketPanel::resume_live() {
    if (!historical_)
        return;
    ++request_id_;
    historical_ = false;
    live_->setEnabled(false);
    older_->setEnabled(false);
    next_page_.clear();
    tape_->set_scrollable(false);
    tape_->set_status_text({});
    update_heading();
    if (china_) {
        archive_dates_->setCurrentIndex(0);
        const auto pause = services::equity::china_equity_session_status(symbol_, QDateTime::currentDateTimeUtc());
        reset_data(pause.isEmpty() ? tr("Waiting for A-share data…") : pause);
    } else {
        reset_data(tr("Waiting for IEX data…"));
    }
    if (isVisible())
        subscribe();
}

} // namespace fincept::ui::market

#include "EquityMarketPanel.moc"
