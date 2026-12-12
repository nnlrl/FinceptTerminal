"""Read a complete local record or a bounded page of a saved backtest."""

from functools import partial

from ..protocol import Command, UserError, object_schema
from ..report import ARTIFACTS, read_report, read_section, report_directory

ROW_SECTIONS = {"fills", "equity_curve"}
DEFAULT_PAGE_SIZE = 100
MAX_PAGE_SIZE = 1000


def run(request: dict, *, mcp: bool = False) -> dict:
    if "run_id" not in request or request.keys() - {"run_id", "section", "offset", "limit"}:
        raise UserError("invalid_request", "Specify run_id and optionally a report section and page.")
    run_id = request["run_id"]
    if request.keys() == {"run_id"} and not mcp:
        return read_report(run_id)

    section = request.get("section", "index")
    if not isinstance(section, str) or section not in ("index", *ARTIFACTS):
        raise UserError("invalid_request", "Select index, manifest, metrics, fills or equity_curve.")
    directory = report_directory(run_id)
    if section in ROW_SECTIONS:
        offset, limit = request.get("offset", 0), request.get("limit", DEFAULT_PAGE_SIZE)
        if type(offset) is not int or offset < 0 or type(limit) is not int or not 1 <= limit <= MAX_PAGE_SIZE:
            raise UserError("invalid_request", f"Use a nonnegative offset and a limit of 1–{MAX_PAGE_SIZE}.")
        rows = read_section(directory, section)
        end = offset + limit
        return {"run_id": run_id, section: rows[offset:end], "offset": offset, "total": len(rows),
                "next_offset": end if end < len(rows) else None}
    if request.keys() & {"offset", "limit"}:
        raise UserError("invalid_request", "Pagination applies to fills and equity_curve.")
    if section == "index":
        return {"run_id": run_id, "fill_count": len(read_section(directory, "fills")),
                "equity_row_count": len(read_section(directory, "equity_curve"))}
    return {"run_id": run_id, section: read_section(directory, section)}


COMMAND = Command(
    "Read a saved Nautilus backtest. Omit section for row counts over MCP. Request manifest or metrics "
    "by section, or page through fills and equity_curve using next_offset until it is null.",
    object_schema({
        "run_id": {"type": "string", "pattern": "^[a-f0-9]{32}$"},
        "section": {"type": "string", "enum": ["index", *ARTIFACTS]},
        "offset": {"type": "integer", "minimum": 0},
        "limit": {"type": "integer", "minimum": 1, "maximum": MAX_PAGE_SIZE},
    }, ("run_id",)),
    run,
    mcp_run=partial(run, mcp=True),
)
