#pragma once

#include <vector>

#include "backtest/types.hpp"

namespace backtest {

Result run_backtest(
    const std::vector<Bar>& bars,
    const std::vector<Signal>& signals,
    const BacktestConfig& config);

Result run_backtest(
    const std::vector<Bar>& bars,
    const std::vector<SignalInstruction>& instructions,
    const BacktestConfig& config);

Result run_backtest(
    const std::vector<Bar>& bars,
    const std::vector<Signal>& signals,
    double initial_cash = 10000.0);

BuyHoldResult run_buy_and_hold(
    const std::vector<Bar>& bars,
    const BacktestConfig& config);

}
