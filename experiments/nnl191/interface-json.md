## Declarative JSON interface

The submission is one UTF-8 JSON object with these fields:

- `state` maps variable names to initial numbers or booleans, created anew per run.
- `let` is a list of pairs `[name, expression]`. Bindings are evaluated in list order every bar. These names are local to the bar.
- `rules` is a list of objects with a `when` expression and a `shares` integer literal. The first true rule supplies the order and later rules are skipped. Positive shares buy and negative shares sell. The signed order is available to updates as `order` (zero if no order).
- `update` maps state names to expressions, evaluated **after** rule selection. Updates all see the old state, the current bar's `let` values and `order`, and commit simultaneously. Omitted state variables retain their previous values.

An expression can be a JSON number, boolean, name string, or a list whose first element is an operator string. Use identifier names, disjoint across state and local bindings. Built-in names are `bar` (one-based bar number), `close` (current close), and `order` (update only). Examples of operator expressions:

| Expression | Meaning |
| --- | --- |
| `["at", 1]` | Close one bar ago. Offset zero is current. An unavailable historical bar raises an error. |
| `["+", "close", 1]`, `["-", "close", 1]` | Addition, subtraction |
| `["*", "close", 0.5]`, `["/", "close", 2]` | Multiplication, division |
| `["max", "x", "close"]`, `["min", "x", "close"]` | Maximum, minimum of two expressions |
| `[">", "close", 50]` | Comparison. Also supports `>=`, `<`, `<=`, `==`, `!=`. |
| `["and", [">", "bar", 1], [">", "close", ["at", 1]]]` | Short-circuit boolean conjunction. Also supports `or` (two operands) and `not` (one operand). |
| `["if", ["==", "bar", 1], "close", ["at", 1]]` | Conditional expression. Only the selected branch is evaluated. |

Use `bar` checks and lazy expressions before accessing unavailable history, including inside `let` bindings. Numeric evaluation uses decimal arithmetic.

```json
{
  "state": {"bought": false},
  "let": [["at_target", ["==", "close", 50]]],
  "rules": [{"when": ["and", ["not", "bought"], "at_target"], "shares": 1}],
  "update": {"bought": ["or", "bought", [">", "order", 0]]}
}
```
