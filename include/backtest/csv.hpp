#pragma once

#include <string>
#include <vector>

#include "backtest/types.hpp"

namespace backtest {

struct HistoricalData {
    std::vector<std::string> dates;
    std::vector<Bar> bars;
};

HistoricalData load_ohlc_csv(const std::string& path);

}
