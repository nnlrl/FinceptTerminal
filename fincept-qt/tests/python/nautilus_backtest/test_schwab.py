"""Offline CLI checks using synthetic Schwab quote-service payloads."""

import json
from pathlib import Path

import pytest


SCRIPTS = Path(__file__).resolve().parents[3] / "scripts"


@pytest.fixture
def cli(tmp_path, monkeypatch):
    monkeypatch.syspath_prepend(str(SCRIPTS))
    monkeypatch.setenv("FINCEPT_DATA_DIR", str(tmp_path))
    monkeypatch.delenv("FINCEPT_NAUTILUS_SCHWAB_STATUS", raising=False)
    monkeypatch.delenv("FINCEPT_NAUTILUS_SCHWAB_ACCESS_TOKEN", raising=False)
    from nautilus_backtest import cli
    return cli


def test_schwab_discovery_has_no_network_or_credentials_requirement(cli):
    sources = {entry["source"]: entry for entry in cli.execute(["list_datasets"], "{}")["sources"]}
    assert sources["schwab"]["status"] == "missing_key"
    assert sources["schwab"]["granularities"] == ["1m", "1d"]


@pytest.mark.parametrize(("granularity", "start", "close", "period", "frequency", "fixture"), [
    ("1m", 1710163800000, 1710163860000, "day", "minute", "schwab_minute.json"),
    ("1d", 1710129600000, 1710216000000, "year", "daily", "schwab_daily.json"),
])
def test_schwab_imports_native_bars_and_keeps_cached_ranges_readable(
    cli, monkeypatch, tmp_path, granularity, start, close, period, frequency, fixture
):
    from nautilus_backtest.sources import schwab
    from nautilus_trader.persistence import ParquetDataCatalog

    requests = []
    body = (Path(__file__).parent / "fixtures" / fixture).read_bytes()

    def fetch(params, access_token):
        assert access_token == "fixture-access"
        assert params["periodType"] == period
        assert params["frequencyType"] == frequency
        assert params["needExtendedHoursData"] == "false"
        assert params["needPreviousClose"] == "false"
        assert params["frequency"] == 1
        requests.append((params["startDate"], params["endDate"]))
        return 200, body

    monkeypatch.setenv(schwab.ACCESS_TOKEN_ENV, "fixture-access")
    monkeypatch.setattr(schwab, "SOURCE", schwab.Schwab(fetcher=fetch, clock=lambda: 1710300000000000000))
    request = {"source": "schwab", "symbol": "SPY", "granularity": granularity,
               "start_ns": str(start * 1_000_000), "end_ns": str(close * 1_000_000)}
    result = cli.execute(["--mcp", "ingest_data"], json.dumps(request))
    assert requests == [(start, close - 1)]
    assert result["row_count"] == 1
    market_file, = tmp_path.rglob("data/bars/**/*.parquet")
    catalog = ParquetDataCatalog(str(market_file.parents[3]))
    item, = catalog.query_bars()
    assert (item.ts_event, item.ts_init) == (start * 1_000_000, close * 1_000_000)
    assert str(item.open) == "511.250000"
    assert str(item.close) == "511.110000"

    if granularity == "1m":
        wider = cli.execute(["ingest_data"], json.dumps({**request, "end_ns": str((close + 60_000) * 1_000_000)}))
        assert wider["row_count"] == 2
        assert requests == [(start, close - 1), (close, close + 59_999)]

    monkeypatch.delenv(schwab.ACCESS_TOKEN_ENV)
    repeated = cli.execute(["ingest_data"], json.dumps(request))
    assert repeated["snapshot_id"] == result["snapshot_id"]
    assert repeated["fetched"] == []
    status = cli.execute(["list_datasets"], "{}")
    assert status["datasets"][0]["source"] == "schwab"
    strategy = {"source": "def make_strategy(context, parameters):\n    pass\n"}
    request = {"strategy": strategy, "data": {"source": "schwab", "snapshot_id": repeated["snapshot_id"]}}
    assert cli.execute(["--mcp", "validate_strategy"], json.dumps(request)) == {"valid": True}


@pytest.mark.parametrize(("state", "access", "http_code", "status", "error"), [
    ("", "", None, "missing_key", "missing_key"),
    ("login_required", "", None, "unavailable", "unavailable"),
    ("storage_error", "", None, "unavailable", "unavailable"),
    ("available", "", None, "available", "schwab_refresh_required"),
    ("available", "expired", 401, "available", "schwab_refresh_required"),
    ("available", "valid", 403, "available", "unavailable"),
    ("available", "valid", 429, "available", "provider_rate_limited"),
    ("available", "valid", 503, "available", "provider_transient"),
    ("available", "valid", 200, "available", "provider_response"),
])
def test_schwab_errors_do_not_commit_an_interval(cli, monkeypatch, state, access, http_code, status, error):
    from nautilus_backtest.protocol import UserError
    from nautilus_backtest.sources import schwab

    def fetch(params, token):
        assert http_code is not None
        return http_code, b'{"error":"private-provider-details"}'

    monkeypatch.setenv(schwab.STATUS_ENV, state)
    monkeypatch.setenv(schwab.ACCESS_TOKEN_ENV, access)
    monkeypatch.setattr(schwab, "SOURCE", schwab.Schwab(fetcher=fetch, clock=lambda: 1710300000000000000))
    before = cli.execute(["list_datasets"], "{}")
    assert next(source for source in before["sources"] if source["source"] == "schwab")["status"] == status
    request = {"source": "schwab", "symbol": "SPY",
               "start_ns": "2024-03-11T13:30:00Z", "end_ns": "2024-03-11T13:31:00Z"}
    with pytest.raises(UserError) as failure:
        cli.execute(["ingest_data"], json.dumps(request))
    assert failure.value.code == error
    assert "private-provider-details" not in str(failure.value)
    assert cli.execute(["list_datasets"], "{}")["datasets"] == []


def test_schwab_rejects_uncached_minute_ranges_before_the_provisional_window(cli, monkeypatch):
    from nautilus_backtest.protocol import UserError
    from nautilus_backtest.sources import schwab

    def unexpected_fetch(*args):
        pytest.fail("Out-of-range inputs should not call the provider")

    monkeypatch.setenv(schwab.ACCESS_TOKEN_ENV, "fixture-access")
    monkeypatch.setattr(schwab, "SOURCE", schwab.Schwab(fetcher=unexpected_fetch, clock=lambda: 1710300000000000000))
    request = {"source": "schwab", "symbol": "SPY", "start_ns": "2024-01-02T13:30:00Z",
               "end_ns": "2024-03-11T13:31:00Z"}
    with pytest.raises(UserError, match="provisional 48-day window") as failure:
        cli.execute(["ingest_data"], json.dumps(request))
    assert failure.value.code == "out_of_range"
