from collections import deque

from nautilus_trader.model import OrderSide, Quantity
from nautilus_trader.trading import Strategy


class BreakoutFilter(Strategy):
    def __init__(self, context):
        super().__init__()
        self.context = context
        self.previous_closes = deque(maxlen=3)
        self.holding = False

    def on_start(self):
        self.subscribe_bars(self.context.bar_type)

    def on_bar(self, bar):
        close = bar.close.as_decimal()
        history = self.previous_closes
        side = None

        if self.holding:
            if close < min(history[-2], history[-1]):
                side = OrderSide.SELL
        elif len(history) == 3 and close > max(history) and close - history[-1] >= 3:
            side = OrderSide.BUY

        if side is not None:
            order = self.order_factory.market(
                self.context.instrument_id, side, Quantity.from_int(4)
            )
            self.submit_order(order)
            self.holding = side == OrderSide.BUY

        history.append(close)


def make_strategy(context, parameters):
    return BreakoutFilter(context)
