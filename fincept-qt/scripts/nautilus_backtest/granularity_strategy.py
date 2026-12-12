"""Scheduled market orders shared by both arms of the granularity comparison."""

from nautilus_trader.model import OrderSide, Quantity
from nautilus_trader.trading import Strategy


class ScheduledOrders(Strategy):
    def on_start(self):
        if self.context.bar_type is None:
            self.subscribe_trades(self.context.instrument_id)
        else:
            self.subscribe_bars(self.context.bar_type)

    def on_trade(self, tick):
        minute, offset = divmod(tick.ts_event, self.minute_ns)
        if offset >= self.delay_ns:
            self.submit_scheduled(minute)

    def on_bar(self, bar):
        self.submit_scheduled(bar.ts_event // self.minute_ns)

    def submit_scheduled(self, minute):
        side = self.schedule.pop(str(minute), None)
        if side is not None:
            self.submit_order(self.order_factory.market(
                self.context.instrument_id,
                OrderSide.BUY if side == "BUY" else OrderSide.SELL,
                Quantity.from_int(self.shares),
            ))


def make_strategy(context, parameters):
    strategy = ScheduledOrders()
    strategy.context = context
    strategy.schedule = parameters["schedule"]
    strategy.minute_ns = parameters["minute_ns"]
    strategy.delay_ns = parameters["delay_ns"]
    strategy.shares = parameters["shares"]
    return strategy
