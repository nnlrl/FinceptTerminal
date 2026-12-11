"""Describe the available JSON commands and their exposure."""

from .. import commands
from ..protocol import Command, UserError, discover_commands, object_schema


def run(request: dict, *, mcp: bool = False) -> dict:
    if request:
        raise UserError("invalid_request", "describe expects an empty JSON object.")
    return {"commands": [
        {
            "name": name,
            "description": command.description,
            "inputSchema": (command.mcp_schema or command.schema) if mcp else command.schema,
            "exposure": command.exposure,
        }
        for name, command in discover_commands(commands).items()
        if not mcp or command.exposure == "mcp"
    ]}


COMMAND = Command("Describe the available Nautilus backtest commands.", object_schema({}), run, exposure="local")
