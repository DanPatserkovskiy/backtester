#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "backtest/backtester.hpp"
#include "backtest/csv.hpp"
#include "backtest/report.hpp"
#include "backtest/signals_csv.hpp"
#include "backtest/sma.hpp"

namespace {

struct Options {
    std::string input_path;
    std::string signals_path;
    std::string csv_output_path;
    std::string html_output_path;

    std::size_t short_window = 3;
    std::size_t long_window = 5;

    backtest::BacktestConfig config;
    bool help = false;
};

void print_help(std::ostream& output) {
    output
        << "Backtester\n"
        << "Usage: backtest_cli [options]\n\n"
        << "Input:\n"
        << "  --input FILE.csv       Market OHLC CSV\n"
        << "  --signals FILE.csv     Strategy signals with percent sizing\n\n"
        << "SMA mode (used when --signals is omitted):\n"
        << "  --short N              Short SMA window (default 3)\n"
        << "  --long N               Long SMA window (default 5)\n\n"
        << "Simulation:\n"
        << "  --cash AMOUNT          Initial cash (default 10000)\n"
        << "  --commission-bps N     Commission in bps per execution\n"
        << "  --slippage-bps N       Slippage in bps per execution\n\n"
        << "Reports:\n"
        << "  --csv-out FILE         Export per-bar results to CSV\n"
        << "  --html-out FILE        Write standalone HTML/SVG report\n"
        << "  --help                 Show this help\n\n"
        << "Market header: date,open,high,low,close\n"
        << "Signals header: date,signal,percent\n"
        << "Signals: BUY, SELL, HOLD; BUY percent uses available cash,\n"
        << "SELL percent closes that fraction of the current position,\n"
        << "HOLD requires percent 0.\n";
}

std::size_t parse_size(
    const std::string& value,
    const std::string& option) {
    if (value.empty() || value.front() == '-') {
        throw std::invalid_argument(
            option + " must be a positive integer");
    }

    std::size_t parsed = 0;
    unsigned long long number = 0;

    try {
        number = std::stoull(value, &parsed);
    } catch (const std::exception&) {
        throw std::invalid_argument(
            option + " must be a positive integer");
    }

    if (parsed != value.size() || number == 0 ||
        number > std::numeric_limits<std::size_t>::max()) {
        throw std::invalid_argument(
            option + " must be a positive integer");
    }

    return static_cast<std::size_t>(number);
}

double parse_nonnegative_double(
    const std::string& value,
    const std::string& option) {
    std::size_t parsed = 0;
    double number = 0.0;

    try {
        number = std::stod(value, &parsed);
    } catch (const std::exception&) {
        throw std::invalid_argument(
            option + " must be a finite number >= 0");
    }

    if (parsed != value.size() || !std::isfinite(number) || number < 0.0) {
        throw std::invalid_argument(
            option + " must be a finite number >= 0");
    }

    return number;
}

double parse_positive_double(
    const std::string& value,
    const std::string& option) {
    const double number = parse_nonnegative_double(value, option);

    if (number <= 0.0) {
        throw std::invalid_argument(
            option + " must be greater than zero");
    }

    return number;
}

Options parse_options(int argc, char* argv[]) {
    Options options;

    for (int i = 1; i < argc; ++i) {
        const std::string option = argv[i];

        if (option == "--help" || option == "-h") {
            options.help = true;
            continue;
        }

        if (i + 1 >= argc) {
            throw std::invalid_argument("missing value for " + option);
        }

        const std::string value = argv[++i];

        if (option == "--input") {
            options.input_path = value;
        } else if (option == "--signals") {
            options.signals_path = value;
        } else if (option == "--short") {
            options.short_window = parse_size(value, option);
        } else if (option == "--long") {
            options.long_window = parse_size(value, option);
        } else if (option == "--cash") {
            options.config.initial_cash =
                parse_positive_double(value, option);
        } else if (option == "--commission-bps") {
            options.config.costs.commission_bps =
                parse_nonnegative_double(value, option);
        } else if (option == "--slippage-bps") {
            options.config.costs.slippage_bps =
                parse_nonnegative_double(value, option);
        } else if (option == "--csv-out") {
            options.csv_output_path = value;
        } else if (option == "--html-out") {
            options.html_output_path = value;
        } else {
            throw std::invalid_argument("unknown option: " + option);
        }
    }

    if (options.short_window >= options.long_window) {
        throw std::invalid_argument("--short must be less than --long");
    }

    if (!options.signals_path.empty() && options.input_path.empty()) {
        throw std::invalid_argument(
            "--signals requires --input");
    }

    return options;
}

std::vector<backtest::Bar> make_demo_bars(
    const std::vector<double>& prices) {
    std::vector<backtest::Bar> bars;
    bars.reserve(prices.size());

    for (double price : prices) {
        bars.push_back({price, price, price, price});
    }

    return bars;
}

}

int main(int argc, char* argv[]) {
    try {
        const Options options = parse_options(argc, argv);

        if (options.help) {
            print_help(std::cout);
            return 0;
        }

        std::vector<std::string> dates;
        std::vector<backtest::Bar> bars;

        if (options.input_path.empty()) {
            const std::vector<double> demo_prices = {
                110, 105, 100, 95, 90, 85, 80,
                85, 90, 95, 100, 105, 110, 115, 120, 125,
                120, 115, 110, 105, 100, 95, 90
            };

            bars = make_demo_bars(demo_prices);
            std::cout << "Using built-in demo data.\n";
        } else {
            const backtest::HistoricalData market =
                backtest::load_ohlc_csv(options.input_path);

            dates = market.dates;
            bars = market.bars;

            std::cout << "Loaded " << bars.size()
                      << " OHLC bars from " << options.input_path << ".\n"
                      << "Date range: " << dates.front()
                      << " to " << dates.back() << ".\n";
        }

        if (bars.size() < options.long_window) {
            throw std::invalid_argument(
                "number of bars must be at least the long SMA window");
        }

        std::vector<double> closes;
        closes.reserve(bars.size());

        for (const backtest::Bar& bar : bars) {
            closes.push_back(bar.close);
        }

        const std::vector<double> short_sma =
            backtest::sma(closes, options.short_window);
        const std::vector<double> long_sma =
            backtest::sma(closes, options.long_window);

        std::vector<backtest::Signal> signals_for_report;
        backtest::Result strategy;

        if (options.signals_path.empty()) {
            signals_for_report = backtest::sma_crossover_signals(
                closes, options.short_window, options.long_window);

            strategy = backtest::run_backtest(
                bars, signals_for_report, options.config);

            std::cout << "Signal source: built-in SMA; position size: "
                         "one unit per entry.\n";
        } else {
            const std::vector<backtest::SignalInstruction> instructions =
                backtest::load_signals_csv(options.signals_path, dates);

            signals_for_report.reserve(instructions.size());
            for (const auto& instruction : instructions) {
                signals_for_report.push_back(instruction.signal);
            }

            strategy = backtest::run_backtest(
                bars, instructions, options.config);

            std::cout << "Signal source: " << options.signals_path << ".\n"
                      << "BUY percent is applied to available cash; "
                         "SELL percent to the current position.\n";
        }

        const backtest::BuyHoldResult buy_hold =
            backtest::run_buy_and_hold(bars, options.config);

        std::cout << "\nConfiguration\n"
                  << "  Initial cash: "
                  << options.config.initial_cash << "\n"
                  << "  Commission: "
                  << options.config.costs.commission_bps << " bps\n"
                  << "  Slippage: "
                  << options.config.costs.slippage_bps << " bps\n\n";

        std::cout << "Strategy\n"
                  << "  Total Return: "
                  << strategy.total_return * 100.0 << "%\n"
                  << "  Max Drawdown: "
                  << strategy.max_drawdown * 100.0 << "%\n"
                  << "  Sharpe (per bar, not annualized): "
                  << strategy.sharpe << "\n"
                  << "  Closed trade records: "
                  << strategy.trades.size() << "\n"
                  << "  Realized PnL: "
                  << strategy.realized_pnl << "\n"
                  << "  Unrealized PnL: "
                  << strategy.unrealized_pnl << "\n"
                  << "  Final equity: "
                  << strategy.equity_curve.back() << "\n"
                  << "  Open position at end: "
                  << (strategy.has_open_position ? "yes" : "no") << "\n"
                  << "  Open quantity: "
                  << strategy.open_position_qty << "\n\n";

        std::cout << "Buy-and-hold (one unit)\n"
                  << "  Total Return: "
                  << buy_hold.total_return * 100.0 << "%\n"
                  << "  Max Drawdown: "
                  << buy_hold.max_drawdown * 100.0 << "%\n"
                  << "  Sharpe (per bar, not annualized): "
                  << buy_hold.sharpe << "\n"
                  << "  Final equity: "
                  << buy_hold.final_equity << "\n";

        if (!options.csv_output_path.empty()) {
            backtest::write_csv_report(
                options.csv_output_path,
                dates,
                bars,
                short_sma,
                long_sma,
                signals_for_report,
                strategy,
                buy_hold);

            std::cout << "\nCSV report: "
                      << options.csv_output_path << "\n";
        }

        if (!options.html_output_path.empty()) {
            backtest::write_html_report(
                options.html_output_path,
                dates,
                bars,
                short_sma,
                long_sma,
                signals_for_report,
                strategy,
                buy_hold);

            std::cout << "HTML report: "
                      << options.html_output_path << "\n";
        }

        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << "\n";
        std::cerr << "Use --help to see usage.\n";
        return 1;
    }
}
