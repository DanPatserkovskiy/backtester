#pragma once

#include <cstddef>
#include <vector>

#include "backtest/types.hpp"

namespace backtest {

std::vector<double> sma(
    const std::vector<double>& prices,
    std::size_t window);

std::vector<Signal> sma_crossover_signals(
    const std::vector<double>& prices,
    std::size_t short_w,
    std::size_t long_w);

}
