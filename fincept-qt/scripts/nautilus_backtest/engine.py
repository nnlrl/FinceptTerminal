"""Run one Nautilus cash-equity simulation in the isolated worker."""

from collections import deque
from collections.abc import Callable, Iterable, Iterator
from decimal import Decimal
from itertools import groupby

from nautilus_trader.backtest import BacktestEngine, BacktestEngineConfig
from nautilus_trader.execution import FillModel, FixedFeeModel
from nautilus_trader.model import AccountType, Bar, Money, OmsType, OrderFilled, TradeTick
from nautilus_trader.trading import Strategy

from .strategy import StrategyContext


MINUTE_NS = 60_000_000_000
TRADE_BATCH_ROWS = 32_768
MarketEvent = Bar | TradeTick


def trade_batches(events: Iterable[MarketEvent]) -> Iterator[list[MarketEvent]]:
    batch = []
    for event in events:
        # Deliver all equally timed events before the engine flushes timers.
        if len(batch) >= TRADE_BATCH_ROWS and event.ts_init != batch[-1].ts_init:
            yield batch
            batch = []
        batch.append(event)
    if batch:
        yield batch


def run_trades(engine: BacktestEngine, events: Iterable[MarketEvent]) -> None:
    batches = trade_batches(events)
    batch = next(batches)
    start = None
    for following in batches:
        end = batch[-1].ts_init
        engine.add_data(batch)
        engine.run(start=start, end=end, streaming=True)
        if engine.run_finished is not None:
            # A strategy may request shutdown before the history is exhausted.
            return
        engine.clear_data()
        # Start the next batch at the previous end so the engine processes
        # timer callbacks scheduled in the gap before its first trade.
        start = end
        batch = following
    engine.add_data(batch)
    engine.run(start=start)


def minute_marks(events: Iterable[MarketEvent]) -> Iterator[MarketEvent]:
    for _, minute in groupby(events, key=lambda event: event.ts_init // MINUTE_NS):
        yield deque(minute, maxlen=1).pop()


def run_engine(
    context: StrategyContext, strategy: Strategy, read_events: Callable[[], Iterator[MarketEvent]],
    starting_cash: Decimal, fixed_fee: Decimal, *, legacy_equity_timestamps: bool = False,
) -> dict:
    instrument = context.instrument
    currency = instrument.quote_currency
    engine = BacktestEngine(BacktestEngineConfig(bypass_logging=True, run_analysis=False))
    try:
        engine.add_venue(
            instrument.id.venue, OmsType.NETTING, AccountType.CASH,
            [Money.from_decimal(starting_cash, currency)],
            base_currency=currency,
            fill_model=FillModel(random_seed=context.seed),
            fee_model=FixedFeeModel(Money.from_decimal(fixed_fee, currency)),
        )
        engine.add_instrument(instrument)
        engine.add_strategy(strategy)
        if context.bar_type is None:
            run_trades(engine, read_events())
            # The replay stream is immutable. Re-read it after execution to mark
            # only the last actual tick in each UTC minute for current reports.
            marks = read_events()
            if not legacy_equity_timestamps:
                marks = minute_marks(marks)
        else:
            marks = list(read_events())
            engine.add_data(marks)
            engine.run()
        fills = [event for order in engine.cache.orders() for event in order.events()
                 if isinstance(event, OrderFilled)]
        fills.sort(key=lambda event: (event.ts_event, str(event.client_order_id)))
        return ledger(marks, fills, starting_cash, legacy_equity_timestamps=legacy_equity_timestamps)
    finally:
        engine.dispose()


def usd(value: Decimal) -> str:
    return f"{value:.2f}"


def ledger(
    marks: Iterable[MarketEvent], fills: list[OrderFilled], starting_cash: Decimal, *, legacy_equity_timestamps: bool,
) -> dict:
    """Mark the USD cash and share ledger from executed fills at each event close."""
    cash = starting_cash
    shares = Decimal(0)
    fees = Decimal(0)
    index = 0
    curve = []
    for market_event in marks:
        while index < len(fills) and fills[index].ts_event <= market_event.ts_init:
            fill = fills[index]
            quantity = fill.last_qty.as_decimal()
            change = quantity if fill.is_buy else -quantity
            fee = fill.commission.as_decimal()
            shares += change
            fees += fee
            cash -= change * fill.last_px.as_decimal() + fee
            index += 1
        mark = market_event.close if isinstance(market_event, Bar) else market_event.price
        equity = cash + shares * mark.as_decimal()
        # A vendor bar carries the opening bucket as ts_event and closes at ts_init.
        # The ledger includes the closing mark and fills, so it is observable at ts_init.
        timestamp = market_event.ts_event if legacy_equity_timestamps else market_event.ts_init
        curve.append({"ts_event": timestamp, "cash": usd(cash),
                      "position_qty": str(shares), "equity": usd(equity)})
    if index != len(fills):
        raise RuntimeError("Nautilus returned fills after the last market event.")

    return {
        "fills": [
            {
                "ts_event": fill.ts_event,
                "instrument_id": str(fill.instrument_id),
                "side": "BUY" if fill.is_buy else "SELL",
                "quantity": str(fill.last_qty),
                "price": str(fill.last_px),
                "commission": usd(fill.commission.as_decimal()),
            }
            for fill in fills
        ],
        "equity_curve": curve,
        "metrics": {
            "currency": "USD",
            "starting_cash": usd(starting_cash),
            "ending_equity": usd(equity),
            "net_pnl": usd(equity - starting_cash),
            "total_fees": usd(fees),
            "fill_count": len(fills),
        },
    }
