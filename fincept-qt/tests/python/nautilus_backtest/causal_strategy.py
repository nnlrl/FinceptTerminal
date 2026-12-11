"""Buy when a bar is at or below $100, exit on the first bar above $120."""

import random

from nautilus_trader.model import OrderSide, Quantity
from nautilus_trader.trading import Strategy


class ThresholdOrders(Strategy):
    def __init__(self):
        super().__init__()
        self.entered = False
        self.exited = False

    def on_start(self):
        self.subscribe_bars(self.context.bar_type)

    def on_bar(self, bar):
        price = bar.close.as_decimal()
        if not self.entered and price <= 100:
            side = OrderSide.BUY
            self.entered = True
        elif self.entered and not self.exited and price > 120:
            side = OrderSide.SELL
            self.exited = True
        else:
            return
        order = self.order_factory.market(
            self.context.instrument_id, side, Quantity.from_int(self.quantity)
        )
        self.submit_order(order)


def make_strategy(context, parameters):
    strategy = ThresholdOrders()
    strategy.context = context
    strategy.quantity = random.randint(1, 20)
    return strategy
