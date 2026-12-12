from nautilus_trader.model import OrderSide, Quantity
from nautilus_trader.trading import Strategy


class HysteresisStrategy(Strategy):
    def __init__(self, context):
        super().__init__()
        self.context = context
        self.holding = False

    def on_start(self):
        self.subscribe_bars(self.context.bar_type)

    def on_bar(self, bar):
        close = bar.close.as_decimal()
        if not self.holding and close <= 98:
            side = OrderSide.BUY
        elif self.holding and close >= 103:
            side = OrderSide.SELL
        else:
            return

        order = self.order_factory.market(
            self.context.instrument_id, side, Quantity.from_int(2)
        )
        self.submit_order(order)
        self.holding = side == OrderSide.BUY


def make_strategy(context, parameters):
    return HysteresisStrategy(context)
