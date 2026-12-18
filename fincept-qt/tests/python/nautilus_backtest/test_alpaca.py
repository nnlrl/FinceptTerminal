"""Drive the JSON CLI with offline, synthetic Alpaca schema fixtures."""

import json
from pathlib import Path

import pytest


SCRIPTS = Path(__file__).resolve().parents[3] / "scripts"


@pytest.fixture
def cli(tmp_path, monkeypatch):
    monkeypatch.syspath_prepend(str(SCRIPTS))
    monkeypatch.setenv("FINCEPT_DATA_DIR", str(tmp_path))
    monkeypatch.delenv("FINCEPT_NAUTILUS_ALPACA_KEY", raising=False)
    monkeypatch.delenv("FINCEPT_NAUTILUS_ALPACA_SECRET", raising=False)

    from nautilus_backtest import cli
    return cli


def test_alpaca_missing_key_is_reported_without_contacting_provider(cli, tmp_path, monkeypatch):
    from nautilus_backtest.protocol import UserError
    from nautilus_backtest.sources import alpaca

    def unexpected_request(*args):
        pytest.fail("Missing credentials should prevent provider requests")

    monkeypatch.setattr(alpaca, "SOURCE", alpaca.Alpaca(fetcher=unexpected_request))
    sources = {entry["source"]: entry for entry in cli.execute(["list_datasets"], "{}")["sources"]}
    assert sources["alpaca"]["status"] == "missing_key"
    assert sources["alpaca"]["granularities"] == ["trades", "1m", "1d"]
    request = {"source": "alpaca", "symbol": "SPY", "start_ns": "2024-01-02T14:30:00Z",
               "end_ns": "2024-01-02T15:30:00Z"}
    with pytest.raises(UserError) as failure:
        cli.execute(["ingest_data"], json.dumps(request))
    assert failure.value.code == "missing_key"
    assert cli.execute(["list_datasets"], "{}")["datasets"] == []
    assert not list(tmp_path.rglob("*.parquet"))


def test_sip_ingest_round_trips_incrementally_with_paginated_full_precision(cli, monkeypatch, tmp_path):
    from nautilus_backtest.sources import alpaca

    monkeypatch.setenv("FINCEPT_NAUTILUS_ALPACA_KEY", "fixture-key")
    monkeypatch.setenv("FINCEPT_NAUTILUS_ALPACA_SECRET", "fixture-secret")
    t = 1704205800123456789
    requests = []
    base = {"t": "2024-01-02T14:30:00.123456789Z", "i": 18446744073709551615,
            "s": 100, "p": 468.6251, "x": "V", "z": "C", "c": ["@"]}

    def fetch(url, params, headers):
        requests.append(params.copy())
        assert url.endswith("/v2/stocks/SPY/trades")
        assert params["feed"] == "sip"
        assert params["asof"] == "-"
        token = params.get("page_token")
        entries, next_token = {
            None: ([base], "middle"),
            "middle": ([], "last"),
            "last": ([dict(base, x="Q"), dict(base, i=42, u="canceled"),
                      dict(base, i=42, u="incorrect"), dict(base, i=43, u="corrected")], None),
        }[token]
        return 200, {}, json.dumps({"symbol": "SPY", "trades": entries, "next_page_token": next_token})

    monkeypatch.setattr(alpaca, "SOURCE", alpaca.Alpaca(fetcher=fetch, clock=lambda: t + 900_000_000_005))
    request = {"source": "alpaca", "symbol": "SPY", "start_ns": "2024-01-02T14:30:00.123456789Z",
               "end_ns": str(t + 10)}
    result = cli.execute(["ingest_data"], json.dumps(request))
    assert result["row_count"] == 3
    assert result["requested"]["end_ns"] == str(t + 10)
    assert result["effective"]["end_ns"] == str(t + 5)
    assert requests[0]["end"] == "2024-01-02T14:30:00.123456793Z"
    market_files = list(tmp_path.rglob("data/trades/**/*.parquet"))
    assert market_files and market_files[0].read_bytes().startswith(b"PAR1")

    # Read the public Parquet format using an independent native catalog client.
    from nautilus_trader.persistence import ParquetDataCatalog
    catalog = ParquetDataCatalog(str(market_files[0].parents[3]))
    ticks = catalog.query_trades(["SPY.SIM"])
    assert [x.ts_init for x in ticks] == [t, t, t]
    assert [str(x.price) for x in ticks] == ["468.625100"] * 3
    assert [str(x.trade_id) for x in ticks] == [
        "T20240102-VC-18446744073709551615",
        "T20240102-QC-18446744073709551615",
        "C20240102-VC-43",
    ]

    monkeypatch.delenv("FINCEPT_NAUTILUS_ALPACA_SECRET")
    repeat = cli.execute(["ingest_data"], json.dumps(request))
    assert repeat["snapshot_id"] == result["snapshot_id"]
    assert repeat["fetched"] == []
    assert len(requests) == 3
    datasets = cli.execute(["list_datasets"], "{}")["datasets"]
    assert datasets[0]["intervals"] == [{"start_ns": str(t), "end_ns": str(t + 5)}]


@pytest.mark.parametrize(("granularity", "timeframe", "start", "received", "available"), [
    ("1m", "1Min", "2024-01-02T14:30:00Z", 1704205800000000000, 1704205860000000000),
    ("1d", "1Day", "2024-03-11T04:00:00Z", 1710129600000000000, 1710216000000000000),
])
def test_native_bars_retry_and_are_available_after_bucket_close(
    cli, monkeypatch, tmp_path, granularity, timeframe, start, received, available
):
    from nautilus_backtest.sources import alpaca
    from nautilus_trader.persistence import ParquetDataCatalog

    monkeypatch.setenv("FINCEPT_NAUTILUS_ALPACA_KEY", "fixture-key")
    monkeypatch.setenv("FINCEPT_NAUTILUS_ALPACA_SECRET", "fixture-secret")
    retries = []
    requests = []

    def fetch(url, params, headers):
        assert url.endswith("/v2/stocks/SPY/bars")
        assert params["timeframe"] == timeframe
        assert params["feed"] == "sip"
        assert params["adjustment"] == "raw"
        assert headers["APCA-API-KEY-ID"] == "fixture-key"
        assert headers["APCA-API-SECRET-KEY"] == "fixture-secret"
        requests.append(params.copy())
        if len(requests) == 1:
            return 429, {"Retry-After": "2"}, b""
        row = {"t": start, "o": 99.5, "h": 103, "l": 98, "c": 102, "v": 501, "n": 8, "vw": 100.125}
        return 200, {}, json.dumps({"symbol": "SPY", "bars": [row], "next_page_token": None})

    monkeypatch.setattr(alpaca, "SOURCE", alpaca.Alpaca(fetcher=fetch, sleep=retries.append))
    request = {"source": "alpaca", "symbol": "SPY", "granularity": granularity,
               "start_ns": start, "end_ns": str(received + 1)}
    outcome = cli.execute(["--mcp", "ingest_data"], json.dumps(request))
    assert retries == [2]
    assert requests[0] == requests[1]
    market_file, = tmp_path.rglob("data/bars/**/*.parquet")
    catalog = ParquetDataCatalog(str(market_file.parents[3]))
    item, = catalog.query_bars()
    assert (item.ts_event, item.ts_init) == (received, available)
    assert [str(item.open), str(item.close), str(item.volume)] == ["99.500000", "102.000000", "501"]

    strategy = {"source": "def make_strategy(context, parameters):\n    pass\n"}
    selected = {"source": "alpaca", "snapshot_id": outcome["snapshot_id"]}
    payload = {"strategy": strategy, "data": selected}
    assert cli.execute(["--mcp", "validate_strategy"], json.dumps(payload)) == {"valid": True}
    from nautilus_backtest.protocol import UserError

    with pytest.raises(UserError, match="Specify only source"):
        cli.execute(["--mcp", "validate_strategy"], json.dumps({
            **payload, "data": {**selected, "path": "/outside.csv"},
        }))


def test_failed_page_leaves_a_hole_and_successful_empty_interval_is_cached(cli, monkeypatch):
    from nautilus_backtest.protocol import UserError
    from nautilus_backtest.sources import alpaca

    monkeypatch.setenv("FINCEPT_NAUTILUS_ALPACA_KEY", "fixture-key")
    monkeypatch.setenv("FINCEPT_NAUTILUS_ALPACA_SECRET", "fixture-secret")
    t = 1704205800000000000
    requests = []
    fail_page = True

    def fetch(url, params, headers):
        if "/v2/assets/" in url:
            return 200, {}, b'{"symbol":"SPY","class":"us_equity"}'
        token = params.get("page_token")
        requests.append((params["start"], token))
        if token is not None and fail_page:
            return 503, {}, b""
        return 200, {}, json.dumps({"symbol": "SPY", "trades": [] if token else None,
                                    "next_page_token": None if token else "second"})

    monkeypatch.setattr(alpaca, "SOURCE", alpaca.Alpaca(fetcher=fetch))
    request = {"source": "alpaca", "symbol": "SPY", "start_ns": str(t), "end_ns": str(t + 5)}
    with pytest.raises(UserError, match="temporary server error") as failure:
        cli.execute(["ingest_data"], json.dumps(request))
    assert failure.value.code == "provider_transient"
    assert cli.execute(["list_datasets"], "{}")["datasets"] == []

    fail_page = False
    outcome = cli.execute(["ingest_data"], json.dumps(request))
    assert outcome["row_count"] == 0
    assert cli.execute(["ingest_data"], json.dumps(request))["fetched"] == []
    wider = cli.execute(["ingest_data"], json.dumps({**request, "end_ns": str(t + 10)}))
    assert wider["fetched"] == [{"start_ns": str(t + 5), "end_ns": str(t + 10)}]
    starts = [("2024-01-02T14:30:00.000000000Z", None), ("2024-01-02T14:30:00.000000000Z", "second")]
    assert requests[:4] == starts * 2
    assert requests[4:] == [("2024-01-02T14:30:00.000000005Z", None),
                            ("2024-01-02T14:30:00.000000005Z", "second")]



def test_configured_default_source_resolves_before_ingest(cli, monkeypatch):
    from nautilus_backtest.protocol import UserError

    monkeypatch.setenv("FINCEPT_NAUTILUS_DEFAULT_SOURCE", "alpaca")
    request = {"symbol": "SPY", "start_ns": "2024-01-02T14:30:00Z",
               "end_ns": "2024-01-02T15:30:00Z"}
    with pytest.raises(UserError) as failure:
        cli.execute(["--mcp", "ingest_data"], json.dumps(request))
    assert failure.value.code == "missing_key"

    request["source"] = "bogus"
    with pytest.raises(UserError) as failure:
        cli.execute(["--mcp", "ingest_data"], json.dumps(request))
    assert failure.value.code == "unknown_source"


@pytest.mark.parametrize(("dedicated", "market", "status"), [
    (("", ""), ("key", "secret"), "available"),
    (("override", ""), ("key", "secret"), "missing_key"),
    (("", "override"), ("key", "secret"), "missing_key"),
    (("override", "override-secret"), ("", ""), "available"),
    (("", ""), ("key", ""), "missing_key"),
])
def test_alpaca_discovers_complete_cli_market_data_credentials(cli, monkeypatch, dedicated, market, status):
    for key, value in zip(("FINCEPT_NAUTILUS_ALPACA_KEY", "FINCEPT_NAUTILUS_ALPACA_SECRET",
                           "APCA_API_KEY_ID", "APCA_API_SECRET_KEY"), (*dedicated, *market), strict=True):
        monkeypatch.setenv(key, value)
    sources = {source["source"]: source for source in cli.execute(["list_datasets"], "{}")["sources"]}
    assert sources["alpaca"]["status"] == status


def test_current_ingest_reuses_legacy_catalog_and_preserves_saved_replay(cli, monkeypatch, tmp_path):
    from nautilus_backtest.protocol import UserError
    from nautilus_backtest.sources import alpaca

    class LegacyAlpaca(alpaca.Alpaca):
        def variant(self, granularity):
            return super().legacy_variant(granularity)

        def legacy_variant(self, granularity):
            return None

    def fetch(url, params, headers):
        row = {"t": "2024-01-02T14:30:00Z", "p": 101.0043, "i": 1, "s": 100, "x": "V", "z": "C"}
        return 200, {}, json.dumps({"symbol": "SPY", "trades": [row], "next_page_token": None})

    def unexpected_fetch(*args):
        pytest.fail("Already cached range must not contact Alpaca")

    def execute(command, payload):
        return cli.execute([command], json.dumps(payload))

    monkeypatch.setenv("FINCEPT_NAUTILUS_ALPACA_KEY", "fixture-key")
    monkeypatch.setenv("FINCEPT_NAUTILUS_ALPACA_SECRET", "fixture-secret")
    monkeypatch.setattr(alpaca, "SOURCE", LegacyAlpaca(fetcher=fetch))
    selector = {"source": "alpaca", "symbol": "SPY", "start_ns": "2024-01-02T14:30:00Z",
                "end_ns": "2024-01-02T14:31:00Z"}
    legacy = execute("ingest_data", selector)
    saved_selector = {"source": "alpaca", "snapshot_id": legacy["snapshot_id"]}
    strategy = {"source": """
from nautilus_trader.trading import Strategy

def make_strategy(context, parameters):
    return Strategy()
"""}
    original = execute("run_backtest", {"data": saved_selector, "strategy": strategy})["run_id"]

    monkeypatch.delenv("FINCEPT_NAUTILUS_ALPACA_SECRET")
    monkeypatch.setattr(alpaca, "SOURCE", alpaca.Alpaca(fetcher=unexpected_fetch))
    current = execute("ingest_data", selector)
    assert current["fetched"] == []
    assert current["snapshot_id"] != legacy["snapshot_id"]
    assert current["source_variant"]["price_increment"] == "0.000001"
    assert current["row_count"] == legacy["row_count"] == 1

    loaded = execute("run_backtest", {"data": saved_selector, "strategy": strategy})["run_id"]
    replayed = execute("replay", {"run_id": original})["run_id"]
    runs = tmp_path / "script-data" / "nautilus_backtest" / "runs"
    for name in ("manifest", "fills", "equity_curve", "metrics"):
        expected = (runs / original / f"{name}.json").read_bytes()
        assert (runs / loaded / f"{name}.json").read_bytes() == expected
        assert (runs / replayed / f"{name}.json").read_bytes() == expected

    with pytest.raises(UserError, match="Run ingest_data for the same range") as failure:
        execute("compare_granularity", {"data": saved_selector})
    assert failure.value.code == "legacy_snapshot"
