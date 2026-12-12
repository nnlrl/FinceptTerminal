"""Sharpe estimates from fixed-frequency marks of the backtest ledger."""

from decimal import Decimal
from math import e, fsum, sqrt
from statistics import NormalDist, stdev


DAY_NS = 86_400_000_000_000
EULER_MASCHERONI = 0.5772156649015329
NORMAL = NormalDist()


def daily_returns(curve: list[dict], starting_equity: Decimal) -> list[float] | None:
    closes = {}
    for row in curve:
        closes[row["ts_event"] // DAY_NS] = Decimal(row["equity"])
    equity = [starting_equity, *closes.values()]
    if any(value <= 0 for value in equity):
        return None
    return [float(current / previous - 1) for previous, current in zip(equity, equity[1:])]


def sharpe_metrics(returns: list[float] | None, attempt_count: int | None) -> dict:
    count = len(returns) if returns is not None else 0
    result = {
        "sharpe": None,
        "sharpe_unavailable_reason": None,
        "sharpe_return_count": count,
        "sharpe_basis": "unannualized_simple_utc_daily_returns_zero_risk_free_rate",
        "deflated_sharpe": None,
        "deflated_sharpe_unavailable_reason": "not_in_research",
        "multiple_testing": {
            "attempt_count": attempt_count,
            "status": "未计入多重检验" if attempt_count is None else "research_attempts",
        },
    }
    volatility = stdev(returns) if count >= 2 else 0
    reason = None
    if returns is None:
        reason = "nonpositive_equity"
    elif count < 2:
        reason = "insufficient_daily_returns"
    elif not volatility:
        reason = "zero_return_variance"
    else:
        mean = fsum(returns) / count
        result["sharpe"] = mean / volatility
    result["sharpe_unavailable_reason"] = reason
    if attempt_count is None:
        return result

    result["multiple_testing"]["method"] = "bailey_lopez_de_prado_iid_zero_skill_variance"
    if reason or count < 4:
        result["deflated_sharpe_unavailable_reason"] = reason or "insufficient_daily_returns"
        return result

    # Bailey & López de Prado, Eq. (1) and (2):
    # https://www.davidhbailey.com/dhbpapers/deflated-sharpe.pdf
    # Use the iid zero-skill approximation Var(SR) = 1/(T-1) for the
    # unknown cross-trial variance. Freeze N at the reserved attempt number.
    root_sample = sqrt(count - 1)
    expected_max = 0.0
    if attempt_count > 1:
        # Symmetry evaluates the lower tail directly, avoiding 1 - epsilon
        # rounding to 1 for a large number of attempts.
        expected_max = -(
            (1 - EULER_MASCHERONI) * NORMAL.inv_cdf(1 / attempt_count)
            + EULER_MASCHERONI * NORMAL.inv_cdf(1 / (attempt_count * e))
        )
    standardized = [(value - mean) / (volatility * sqrt((count - 1) / count)) for value in returns]
    skew = fsum(value**3 for value in standardized) / count
    kurtosis = fsum(value**4 for value in standardized) / count
    sharpe = result["sharpe"]
    variance = 1 - skew * sharpe + (kurtosis - 1) * sharpe**2 / 4
    if variance <= 0:
        result["deflated_sharpe_unavailable_reason"] = "nonpositive_sharpe_variance"
        return result

    result["deflated_sharpe"] = NORMAL.cdf((sharpe * root_sample - expected_max) / sqrt(variance))
    result["deflated_sharpe_unavailable_reason"] = None
    return result
