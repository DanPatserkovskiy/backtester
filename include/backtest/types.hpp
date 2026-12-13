#pragma once

#include <cstddef>
#include <vector>

namespace backtest {

struct Bar {
    double open{};
    double high{};
    double low{};
    double close{};
};

enum class Signal {
    Buy,
    Sell,
    Hold
};

struct SignalInstruction {
    Signal signal = Signal::Hold;
    double percent = 0.0;
};

struct ExecutionCosts {
    double commission_bps = 0.0;
    double slippage_bps = 0.0;
};

struct BacktestConfig {
    double initial_cash = 10000.0;
    ExecutionCosts costs{};
};

struct Trade {
    std::size_t entry_bar{};
    std::size_t exit_bar{};
    double entry_price{};
    double exit_price{};
    double qty{};
    double entry_fee{};
    double exit_fee{};
    double pnl{};
};

struct Result {
    std::vector<double> equity_curve;
    std::vector<Trade> trades;

    double realized_pnl = 0.0;
    double unrealized_pnl = 0.0;
    double total_return = 0.0;
    double max_drawdown = 0.0;
    double sharpe = 0.0;

    bool has_open_position = false;
    double open_position_qty = 0.0;
    double open_position_entry_price = 0.0;
    double open_position_entry_fee = 0.0;
    std::size_t open_position_entry_bar = 0;
};

struct BuyHoldResult {
    std::vector<double> equity_curve;
    double final_equity = 0.0;
    double total_return = 0.0;
    double max_drawdown = 0.0;
    double sharpe = 0.0;
    double entry_price = 0.0;
    double entry_fee = 0.0;
};

}
