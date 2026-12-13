#pragma once

#include <string>
#include <vector>

#include "backtest/types.hpp"

namespace backtest {
std::vector<SignalInstruction> load_signals_csv(
    const std::string& path,
    const std::vector<std::string>& market_dates);

}
