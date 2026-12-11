"""Sample native strategy. Trade the specified share quantities on numbered bars."""

from nautilus_trader.model import OrderSide, Quantity
from nautilus_trader.trading import Strategy


class ScheduledOrders(Strategy):
    def __init__(self):
        super().__init__()
        self.count = 0

    def on_start(self):
        self.subscribe_bars(self.context.bar_type)

    def on_bar(self, bar):
        self.count += 1
        shares = self.orders.get(str(self.count), 0)
        if shares:
            side = OrderSide.BUY if shares > 0 else OrderSide.SELL
            order = self.order_factory.market(
                self.context.instrument_id, side, Quantity.from_int(abs(shares))
            )
            self.submit_order(order)


def make_strategy(context, parameters):
    strategy = ScheduledOrders()
    strategy.context = context
    strategy.orders = parameters["orders"]
    return strategy
