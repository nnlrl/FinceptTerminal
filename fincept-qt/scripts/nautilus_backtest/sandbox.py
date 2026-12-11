"""Execute an explicitly trusted local strategy."""

import random


from .engine import run_engine
from .strategy import load_strategy


def run_isolated(data, strategy_spec, starting_cash, fixed_fee, seed: int = 0) -> dict:
    random.seed(seed)
    strategy = load_strategy(strategy_spec.source, strategy_spec.spec, data, seed)
    return run_engine(data, strategy, starting_cash, fixed_fee, seed)
