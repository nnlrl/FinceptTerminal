from collections import deque

from nautilus_trader.model import OrderSide, Quantity
from nautilus_trader.trading import Strategy


class TrailingReentry(Strategy):
    def __init__(self, context):
        super().__init__()
        self.context = context
        self.previous_closes = deque(maxlen=2)
        self.highest_close = None
        self.entry_eligible = True

    def on_start(self):
        self.subscribe_bars(self.context.bar_type)

    def on_bar(self, bar):
        close = bar.close.as_decimal()
        if self.highest_close is not None:
            self.highest_close = max(self.highest_close, close)
            if self.highest_close - close >= 3 or close <= 99:
                self.submit_market_order(OrderSide.SELL)
                self.highest_close = None
                self.entry_eligible = False
        elif not self.entry_eligible:
            if close <= 100:
                self.entry_eligible = True
        elif (
            len(self.previous_closes) == 2
            and close >= 101
            and close > max(self.previous_closes)
        ):
            self.submit_market_order(OrderSide.BUY)
            self.highest_close = close

        self.previous_closes.append(close)

    def submit_market_order(self, side):
        order = self.order_factory.market(
            self.context.instrument_id, side, Quantity.from_int(6)
        )
        self.submit_order(order)


def make_strategy(context, parameters):
    return TrailingReentry(context)
