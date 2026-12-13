#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN

#include "doctest/doctest.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "backtest/backtester.hpp"
#include "backtest/csv.hpp"
#include "backtest/metrics.hpp"
#include "backtest/report.hpp"
#include "backtest/sma.hpp"

namespace {

class TemporaryFile {
public:
    TemporaryFile(const std::string& suffix, const std::string& contents) {
        const auto now =
            std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
                ("backtester_test_" + std::to_string(now) + suffix);

        std::ofstream output(path_);
        if (!output) {
            throw std::runtime_error("cannot create temporary test file");
        }
        output << contents;
        if (!output) {
            throw std::runtime_error("cannot write temporary test file");
        }
    }

    ~TemporaryFile() {
        std::error_code error;
        std::filesystem::remove(path_, error);
    }

    std::string path() const {
        return path_.string();
    }

private:
    std::filesystem::path path_;
};

std::vector<backtest::Bar> flat_bars(
    const std::vector<double>& prices) {
    std::vector<backtest::Bar> bars;
    for (double price : prices) {
        bars.push_back({price, price, price, price});
    }
    return bars;
}

}

TEST_CASE("SMA calculates rolling averages") {
    const std::vector<double> prices = {1, 2, 3, 4, 5};
    const auto values = backtest::sma(prices, 3);

    REQUIRE(values.size() == 5);
    CHECK(values[0] == doctest::Approx(0.0));
    CHECK(values[1] == doctest::Approx(0.0));
    CHECK(values[2] == doctest::Approx(2.0));
    CHECK(values[3] == doctest::Approx(3.0));
    CHECK(values[4] == doctest::Approx(4.0));
}

TEST_CASE("SMA validates empty, short, and invalid input") {
    CHECK_THROWS_AS(backtest::sma({}, 1), std::invalid_argument);
    CHECK_THROWS_AS(backtest::sma({1, 2}, 0), std::invalid_argument);
    CHECK_THROWS_AS(backtest::sma({1, 2}, 3), std::invalid_argument);
    CHECK_THROWS_AS(
        backtest::sma({1, 0, 2}, 2), std::invalid_argument);
    CHECK_THROWS_AS(
        backtest::sma({1, std::numeric_limits<double>::infinity()}, 1),
        std::invalid_argument);
}

TEST_CASE("SMA crossover validates window boundaries") {
    CHECK_THROWS_AS(
        backtest::sma_crossover_signals({}, 1, 2),
        std::invalid_argument);
    CHECK_THROWS_AS(
        backtest::sma_crossover_signals({1, 2, 3}, 0, 2),
        std::invalid_argument);
    CHECK_THROWS_AS(
        backtest::sma_crossover_signals({1, 2, 3}, 2, 2),
        std::invalid_argument);
    CHECK_THROWS_AS(
        backtest::sma_crossover_signals({1, 2, 3}, 3, 2),
        std::invalid_argument);
    CHECK_THROWS_AS(
        backtest::sma_crossover_signals({1, 2}, 1, 3),
        std::invalid_argument);
}

TEST_CASE("SMA crossover emits correctly sized signals") {
    const std::vector<double> prices = {5, 4, 3, 2, 3, 4, 5, 6};
    const auto signals = backtest::sma_crossover_signals(prices, 2, 3);

    CHECK(signals.size() == prices.size());
    CHECK(signals[0] == backtest::Signal::Hold);
}

TEST_CASE("Max drawdown calculation") {
    const std::vector<double> equity = {100, 120, 90, 110};
    CHECK(backtest::max_drawdown(equity) == doctest::Approx(0.25));
}

TEST_CASE("Sharpe is finite for short and constant series") {
    CHECK(backtest::sharpe({}) == doctest::Approx(0.0));
    CHECK(backtest::sharpe({100}) == doctest::Approx(0.0));
    CHECK(backtest::sharpe({100, 101}) == doctest::Approx(0.0));
    CHECK(backtest::sharpe({100, 100, 100}) == doctest::Approx(0.0));
    CHECK(std::isfinite(backtest::sharpe({100, 101, 99, 102})));
}

TEST_CASE("Backtest executes next-open buy and sell") {
    const auto bars = flat_bars({100, 110, 120, 130, 120, 110});
    const std::vector<backtest::Signal> signals = {
        backtest::Signal::Buy,
        backtest::Signal::Hold,
        backtest::Signal::Hold,
        backtest::Signal::Sell,
        backtest::Signal::Hold,
        backtest::Signal::Hold
    };

    const auto result = backtest::run_backtest(bars, signals, 1000.0);

    REQUIRE(result.trades.size() == 1);
    CHECK(result.trades[0].entry_bar == 1);
    CHECK(result.trades[0].exit_bar == 4);
    CHECK(result.trades[0].entry_price == doctest::Approx(110.0));
    CHECK(result.trades[0].exit_price == doctest::Approx(120.0));
    CHECK(result.trades[0].pnl == doctest::Approx(10.0));
    CHECK(result.realized_pnl == doctest::Approx(10.0));
    CHECK_FALSE(result.has_open_position);
}

TEST_CASE("Open position is marked to final close") {
    const std::vector<backtest::Bar> bars = {
        {100, 100, 100, 100},
        {100, 100, 100, 100},
        {110, 110, 110, 110}
    };
    const std::vector<backtest::Signal> signals = {
        backtest::Signal::Buy,
        backtest::Signal::Hold,
        backtest::Signal::Hold
    };

    const auto result = backtest::run_backtest(bars, signals, 1000.0);

    CHECK(result.trades.empty());
    CHECK(result.has_open_position);
    CHECK(result.unrealized_pnl == doctest::Approx(10.0));
    CHECK(result.equity_curve.back() == doctest::Approx(1010.0));
}

TEST_CASE("Last signal is ignored without a following bar") {
    const auto bars = flat_bars({100, 100});
    const std::vector<backtest::Signal> signals = {
        backtest::Signal::Hold,
        backtest::Signal::Buy
    };

    const auto result = backtest::run_backtest(bars, signals, 1000.0);
    CHECK_FALSE(result.has_open_position);
    CHECK(result.trades.empty());
}

TEST_CASE("Backtest rejects invalid bars, signals, and cash") {
    const std::vector<backtest::Signal> one_hold = {
        backtest::Signal::Hold
    };

    CHECK_THROWS_AS(
        backtest::run_backtest({}, {}, 1000.0),
        std::invalid_argument);
    CHECK_THROWS_AS(
        backtest::run_backtest(
            {{100, 100, 100, 100}}, {}, 1000.0),
        std::invalid_argument);
    CHECK_THROWS_AS(
        backtest::run_backtest(
            {{100, 99, 90, 95}}, one_hold, 1000.0),
        std::invalid_argument);
    CHECK_THROWS_AS(
        backtest::run_backtest(
            flat_bars({100}), one_hold, 0.0),
        std::invalid_argument);
    CHECK_THROWS_AS(
        backtest::run_backtest(
            flat_bars({100}), one_hold,
            std::numeric_limits<double>::infinity()),
        std::invalid_argument);
}

TEST_CASE("Commission and slippage reduce realized PnL") {
    const std::vector<backtest::Bar> bars = {
        {100, 100, 100, 100},
        {100, 100, 100, 100},
        {110, 110, 110, 110}
    };
    const std::vector<backtest::Signal> signals = {
        backtest::Signal::Buy,
        backtest::Signal::Sell,
        backtest::Signal::Hold
    };

    backtest::BacktestConfig config;
    config.initial_cash = 1000.0;
    config.costs.commission_bps = 100.0;
    config.costs.slippage_bps = 100.0;

    const auto result = backtest::run_backtest(bars, signals, config);

    REQUIRE(result.trades.size() == 1);
    CHECK(result.trades[0].entry_price == doctest::Approx(101.0));
    CHECK(result.trades[0].exit_price == doctest::Approx(108.9));
    CHECK(result.trades[0].entry_fee == doctest::Approx(1.01));
    CHECK(result.trades[0].exit_fee == doctest::Approx(1.089));
    CHECK(result.trades[0].pnl == doctest::Approx(5.801));
}

TEST_CASE("Buy and hold returns one-unit equity curve") {
    const auto bars = flat_bars({100, 110, 120});
    backtest::BacktestConfig config;
    config.initial_cash = 1000.0;

    const auto result = backtest::run_buy_and_hold(bars, config);

    REQUIRE(result.equity_curve.size() == 3);
    CHECK(result.entry_price == doctest::Approx(100.0));
    CHECK(result.final_equity == doctest::Approx(1020.0));
    CHECK(result.total_return == doctest::Approx(0.02));
}

TEST_CASE("CSV loader accepts valid OHLC data") {
    TemporaryFile file(
        ".csv",
        "date,open,high,low,close\n"
        "2025-01-01,10,12,9,11\n"
        "2025-01-02,11,13,10,12\n");

    const auto data = backtest::load_ohlc_csv(file.path());

    REQUIRE(data.bars.size() == 2);
    CHECK(data.dates[0] == "2025-01-01");
    CHECK(data.bars[0].close == doctest::Approx(11.0));
}

TEST_CASE("CSV loader rejects empty file and header-only file") {
    TemporaryFile empty(".csv", "");
    TemporaryFile header_only(".csv", "date,open,high,low,close\n");

    CHECK_THROWS_AS(
        backtest::load_ohlc_csv(empty.path()), std::runtime_error);
    CHECK_THROWS_AS(
        backtest::load_ohlc_csv(header_only.path()), std::runtime_error);
}

TEST_CASE("CSV loader rejects invalid values and dates") {
    TemporaryFile invalid_number(
        ".csv",
        "date,open,high,low,close\n"
        "2025-01-01,10,12,9,abc\n");
    TemporaryFile invalid_date(
        ".csv",
        "date,open,high,low,close\n"
        "2025-02-30,10,12,9,11\n");
    TemporaryFile duplicate_date(
        ".csv",
        "date,open,high,low,close\n"
        "2025-01-01,10,12,9,11\n"
        "2025-01-01,10,12,9,11\n");
    TemporaryFile reversed_dates(
        ".csv",
        "date,open,high,low,close\n"
        "2025-01-02,10,12,9,11\n"
        "2025-01-01,10,12,9,11\n");
    TemporaryFile inconsistent_ohlc(
        ".csv",
        "date,open,high,low,close\n"
        "2025-01-01,10,10,9,11\n");

    CHECK_THROWS_AS(
        backtest::load_ohlc_csv(invalid_number.path()), std::runtime_error);
    CHECK_THROWS_AS(
        backtest::load_ohlc_csv(invalid_date.path()), std::runtime_error);
    CHECK_THROWS_AS(
        backtest::load_ohlc_csv(duplicate_date.path()), std::runtime_error);
    CHECK_THROWS_AS(
        backtest::load_ohlc_csv(reversed_dates.path()), std::runtime_error);
    CHECK_THROWS_AS(
        backtest::load_ohlc_csv(inconsistent_ohlc.path()),
        std::runtime_error);
}

TEST_CASE("Reports write CSV and HTML files") {
    const std::vector<backtest::Bar> bars = {
        {100, 101, 99, 100},
        {101, 111, 100, 110},
        {110, 121, 109, 120}
    };
    const std::vector<double> closes = {100, 110, 120};
    const auto short_sma = backtest::sma(closes, 1);
    const auto long_sma = backtest::sma(closes, 2);
    const auto signals = backtest::sma_crossover_signals(closes, 1, 2);
    const auto strategy = backtest::run_backtest(bars, signals, 1000.0);
    backtest::BacktestConfig config;
    config.initial_cash = 1000.0;
    const auto buy_hold = backtest::run_buy_and_hold(bars, config);

    TemporaryFile csv_path(".csv", "");
    TemporaryFile html_path(".html", "");

    backtest::write_csv_report(
        csv_path.path(), {}, bars, short_sma, long_sma,
        signals, strategy, buy_hold);
    backtest::write_html_report(
        html_path.path(), {}, bars, short_sma, long_sma,
        signals, strategy, buy_hold);

    std::ifstream csv(csv_path.path());
    std::string csv_text(
        (std::istreambuf_iterator<char>(csv)),
        std::istreambuf_iterator<char>());
    CHECK(csv_text.find("strategy_equity") != std::string::npos);
    CHECK(csv_text.find("buy_hold_equity") != std::string::npos);

    std::ifstream html(html_path.path());
    std::string html_text(
        (std::istreambuf_iterator<char>(html)),
        std::istreambuf_iterator<char>());
    CHECK(html_text.find("<svg") != std::string::npos);
    CHECK(html_text.find("Кривая капитала") != std::string::npos);
}
