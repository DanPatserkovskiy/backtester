#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN

#include "doctest/doctest.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "backtest/backtester.hpp"
#include "backtest/signals_csv.hpp"

namespace {

class TemporaryCsv {
public:
    explicit TemporaryCsv(const std::string& contents) {
        const auto timestamp =
            std::chrono::steady_clock::now().time_since_epoch().count();

        path_ = std::filesystem::temp_directory_path() /
                ("backtester_signal_size_" +
                 std::to_string(timestamp) + ".csv");

        std::ofstream output(path_);
        if (!output) {
            throw std::runtime_error("cannot create temporary CSV");
        }

        output << contents;
        if (!output) {
            throw std::runtime_error("cannot write temporary CSV");
        }
    }

    ~TemporaryCsv() {
        std::error_code error;
        std::filesystem::remove(path_, error);
    }

    std::string path() const {
        return path_.string();
    }

private:
    std::filesystem::path path_;
};

}

TEST_CASE("Signal CSV loads percent sizing and matching dates") {
    const std::vector<std::string> dates = {
        "2025-01-01", "2025-01-02", "2025-01-03"
    };

    TemporaryCsv file(
        "date,signal,percent\n"
        "2025-01-01,HOLD,0\n"
        "2025-01-02,BUY,25\n"
        "2025-01-03,SELL,50\n");

    const auto instructions =
        backtest::load_signals_csv(file.path(), dates);

    REQUIRE(instructions.size() == 3);
    CHECK(instructions[0].signal == backtest::Signal::Hold);
    CHECK(instructions[0].percent == doctest::Approx(0.0));
    CHECK(instructions[1].signal == backtest::Signal::Buy);
    CHECK(instructions[1].percent == doctest::Approx(25.0));
    CHECK(instructions[2].signal == backtest::Signal::Sell);
    CHECK(instructions[2].percent == doctest::Approx(50.0));
}

TEST_CASE("Signal CSV rejects bad percent and row alignment") {
    const std::vector<std::string> dates = {
        "2025-01-01", "2025-01-02"
    };

    SUBCASE("percent exceeds 100") {
        TemporaryCsv file(
            "date,signal,percent\n"
            "2025-01-01,BUY,101\n"
            "2025-01-02,HOLD,0\n");

        CHECK_THROWS_AS(
            backtest::load_signals_csv(file.path(), dates),
            std::runtime_error);
    }

    SUBCASE("HOLD requires zero percent") {
        TemporaryCsv file(
            "date,signal,percent\n"
            "2025-01-01,HOLD,10\n"
            "2025-01-02,HOLD,0\n");

        CHECK_THROWS_AS(
            backtest::load_signals_csv(file.path(), dates),
            std::runtime_error);
    }

    SUBCASE("wrong market date is rejected") {
        TemporaryCsv file(
            "date,signal,percent\n"
            "2025-01-01,HOLD,0\n"
            "2025-01-03,BUY,25\n");

        CHECK_THROWS_AS(
            backtest::load_signals_csv(file.path(), dates),
            std::runtime_error);
    }
}

TEST_CASE("BUY percent spends that fraction of available cash") {
    const std::vector<backtest::Bar> bars = {
        {100, 100, 100, 100},
        {100, 100, 100, 100},
        {100, 100, 100, 100}
    };
    const std::vector<backtest::SignalInstruction> instructions = {
        {backtest::Signal::Buy, 50.0},
        {backtest::Signal::Hold, 0.0},
        {backtest::Signal::Hold, 0.0}
    };

    backtest::BacktestConfig config;
    config.initial_cash = 1000.0;

    const auto result =
        backtest::run_backtest(bars, instructions, config);

    CHECK(result.has_open_position);
    CHECK(result.open_position_qty == doctest::Approx(5.0));
    CHECK(result.equity_curve.back() == doctest::Approx(1000.0));
}

TEST_CASE("SELL percent closes that fraction of current position") {
    const std::vector<backtest::Bar> bars = {
        {100, 100, 100, 100},
        {100, 100, 100, 100},
        {110, 110, 110, 110}
    };
    const std::vector<backtest::SignalInstruction> instructions = {
        {backtest::Signal::Buy, 50.0},
        {backtest::Signal::Sell, 50.0},
        {backtest::Signal::Hold, 0.0}
    };

    backtest::BacktestConfig config;
    config.initial_cash = 1000.0;

    const auto result =
        backtest::run_backtest(bars, instructions, config);

    CHECK(result.has_open_position);
    CHECK(result.open_position_qty == doctest::Approx(2.5));
    CHECK(result.trades.size() == 1);
    CHECK(result.trades[0].qty == doctest::Approx(2.5));
    CHECK(result.realized_pnl == doctest::Approx(25.0));
    CHECK(result.unrealized_pnl == doctest::Approx(25.0));
    CHECK(result.equity_curve.back() == doctest::Approx(1050.0));
}

TEST_CASE("Commission is included in percentage-based position sizing") {
    const std::vector<backtest::Bar> bars = {
        {100, 100, 100, 100},
        {100, 100, 100, 100}
    };
    const std::vector<backtest::SignalInstruction> instructions = {
        {backtest::Signal::Buy, 50.0},
        {backtest::Signal::Hold, 0.0}
    };

    backtest::BacktestConfig config;
    config.initial_cash = 1000.0;
    config.costs.commission_bps = 100.0;

    const auto result =
        backtest::run_backtest(bars, instructions, config);

    CHECK(result.has_open_position);
    CHECK(result.open_position_qty ==
          doctest::Approx(500.0 / 101.0));
    CHECK(result.equity_curve.back() ==
          doctest::Approx(1000.0 - 500.0 / 101.0));
}

TEST_CASE("Repeated SELL signals apply to the remaining position") {
    const std::vector<backtest::Bar> bars = {
        {100, 100, 100, 100},
        {100, 100, 100, 100},
        {100, 100, 100, 100},
        {100, 100, 100, 100}
    };
    const std::vector<backtest::SignalInstruction> instructions = {
        {backtest::Signal::Buy, 100.0},
        {backtest::Signal::Sell, 50.0},
        {backtest::Signal::Sell, 50.0},
        {backtest::Signal::Hold, 0.0}
    };

    backtest::BacktestConfig config;
    config.initial_cash = 1000.0;

    const auto result =
        backtest::run_backtest(bars, instructions, config);

    CHECK(result.has_open_position);
    CHECK(result.open_position_qty == doctest::Approx(2.5));
    CHECK(result.trades.size() == 2);
}

TEST_CASE("Invalid instruction percentages are rejected") {
    const std::vector<backtest::Bar> bars = {
        {100, 100, 100, 100}
    };

    SUBCASE("percent greater than 100") {
        CHECK_THROWS_AS(
            backtest::run_backtest(
                bars,
                {{backtest::Signal::Hold, 101.0}},
                backtest::BacktestConfig{}),
            std::invalid_argument);
    }

    SUBCASE("BUY percent cannot be zero") {
        CHECK_THROWS_AS(
            backtest::run_backtest(
                bars,
                {{backtest::Signal::Buy, 0.0}},
                backtest::BacktestConfig{}),
            std::invalid_argument);
    }

    SUBCASE("HOLD percent must be zero") {
        CHECK_THROWS_AS(
            backtest::run_backtest(
                bars,
                {{backtest::Signal::Hold, 10.0}},
                backtest::BacktestConfig{}),
            std::invalid_argument);
    }
}
