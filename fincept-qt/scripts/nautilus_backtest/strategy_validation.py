"""Snapshot the source of a local strategy before loading it."""

from dataclasses import dataclass
from pathlib import Path

from .protocol import UserError


@dataclass(frozen=True)
class PreparedStrategy:
    source: bytes
    spec: dict


def prepare_strategy(spec: dict) -> PreparedStrategy:
    if spec.keys() - {"path", "parameters"}:
        raise UserError("invalid_strategy", "Unknown strategy field.")
    path = spec.get("path")
    params = spec.get("parameters", {})
    if not isinstance(path, str) or not path or not isinstance(params, dict):
        raise UserError("invalid_strategy", "Specify a local strategy.path and an optional strategy.parameters object.")
    try:
        path = Path(path).expanduser().resolve()
        if path.suffix != ".py" or not path.is_file():
            raise ValueError("strategy.path must name a local Python file")
        return PreparedStrategy(path.read_bytes(), {"path": str(path), "parameters": params})
    except (OSError, ValueError) as exc:
        raise UserError("invalid_strategy", f"Could not read strategy: {exc}") from exc
