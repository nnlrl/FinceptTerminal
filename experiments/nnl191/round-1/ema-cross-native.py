from fractions import Fraction

from nautilus_trader.model import OrderSide, Quantity
from nautilus_trader.trading import Strategy


class EmaCrossStrategy(Strategy):
    def __init__(self, context):
        super().__init__()
        self.context = context
        self.ema = None
        self.previous_close = None
        self.holding = False

    def on_start(self):
        self.subscribe_bars(self.context.bar_type)

    def on_bar(self, bar):
        close = Fraction(bar.close.as_decimal())
        if self.ema is None:
            self.ema = close
            self.previous_close = close
            return

        previous_ema = self.ema
        previous_close = self.previous_close
        self.ema = (close + previous_ema) / 2
        self.previous_close = close

        if not self.holding and previous_close <= previous_ema and close > self.ema:
            side = OrderSide.BUY
        elif self.holding and previous_close >= previous_ema and close < self.ema:
            side = OrderSide.SELL
        else:
            return

        order = self.order_factory.market(
            self.context.instrument_id, side, Quantity.from_int(5)
        )
        self.submit_order(order)
        self.holding = side == OrderSide.BUY


def make_strategy(context, parameters):
    return EmaCrossStrategy(context)
