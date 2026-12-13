#include "backtest/metrics.hpp"

#include <cmath>
#include <stdexcept>
#include <string>

namespace backtest {
namespace {

void validate_equity(const std::vector<double>& equity) {
    for (std::size_t i = 0; i < equity.size(); ++i) {
        if (!std::isfinite(equity[i]) || equity[i] <= 0.0) {
            throw std::invalid_argument(
                "equity at index " + std::to_string(i) +
                " must be finite and greater than zero");
        }
    }
}

}  // namespace

double total_return(
    const std::vector<double>& equity,
    double initial_cash) {
    if (!std::isfinite(initial_cash) || initial_cash <= 0.0) {
        throw std::invalid_argument(
            "initial_cash must be finite and greater than zero");
    }

    if (equity.empty()) {
        return 0.0;
    }

    validate_equity(equity);
    return equity.back() / initial_cash - 1.0;
}

double max_drawdown(const std::vector<double>& equity) {
    if (equity.empty()) {
        return 0.0;
    }

    validate_equity(equity);

    double peak = equity.front();
    double maximum_drawdown = 0.0;

    for (double value : equity) {
        if (value > peak) {
            peak = value;
        }

        const double drawdown = (peak - value) / peak;
        if (drawdown > maximum_drawdown) {
            maximum_drawdown = drawdown;
        }
    }

    return maximum_drawdown;
}

double sharpe(const std::vector<double>& equity) {
    if (equity.size() < 3) {
        return 0.0;
    }

    validate_equity(equity);

    std::vector<double> returns;
    returns.reserve(equity.size() - 1);

    for (std::size_t i = 1; i < equity.size(); ++i) {
        returns.push_back(equity[i] / equity[i - 1] - 1.0);
    }

    double mean = 0.0;
    for (double value : returns) {
        mean += value;
    }
    mean /= static_cast<double>(returns.size());

    double squared_deviations = 0.0;
    for (double value : returns) {
        const double difference = value - mean;
        squared_deviations += difference * difference;
    }

    const double sample_variance =
        squared_deviations / static_cast<double>(returns.size() - 1);
    const double standard_deviation = std::sqrt(sample_variance);

    if (standard_deviation == 0.0) {
        return 0.0;
    }

    return mean / standard_deviation;
}

}
