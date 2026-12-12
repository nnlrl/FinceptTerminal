"""Read a research and its current attempt count."""

from ..protocol import Command, UserError, object_schema
from ..research import RESEARCH_ID, get_research


def run(request: dict) -> dict:
    if request.keys() != {"research_id"}:
        raise UserError("invalid_request", "Specify only the research_id returned by create_research.")
    return get_research(request["research_id"])


COMMAND = Command(
    "Read a research name and its current attempt count.",
    object_schema({"research_id": RESEARCH_ID}, ("research_id",)),
    run,
)
