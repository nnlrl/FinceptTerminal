from nautilus_trader.model import OrderSide, Quantity
from nautilus_trader.trading import Strategy


class LossCooldownStrategy(Strategy):
    def __init__(self, context):
        super().__init__()
        self.context = context
        self.entry_price = None
        self.cooldown_remaining = 0

    def on_start(self):
        self.subscribe_bars(self.context.bar_type)

    def on_bar(self, bar):
        close = bar.close.as_decimal()
        if self.entry_price is not None:
            if close >= 102 or close <= self.entry_price - 2:
                self.submit_market_order(OrderSide.SELL)
                if close < self.entry_price:
                    self.cooldown_remaining = 2
                self.entry_price = None
            return

        if self.cooldown_remaining:
            self.cooldown_remaining -= 1
            return

        if close <= 98:
            self.submit_market_order(OrderSide.BUY)
            self.entry_price = close

    def submit_market_order(self, side):
        order = self.order_factory.market(
            self.context.instrument_id, side, Quantity.from_int(3)
        )
        self.submit_order(order)


def make_strategy(context, parameters):
    return LossCooldownStrategy(context)
