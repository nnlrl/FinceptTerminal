## Native Python interface

The submission is one UTF-8 Python source file, with a Nautilus `Strategy` subclass and a top-level `make_strategy(context, parameters)` function returning an instance. The tool supplies an empty `parameters` dictionary and a context with `bar_type` and `instrument_id`. Call `super().__init__()` in the constructor. The engine calls `on_start` once and `on_bar(self, bar)` for each completed bar after subscribing. Store per-run state in instance attributes and read the exact USD close with `bar.close.as_decimal()` (a Python `Decimal`). Python standard-library arithmetic and collections are available. The strategy runs offline with a restricted read-only filesystem.

```python
from nautilus_trader.model import OrderSide, Quantity
from nautilus_trader.trading import Strategy


class Example(Strategy):
    def __init__(self, context):
        super().__init__()
        self.context = context
        self.bought = False

    def on_start(self):
        self.subscribe_bars(self.context.bar_type)

    def on_bar(self, bar):
        if not self.bought and bar.close.as_decimal() == 50:
            order = self.order_factory.market(
                self.context.instrument_id, OrderSide.BUY, Quantity.from_int(1)
            )
            self.submit_order(order)
            self.bought = True


def make_strategy(context, parameters):
    return Example(context)
```

Use `OrderSide.SELL` with a positive whole-share quantity when selling.
