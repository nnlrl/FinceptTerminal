"""The JSON command and error contract."""

from dataclasses import dataclass
from importlib import import_module
from pkgutil import iter_modules
from typing import Callable


class UserError(Exception):
    def __init__(self, code: str, message: str):
        super().__init__(message)
        self.code = code


@dataclass(frozen=True)
class Command:
    description: str
    schema: dict
    run: Callable[[dict], dict]
    exposure: str = "mcp"


def modules(package):
    """Discover bundled modules without accepting names or paths from input."""
    for info in sorted(iter_modules(package.__path__)):
        if not info.name.startswith("_") and not info.ispkg:
            yield import_module(f"{package.__name__}.{info.name}")


def object_schema(properties: dict, required: tuple = ()) -> dict:
    return {
        "type": "object",
        "properties": properties,
        "required": list(required),
        "additionalProperties": False,
    }


def discover_commands(package) -> dict[str, Command]:
    return {module.__name__.rsplit(".", 1)[1]: module.COMMAND for module in modules(package)}
