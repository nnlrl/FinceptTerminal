"""Translate the experiment's JSON rules to one ordinary Nautilus Strategy."""

from decimal import Decimal
import json
import re


INFIX = {"+", "-", "*", "/", ">", ">=", "<", "<=", "==", "!=", "and", "or"}
NAMES = {"bar", "close", "order"}
NAME = re.compile(r"[A-Za-z_][A-Za-z_0-9]*")


def expect(condition, path, description):
    if not condition:
        raise ValueError(f"{path}: {description}")


def name_ok(name, scope):
    return isinstance(name, str) and NAME.fullmatch(name) and name not in scope


def constant(value, path):
    if type(value) is bool:
        return str(value)
    expect(type(value) in (int, Decimal), path, "expected a number or boolean")
    number = Decimal(value)
    expect(number.is_finite() and -100 <= number.adjusted() <= 100, path, "number out of range")
    return f"Decimal({str(number)!r})"


def expression(node, scope, path, depth=0):
    expect(depth <= 40, path, "expression nesting limit exceeded")
    if isinstance(node, str):
        expect(node in scope, path, f"unknown name {node!r}")
        return f"values[{node!r}]"
    if not isinstance(node, list):
        return constant(node, path)

    expect(node and isinstance(node[0], str), path, "expected an operator")
    op, *args = node
    if op == "at":
        expect(len(args) == 1 and type(args[0]) is int and 0 <= args[0] < 1000,
               path, "at expects one literal integer offset from 0 to 999")
        return f"self.history[-{1 + args[0]}]"
    arity = 2 if op in INFIX | {"max", "min"} else {"not": 1, "if": 3}.get(op)
    expect(arity is not None and len(args) == arity, path, f"invalid operands for {op!r}")
    parts = [expression(arg, scope, f"{path}[{index}]", depth + 1)
             for index, arg in enumerate(args, 1)]
    if op in INFIX:
        return f"({parts[0]} {op} {parts[1]})"
    if op in {"max", "min"}:
        return f"{op}({parts[0]}, {parts[1]})"
    if op == "not":
        return f"(not {parts[0]})"
    return f"({parts[1]} if {parts[0]} else {parts[2]})"


def unique_pairs(pairs):
    obj = {}
    for key, value in pairs:
        expect(key not in obj, "$", f"duplicate field {key!r}")
        obj[key] = value
    return obj


def compile_spec(source):
    """Validate the study grammar and return Python source for the shared CLI."""
    expect(len(source.encode("utf-8")) <= 32768, "$", "specification exceeds 32 KiB")
    spec = json.loads(source, parse_float=Decimal, object_pairs_hook=unique_pairs)
    expect(isinstance(spec, dict) and spec.keys() == {"state", "let", "rules", "update"},
           "$", "expected state, let, rules and update")
    state, bindings, rules, updates = (spec[key] for key in ("state", "let", "rules", "update"))
    expect(isinstance(state, dict), "$.state", "expected an object")
    expect(isinstance(bindings, list), "$.let", "expected a list")
    expect(isinstance(rules, list), "$.rules", "expected a list")
    expect(isinstance(updates, dict), "$.update", "expected an object")
    scope = set(NAMES) - {"order"}

    initial = []
    for name, value in state.items():
        path = f"$.state.{name}"
        expect(name_ok(name, NAMES), path, "invalid or reserved name")
        initial.append(f"{name!r}: {constant(value, path)}")
        scope.add(name)

    body = []
    for index, entry in enumerate(bindings):
        path = f"$.let[{index}]"
        expect(isinstance(entry, list) and len(entry) == 2, path, "expected [name, expression]")
        name, term = entry
        expect(name_ok(name, scope | NAMES), path, "invalid, duplicate or reserved name")
        body.append(f"values[{name!r}] = {expression(term, scope, path + '[1]')}")
        scope.add(name)

    body.append("shares = 0")
    for index, rule in enumerate(rules):
        path = f"$.rules[{index}]"
        expect(isinstance(rule, dict) and rule.keys() == {"when", "shares"},
               path, "expected when and shares")
        shares = rule["shares"]
        expect(type(shares) is int and 0 < abs(shares) <= 1000, path + ".shares",
               "expected a nonzero signed integer of at most 1,000 shares")
        term = expression(rule["when"], scope, path + ".when")
        body.append(f"{'elif' if index else 'if'} {term}:")
        body.append(f"    shares = {shares}")
    body.append("values['order'] = shares")

    new_values = []
    for name, term in updates.items():
        path = f"$.update.{name}"
        expect(name in state, path, "updates must refer to declared state")
        new_values.append(f"{name!r}: {expression(term, scope | {'order'}, path)}")
    body.append("self.state.update({" + ", ".join(new_values) + "})")

    code = "".join(f"        {line}\n" for line in body)
    return f"""from decimal import Decimal
from nautilus_trader.model import OrderSide, Quantity
from nautilus_trader.trading import Strategy


class DeclarativeStrategy(Strategy):
    def __init__(self, context):
        super().__init__()
        self.context = context
        self.history = []
        self.state = {{{", ".join(initial)}}}

    def on_start(self):
        self.subscribe_bars(self.context.bar_type)

    def on_bar(self, bar):
        close = bar.close.as_decimal()
        self.history.append(close)
        values = dict(self.state, bar=len(self.history), close=close)
{code}        if shares:
            side = OrderSide.BUY if shares > 0 else OrderSide.SELL
            order = self.order_factory.market(
                self.context.instrument_id, side, Quantity.from_int(abs(shares))
            )
            self.submit_order(order)


def make_strategy(context, parameters):
    return DeclarativeStrategy(context)
"""
