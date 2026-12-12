from collections import deque

from nautilus_trader.model import OrderSide, Quantity
from nautilus_trader.trading import Strategy


class MovingAverageCross(Strategy):
    def __init__(self, context):
        super().__init__()
        self.context = context
        self.closes = deque(maxlen=3)
        self.previous_difference = None
        self.holding = False

    def on_start(self):
        self.subscribe_bars(self.context.bar_type)

    def on_bar(self, bar):
        self.closes.append(bar.close.as_decimal())
        if len(self.closes) < 3:
            return

        oldest, middle, newest = self.closes
        # Scale both averages by six to compare them without division.
        difference = 3 * (middle + newest) - 2 * (oldest + middle + newest)
        previous = self.previous_difference
        self.previous_difference = difference
        if previous is None:
            return

        if not self.holding and previous <= 0 < difference:
            side = OrderSide.BUY
        elif self.holding and previous >= 0 > difference:
            side = OrderSide.SELL
        else:
            return

        self.submit_order(
            self.order_factory.market(
                self.context.instrument_id, side, Quantity.from_int(3)
            )
        )
        self.holding = side == OrderSide.BUY


def make_strategy(context, parameters):
    return MovingAverageCross(context)
