#pragma once

#include <string>
#include <vector>

#include "backtest/types.hpp"

namespace backtest {

void write_csv_report(
    const std::string& path,
    const std::vector<std::string>& dates,
    const std::vector<Bar>& bars,
    const std::vector<double>& short_sma,
    const std::vector<double>& long_sma,
    const std::vector<Signal>& signals,
    const Result& strategy,
    const BuyHoldResult& buy_hold);

void write_html_report(
    const std::string& path,
    const std::vector<std::string>& dates,
    const std::vector<Bar>& bars,
    const std::vector<double>& short_sma,
    const std::vector<double>& long_sma,
    const std::vector<Signal>& signals,
    const Result& strategy,
    const BuyHoldResult& buy_hold);

}
