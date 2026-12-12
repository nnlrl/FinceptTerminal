"""Open a research for related backtest attempts."""

from ..protocol import Command, UserError, object_schema
from ..research import NAME, create_research


def run(request: dict) -> dict:
    if request.keys() != {"name"}:
        raise UserError("invalid_request", "Specify only the research name.")
    return create_research(request["name"])


COMMAND = Command(
    "Open a named research to count related backtest attempts.",
    object_schema({"name": NAME}, ("name",)),
    run,
)
