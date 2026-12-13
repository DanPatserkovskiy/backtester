#include "backtest/sma.hpp"

#include <cmath>
#include <stdexcept>
#include <string>

namespace backtest {
namespace {

void validate_prices(const std::vector<double>& prices) {
    if (prices.empty()) {
        throw std::invalid_argument("prices must not be empty");
    }

    for (std::size_t i = 0; i < prices.size(); ++i) {
        if (!std::isfinite(prices[i]) || prices[i] <= 0.0) {
            throw std::invalid_argument(
                "price at index " + std::to_string(i) +
                " must be finite and greater than zero");
        }
    }
}

}

std::vector<double> sma(
    const std::vector<double>& prices,
    std::size_t window) {
    validate_prices(prices);

    if (window == 0) {
        throw std::invalid_argument(
            "SMA window must be greater than zero");
    }

    if (window > prices.size()) {
        throw std::invalid_argument(
            "SMA window must not exceed the number of prices");
    }

    std::vector<double> result(prices.size(), 0.0);
    double sum = 0.0;

    for (std::size_t i = 0; i < prices.size(); ++i) {
        sum += prices[i];

        if (i >= window) {
            sum -= prices[i - window];
        }

        if (i >= window - 1) {
            result[i] = sum / static_cast<double>(window);
        }
    }

    return result;
}

std::vector<Signal> sma_crossover_signals(
    const std::vector<double>& prices,
    std::size_t short_w,
    std::size_t long_w) {
    validate_prices(prices);

    if (short_w == 0 || long_w == 0) {
        throw std::invalid_argument(
            "SMA windows must be greater than zero");
    }

    if (short_w >= long_w) {
        throw std::invalid_argument(
            "short SMA window must be less than long SMA window");
    }

    if (long_w > prices.size()) {
        throw std::invalid_argument(
            "long SMA window must not exceed the number of prices");
    }

    const std::vector<double> short_sma = sma(prices, short_w);
    const std::vector<double> long_sma = sma(prices, long_w);
    std::vector<Signal> signals(prices.size(), Signal::Hold);

    for (std::size_t i = 1; i < prices.size(); ++i) {
        if (i < long_w) {
            continue;
        }

        if (short_sma[i - 1] <= long_sma[i - 1] &&
            short_sma[i] > long_sma[i]) {
            signals[i] = Signal::Buy;
        } else if (short_sma[i - 1] >= long_sma[i - 1] &&
                   short_sma[i] < long_sma[i]) {
            signals[i] = Signal::Sell;
        }
    }

    return signals;
}

}
