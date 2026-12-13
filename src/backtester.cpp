#include "backtest/backtester.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <stdexcept>
#include <string>
#include <vector>

#include "backtest/metrics.hpp"

namespace backtest {
namespace {

constexpr double kBasisPoints = 10000.0;
constexpr double kQuantityEpsilon = 1e-12;

struct Lot {
    std::size_t entry_bar{};
    double qty{};
    double entry_price{};
    double remaining_entry_fee{};
};

void validate_costs(const ExecutionCosts& costs) {
    if (!std::isfinite(costs.commission_bps) ||
        costs.commission_bps < 0.0 ||
        costs.commission_bps >= kBasisPoints) {
        throw std::invalid_argument(
            "commission_bps must be finite and in [0, 10000)");
    }

    if (!std::isfinite(costs.slippage_bps) ||
        costs.slippage_bps < 0.0 ||
        costs.slippage_bps >= kBasisPoints) {
        throw std::invalid_argument(
            "slippage_bps must be finite and in [0, 10000)");
    }
}

void validate_config(const BacktestConfig& config) {
    if (!std::isfinite(config.initial_cash) ||
        config.initial_cash <= 0.0) {
        throw std::invalid_argument(
            "initial_cash must be finite and greater than zero");
    }

    validate_costs(config.costs);
}

void validate_bar(const Bar& bar, std::size_t index) {
    const auto valid_price = [](double price) {
        return std::isfinite(price) && price > 0.0;
    };

    if (!valid_price(bar.open) ||
        !valid_price(bar.high) ||
        !valid_price(bar.low) ||
        !valid_price(bar.close)) {
        throw std::invalid_argument(
            "bar " + std::to_string(index) +
            " contains a non-finite or non-positive OHLC price");
    }

    if (bar.high < std::max(bar.open, bar.close)) {
        throw std::invalid_argument(
            "bar " + std::to_string(index) +
            ": high must be >= open and close");
    }

    if (bar.low > std::min(bar.open, bar.close)) {
        throw std::invalid_argument(
            "bar " + std::to_string(index) +
            ": low must be <= open and close");
    }

    if (bar.low > bar.high) {
        throw std::invalid_argument(
            "bar " + std::to_string(index) + ": low exceeds high");
    }
}

void validate_bars(const std::vector<Bar>& bars) {
    if (bars.empty()) {
        throw std::invalid_argument("bars must not be empty");
    }

    for (std::size_t i = 0; i < bars.size(); ++i) {
        validate_bar(bars[i], i);
    }
}

bool is_valid_signal(Signal signal) {
    return signal == Signal::Buy ||
           signal == Signal::Sell ||
           signal == Signal::Hold;
}

void validate_signal_size(
    std::size_t bar_count,
    std::size_t signal_count) {
    if (bar_count != signal_count) {
        throw std::invalid_argument(
            "signal count must match bar count");
    }
}

double buy_price(double open, const ExecutionCosts& costs) {
    return open * (1.0 + costs.slippage_bps / kBasisPoints);
}

double sell_price(double open, const ExecutionCosts& costs) {
    return open * (1.0 - costs.slippage_bps / kBasisPoints);
}

double commission(double price, double qty, const ExecutionCosts& costs) {
    return price * qty * costs.commission_bps / kBasisPoints;
}

void calculate_metrics(Result& result, double initial_cash) {
    result.total_return =
        total_return(result.equity_curve, initial_cash);
    result.max_drawdown = max_drawdown(result.equity_curve);
    result.sharpe = sharpe(result.equity_curve);
}

}  // namespace

Result run_backtest(
    const std::vector<Bar>& bars,
    const std::vector<Signal>& signals,
    const BacktestConfig& config) {
    validate_config(config);
    validate_bars(bars);
    validate_signal_size(bars.size(), signals.size());

    for (std::size_t i = 0; i < signals.size(); ++i) {
        if (!is_valid_signal(signals[i])) {
            throw std::invalid_argument(
                "unknown signal at index " + std::to_string(i));
        }
    }

    Result result;
    result.equity_curve.reserve(bars.size());

    double cash = config.initial_cash;
    double qty = 0.0;
    double entry_price = 0.0;
    double entry_fee = 0.0;
    std::size_t entry_bar = 0;

    for (std::size_t i = 0; i < bars.size(); ++i) {
        if (i > 0) {
            const Signal signal = signals[i - 1];

            if (signal == Signal::Buy && qty == 0.0) {
                const double execution = buy_price(bars[i].open, config.costs);
                const double fee = commission(execution, 1.0, config.costs);

                if (cash < execution + fee) {
                    throw std::runtime_error(
                        "not enough cash to buy one unit at bar " +
                        std::to_string(i));
                }

                qty = 1.0;
                entry_price = execution;
                entry_fee = fee;
                entry_bar = i;
                cash -= execution + fee;
            } else if (signal == Signal::Sell && qty > 0.0) {
                const double execution = sell_price(bars[i].open, config.costs);
                const double exit_fee = commission(execution, qty, config.costs);
                const double proceeds = execution * qty - exit_fee;
                const double pnl =
                    proceeds - (entry_price * qty + entry_fee);

                result.trades.push_back({
                    entry_bar,
                    i,
                    entry_price,
                    execution,
                    qty,
                    entry_fee,
                    exit_fee,
                    pnl
                });

                result.realized_pnl += pnl;
                cash += proceeds;
                qty = 0.0;
                entry_price = 0.0;
                entry_fee = 0.0;
            }
        }

        result.equity_curve.push_back(cash + qty * bars[i].close);
    }

    result.has_open_position = qty > 0.0;
    if (result.has_open_position) {
        result.open_position_qty = qty;
        result.open_position_entry_price = entry_price;
        result.open_position_entry_fee = entry_fee;
        result.open_position_entry_bar = entry_bar;
        result.unrealized_pnl =
            qty * bars.back().close -
            (qty * entry_price + entry_fee);
    }

    calculate_metrics(result, config.initial_cash);
    return result;
}

Result run_backtest(
    const std::vector<Bar>& bars,
    const std::vector<SignalInstruction>& instructions,
    const BacktestConfig& config) {
    validate_config(config);
    validate_bars(bars);
    validate_signal_size(bars.size(), instructions.size());

    for (std::size_t i = 0; i < instructions.size(); ++i) {
        const SignalInstruction& instruction = instructions[i];

        if (!is_valid_signal(instruction.signal)) {
            throw std::invalid_argument(
                "unknown signal at index " + std::to_string(i));
        }

        if (!std::isfinite(instruction.percent) ||
            instruction.percent < 0.0 ||
            instruction.percent > 100.0) {
            throw std::invalid_argument(
                "signal percent must be finite and in [0, 100] at index " +
                std::to_string(i));
        }

        if (instruction.signal == Signal::Hold &&
            instruction.percent != 0.0) {
            throw std::invalid_argument(
                "HOLD signal requires percent 0 at index " +
                std::to_string(i));
        }

        if (instruction.signal != Signal::Hold &&
            instruction.percent <= 0.0) {
            throw std::invalid_argument(
                "BUY and SELL signals require percent > 0 at index " +
                std::to_string(i));
        }
    }

    Result result;
    result.equity_curve.reserve(bars.size());

    double cash = config.initial_cash;
    std::deque<Lot> lots;

    const auto total_position = [&lots]() {
        double total = 0.0;
        for (const Lot& lot : lots) {
            total += lot.qty;
        }
        return total;
    };

    for (std::size_t i = 0; i < bars.size(); ++i) {
        if (i > 0) {
            const SignalInstruction& instruction = instructions[i - 1];

            if (instruction.signal == Signal::Buy) {
                const double budget =
                    cash * instruction.percent / 100.0;

                if (budget <= 0.0) {
                    throw std::runtime_error(
                        "BUY has no available cash at bar " +
                        std::to_string(i));
                }

                const double execution =
                    buy_price(bars[i].open, config.costs);
                const double commission_rate =
                    config.costs.commission_bps / kBasisPoints;

                // Бюджет включает комиссию: остаток cash не уходит в минус.
                const double bought_qty =
                    budget / (execution * (1.0 + commission_rate));
                const double entry_fee =
                    commission(execution, bought_qty, config.costs);
                const double total_cost =
                    execution * bought_qty + entry_fee;

                if (!std::isfinite(bought_qty) ||
                    bought_qty <= kQuantityEpsilon ||
                    total_cost > cash + 1e-9) {
                    throw std::runtime_error(
                        "BUY allocation is too small or invalid at bar " +
                        std::to_string(i));
                }

                cash -= total_cost;
                lots.push_back({
                    i,
                    bought_qty,
                    execution,
                    entry_fee
                });
            } else if (instruction.signal == Signal::Sell) {
                const double position_before_sell = total_position();

                // SELL без открытой позиции — no-op.
                if (position_before_sell > kQuantityEpsilon) {
                    const double qty_to_sell =
                        position_before_sell *
                        instruction.percent / 100.0;
                    const double execution =
                        sell_price(bars[i].open, config.costs);
                    const double exit_fee_total =
                        commission(execution, qty_to_sell, config.costs);
                    double qty_remaining = qty_to_sell;

                    cash += execution * qty_to_sell - exit_fee_total;

                    while (qty_remaining > kQuantityEpsilon &&
                           !lots.empty()) {
                        Lot& lot = lots.front();
                        const double qty_closed =
                            std::min(qty_remaining, lot.qty);
                        const double fraction =
                            qty_closed / lot.qty;
                        const double entry_fee_closed =
                            lot.remaining_entry_fee * fraction;
                        const double exit_fee_closed =
                            exit_fee_total *
                            (qty_closed / qty_to_sell);
                        const double pnl =
                            execution * qty_closed - exit_fee_closed -
                            (lot.entry_price * qty_closed +
                             entry_fee_closed);

                        result.trades.push_back({
                            lot.entry_bar,
                            i,
                            lot.entry_price,
                            execution,
                            qty_closed,
                            entry_fee_closed,
                            exit_fee_closed,
                            pnl
                        });
                        result.realized_pnl += pnl;

                        lot.qty -= qty_closed;
                        lot.remaining_entry_fee -= entry_fee_closed;
                        qty_remaining -= qty_closed;

                        if (lot.qty <= kQuantityEpsilon) {
                            lots.pop_front();
                        }
                    }
                }
            }
        }

        result.equity_curve.push_back(
            cash + total_position() * bars[i].close);
    }

    const double remaining_qty = total_position();
    result.has_open_position = remaining_qty > kQuantityEpsilon;

    if (result.has_open_position) {
        double total_cost_basis = 0.0;
        double weighted_entry_price = 0.0;
        double remaining_entry_fees = 0.0;

        for (const Lot& lot : lots) {
            total_cost_basis +=
                lot.entry_price * lot.qty + lot.remaining_entry_fee;
            weighted_entry_price += lot.entry_price * lot.qty;
            remaining_entry_fees += lot.remaining_entry_fee;
        }

        result.open_position_qty = remaining_qty;
        result.open_position_entry_price =
            weighted_entry_price / remaining_qty;
        result.open_position_entry_fee = remaining_entry_fees;
        result.open_position_entry_bar = lots.front().entry_bar;
        result.unrealized_pnl =
            remaining_qty * bars.back().close - total_cost_basis;
    }

    calculate_metrics(result, config.initial_cash);
    return result;
}

Result run_backtest(
    const std::vector<Bar>& bars,
    const std::vector<Signal>& signals,
    double initial_cash) {
    BacktestConfig config;
    config.initial_cash = initial_cash;
    return run_backtest(bars, signals, config);
}

BuyHoldResult run_buy_and_hold(
    const std::vector<Bar>& bars,
    const BacktestConfig& config) {
    validate_config(config);
    validate_bars(bars);

    const double entry = buy_price(bars.front().open, config.costs);
    const double entry_fee = commission(entry, 1.0, config.costs);
    const double total_cost = entry + entry_fee;

    if (config.initial_cash < total_cost) {
        throw std::runtime_error(
            "not enough cash to buy one unit for buy-and-hold");
    }

    BuyHoldResult result;
    result.entry_price = entry;
    result.entry_fee = entry_fee;
    result.equity_curve.reserve(bars.size());

    const double cash = config.initial_cash - total_cost;
    for (const Bar& bar : bars) {
        result.equity_curve.push_back(cash + bar.close);
    }

    result.final_equity = result.equity_curve.back();
    result.total_return =
        total_return(result.equity_curve, config.initial_cash);
    result.max_drawdown = max_drawdown(result.equity_curve);
    result.sharpe = sharpe(result.equity_curve);

    return result;
}

}  // namespace backtest
