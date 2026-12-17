"""Read and statically validate a strategy without importing it."""

import ast
from dataclasses import dataclass
from pathlib import Path
from typing import TYPE_CHECKING

from .historical import RANGE_SELECTOR, SNAPSHOT_SELECTOR, HistoricalSource
from .market_data import data_sources, resolve_source
from .protocol import UserError, object_schema

if TYPE_CHECKING:
    from .market_data import MarketData


MAX_SOURCE_BYTES = 256 * 1024
SOURCE = {"type": "string", "maxLength": MAX_SOURCE_BYTES}
PARAMETERS = {"type": "object"}
LOCAL_STRATEGY = {
    **object_schema({"path": {"type": "string"}, "source": SOURCE, "parameters": PARAMETERS}),
    "oneOf": [{"required": ["path"]}, {"required": ["source"]}],
}
INLINE_STRATEGY = object_schema({"source": SOURCE, "parameters": PARAMETERS}, ("source",))
SYNTHETIC_DATA = object_schema({
    "source": {"type": "string", "enum": ["synthetic_bars"]},
    "symbol": {"type": "string", "pattern": "^[A-Z][A-Z0-9.-]{0,19}$"},
    "prices": {"type": "array", "items": {"type": "string"}, "minItems": 1, "maxItems": 1000},
}, ("source", "symbol", "prices"))
MCP_DATA = {"oneOf": [SYNTHETIC_DATA, RANGE_SELECTOR, SNAPSHOT_SELECTOR]}
LOCAL_FILE_DATA = object_schema({
    "source": {"type": "string", "enum": ["local_file"]},
    "path": {"type": "string"},
    "symbol": {"type": "string"},
    "granularity": {"type": "string"},
    "start_ns": {"type": "integer"},
    "end_ns": {"type": "integer"},
}, ("path", "symbol"))
LOCAL_DATA = {"anyOf": [LOCAL_FILE_DATA, SYNTHETIC_DATA, RANGE_SELECTOR, SNAPSHOT_SELECTOR]}

PRODUCTION_FORBIDDEN = {"nautilus_trader.backtest"}


def enforce_mcp_inputs(request: dict, *, required_data: bool) -> None:
    spec = request.get("strategy")
    if not isinstance(spec, dict) or "path" in spec or "source" not in spec:
        raise UserError("invalid_strategy", "MCP requires inline strategy.source.")
    if required_data or "data" in request:
        data = request.get("data")
        if not isinstance(data, dict):
            raise UserError("invalid_data", "MCP requires a market data selector.")
        source = resolve_source(data)
        if source == "synthetic_bars" and data.keys() == {"source", "symbol", "prices"}:
            return
        adapter = data_sources().get(source)
        if not isinstance(adapter, HistoricalSource):
            raise UserError("invalid_data", "MCP requires a managed catalog selector or inline synthetic_bars.")
        adapter.validate_selector({**data, "source": source})


@dataclass(frozen=True)
class PreparedStrategy:
    source: bytes
    spec: dict


def prepare_strategy(spec: dict) -> PreparedStrategy:
    strategy = read_strategy(spec)
    validate_source(strategy.source)
    return strategy


def read_strategy(spec: dict) -> PreparedStrategy:
    if spec.keys() - {"path", "source", "parameters"} or not isinstance(spec.get("parameters", {}), dict):
        raise UserError("invalid_strategy", "Specify a strategy and an optional parameters object.")
    if ("path" in spec) == ("source" in spec):
        raise UserError("invalid_strategy", "Specify either strategy.source or strategy.path.")
    spec = {**spec, "parameters": spec.get("parameters", {})}
    if "source" in spec:
        source = spec["source"]
        if not isinstance(source, str) or len(source) > MAX_SOURCE_BYTES:
            raise UserError("invalid_strategy", "strategy.source must be Python text of at most 256 KiB.")
        try:
            content = source.encode("utf-8")
        except UnicodeError as exc:
            raise UserError("invalid_strategy", "strategy.source must be valid Unicode text.") from exc
    else:
        path = spec["path"]
        if not isinstance(path, str) or not path:
            raise UserError("invalid_strategy", "strategy.path must name a local Python file.")
        try:
            path = Path(path).expanduser().resolve()
            if path.suffix != ".py" or not path.is_file():
                raise ValueError("strategy.path must name a regular Python file")
            spec["path"] = str(path)
            with path.open("rb") as stream:
                content = stream.read(MAX_SOURCE_BYTES + 1)
        except (OSError, ValueError, RuntimeError) as exc:
            raise UserError("invalid_strategy", f"Cannot read strategy: {exc}.") from exc
    if not content or len(content) > MAX_SOURCE_BYTES:
        raise UserError("invalid_strategy", "The strategy must contain at most 256 KiB of Python source.")
    return PreparedStrategy(content, spec)


def diagnostic(kind: str, message: str, line: int = 1, column: int = 1) -> dict:
    return {"kind": kind, "message": message, "line": line, "column": column}


def at_node(node: ast.AST, kind: str, message: str) -> dict:
    return diagnostic(kind, message, node.lineno, node.col_offset + 1)


def raise_diagnostics(diagnostics: list[dict]) -> None:
    if diagnostics:
        first = diagnostics[0]
        message = f"Line {first['line']}, column {first['column']}: {first['message']}"
        raise UserError("invalid_strategy", message, details={"diagnostics": diagnostics})


def validate_source(source: bytes) -> ast.Module:
    try:
        tree = ast.parse(source, filename="strategy.py")
        compile(tree, "strategy.py", "exec")
    except (SyntaxError, ValueError, RecursionError) as exc:
        raise_diagnostics([diagnostic(
            "syntax", getattr(exc, "msg", str(exc)),
            getattr(exc, "lineno", None) or 1, getattr(exc, "offset", None) or 1,
        )])

    issues = []
    factories = [node for node in tree.body if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
                 and node.name == "make_strategy"]
    if not factories:
        issues.append(diagnostic("interface", "Define make_strategy(context, parameters) at module scope."))
    else:
        factory = factories[-1]
        args = factory.args
        if (len(factories) != 1 or isinstance(factory, ast.AsyncFunctionDef) or factory.decorator_list
                or len(args.posonlyargs) + len(args.args) != 2 or args.vararg is not None
                or any(default is None for default in args.kw_defaults)):
            issues.append(at_node(factory, "interface", "Use one synchronous, undecorated make_strategy(context, parameters) factory."))

    for node in ast.walk(tree):
        imports = []
        if isinstance(node, ast.Import):
            imports = [item.name for item in node.names]
        elif isinstance(node, ast.ImportFrom):
            imports = [node.module or "", *(f"{node.module}.{item.name}" for item in node.names)]
        if any(name == prefix or name.startswith(prefix + ".")
               for prefix in PRODUCTION_FORBIDDEN for name in imports):
            issues.append(at_node(node, "backtest_only", "Use the shared trading interfaces and remove the backtest-only import."))
    raise_diagnostics(issues)
    return tree


def validate_data_references(tree: ast.Module, data: "MarketData | None" = None) -> None:
    from nautilus_trader.model import Bar, TradeTick

    issues = []
    event_type = Bar if data is not None and data.bar_type is not None else TradeTick
    for node in tree.body:
        if isinstance(node, ast.Assign):
            targets = node.targets
        elif isinstance(node, ast.AnnAssign) and node.value is not None:
            targets = [node.target]
        else:
            continue
        if not any(isinstance(target, ast.Name) and target.id == "REQUIRES_DATA" for target in targets):
            continue
        try:
            requirements = ast.literal_eval(node.value)
            if (not isinstance(requirements, dict) or requirements.keys() - {"instrument_ids", "columns"}
                    or any(not isinstance(values, (list, tuple)) or not all(isinstance(value, str) for value in values)
                           for values in requirements.values())):
                raise ValueError
        except (TypeError, ValueError, RecursionError):
            issues.append(at_node(node, "data_reference", "REQUIRES_DATA must be a literal object listing instrument_ids and columns."))
            continue
        if data is not None:
            missing_cols = {name for name in requirements.get("columns", [])
                            if name.startswith("_") or not hasattr(event_type, name)}
            missing_ids = set(requirements.get("instrument_ids", [])) - {str(data.instrument.id)}
            if missing_cols or missing_ids:
                missing = ", ".join(sorted(missing_cols | missing_ids))
                issues.append(at_node(node, "data_reference", f"Absent from the selected market data: {missing}."))
    event_types = {"on_bar": Bar, "on_trade": TradeTick}
    for cls in (node for node in ast.walk(tree) if isinstance(node, ast.ClassDef)):
        for node in cls.body:
            if not isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef)):
                continue
            if node.name == "on_trade_tick":
                issues.append(at_node(node, "interface", "Nautilus dispatches trades to on_trade(self, trade)."))
                continue
            if node.name not in event_types:
                continue
            args = node.args.posonlyargs + node.args.args
            if len(args) < 2:
                issues.append(at_node(node, "interface", f"{node.name} must accept the event argument."))
                continue
            for attribute in ast.walk(node):
                if (isinstance(attribute, ast.Attribute) and isinstance(attribute.value, ast.Name)
                        and attribute.value.id == args[1].arg
                        and not hasattr(event_types[node.name], attribute.attr)):
                    issues.append(at_node(attribute, "data_reference", f"{node.name} has no event field '{attribute.attr}'."))
    raise_diagnostics(issues)
