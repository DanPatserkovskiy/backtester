#include "backtest/signals_csv.hpp"

#include <cctype>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace backtest {
namespace {

std::string trim(const std::string& value) {
    std::size_t first = 0;
    while (first < value.size() &&
           std::isspace(static_cast<unsigned char>(value[first]))) {
        ++first;
    }

    std::size_t last = value.size();
    while (last > first &&
           std::isspace(static_cast<unsigned char>(value[last - 1]))) {
        --last;
    }

    return value.substr(first, last - first);
}

bool is_digit(char value) {
    return value >= '0' && value <= '9';
}

int two_digits(const std::string& value, std::size_t offset) {
    return (value[offset] - '0') * 10 + (value[offset + 1] - '0');
}

int four_digits(const std::string& value, std::size_t offset) {
    return (value[offset] - '0') * 1000 +
           (value[offset + 1] - '0') * 100 +
           (value[offset + 2] - '0') * 10 +
           (value[offset + 3] - '0');
}

bool valid_date(const std::string& date) {
    if (date.size() != 10 || date[4] != '-' || date[7] != '-') {
        return false;
    }

    for (std::size_t i = 0; i < date.size(); ++i) {
        if (i != 4 && i != 7 && !is_digit(date[i])) {
            return false;
        }
    }

    const int year = four_digits(date, 0);
    const int month = two_digits(date, 5);
    const int day = two_digits(date, 8);

    if (year == 0 || month < 1 || month > 12) {
        return false;
    }

    const bool leap_year =
        year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);

    const int days_in_month[] = {
        31, leap_year ? 29 : 28, 31, 30, 31, 30,
        31, 31, 30, 31, 30, 31
    };

    return day >= 1 && day <= days_in_month[month - 1];
}

std::runtime_error row_error(
    const std::string& path,
    std::size_t line,
    const std::string& message) {
    return std::runtime_error(
        path + ":" + std::to_string(line) + ": " + message);
}

Signal parse_signal(
    std::string value,
    const std::string& path,
    std::size_t line) {
    value = trim(value);

    for (char& character : value) {
        character = static_cast<char>(
            std::toupper(static_cast<unsigned char>(character)));
    }

    if (value == "BUY") {
        return Signal::Buy;
    }
    if (value == "SELL") {
        return Signal::Sell;
    }
    if (value == "HOLD") {
        return Signal::Hold;
    }

    throw row_error(path, line, "signal must be BUY, SELL, or HOLD");
}

double parse_percent(
    const std::string& text,
    const std::string& path,
    std::size_t line) {
    if (text.empty()) {
        throw row_error(path, line, "percent must not be empty");
    }

    std::size_t parsed = 0;
    double value = 0.0;

    try {
        value = std::stod(text, &parsed);
    } catch (const std::exception&) {
        throw row_error(path, line, "percent must be a number");
    }

    if (parsed != text.size() || !std::isfinite(value)) {
        throw row_error(path, line, "percent must be a finite number");
    }

    if (value < 0.0 || value > 100.0) {
        throw row_error(path, line, "percent must be between 0 and 100");
    }

    return value;
}

}

std::vector<SignalInstruction> load_signals_csv(
    const std::string& path,
    const std::vector<std::string>& market_dates) {
    if (market_dates.empty()) {
        throw std::invalid_argument(
            "market_dates must not be empty");
    }

    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("cannot open signal CSV file: " + path);
    }

    std::string line;
    if (!std::getline(input, line)) {
        throw std::runtime_error("signal CSV file is empty: " + path);
    }

    if (line.size() >= 3 &&
        static_cast<unsigned char>(line[0]) == 0xEF &&
        static_cast<unsigned char>(line[1]) == 0xBB &&
        static_cast<unsigned char>(line[2]) == 0xBF) {
        line.erase(0, 3);
    }

    if (trim(line) != "date,signal,percent") {
        throw row_error(path, 1, "expected header date,signal,percent");
    }

    std::vector<SignalInstruction> instructions;
    instructions.reserve(market_dates.size());

    std::string previous_date;
    std::size_t line_number = 1;

    while (std::getline(input, line)) {
        ++line_number;
        line = trim(line);

        if (line.empty()) {
            continue;
        }

        const std::size_t first_comma = line.find(',');
        const std::size_t second_comma =
            first_comma == std::string::npos
                ? std::string::npos
                : line.find(',', first_comma + 1);

        if (first_comma == std::string::npos ||
            second_comma == std::string::npos ||
            line.find(',', second_comma + 1) != std::string::npos) {
            throw row_error(
                path, line_number, "expected exactly 3 CSV columns");
        }

        const std::string date =
            trim(line.substr(0, first_comma));
        const std::string signal_text =
            trim(line.substr(first_comma + 1,
                             second_comma - first_comma - 1));
        const std::string percent_text =
            trim(line.substr(second_comma + 1));

        if (!valid_date(date)) {
            throw row_error(
                path, line_number,
                "date must be a valid YYYY-MM-DD calendar date");
        }

        if (!previous_date.empty() && date <= previous_date) {
            throw row_error(
                path, line_number,
                date == previous_date
                    ? "duplicate date: " + date
                    : "dates must be in strictly increasing order");
        }

        const std::size_t index = instructions.size();
        if (index >= market_dates.size()) {
            throw row_error(
                path, line_number,
                "more signal rows than market bars");
        }

        if (date != market_dates[index]) {
            throw row_error(
                path, line_number,
                "signal date " + date +
                    " does not match market date " + market_dates[index]);
        }

        const Signal signal =
            parse_signal(signal_text, path, line_number);
        const double percent =
            parse_percent(percent_text, path, line_number);

        if (signal == Signal::Hold && percent != 0.0) {
            throw row_error(
                path, line_number, "HOLD requires percent 0");
        }

        if (signal != Signal::Hold && percent <= 0.0) {
            throw row_error(
                path, line_number,
                "BUY and SELL require percent greater than 0");
        }

        instructions.push_back({signal, percent});
        previous_date = date;
    }

    if (input.bad()) {
        throw std::runtime_error("error reading signal CSV file: " + path);
    }

    if (instructions.size() != market_dates.size()) {
        throw std::runtime_error(
            "signal CSV must contain exactly one row per market bar; "
            "expected " + std::to_string(market_dates.size()) +
            ", got " + std::to_string(instructions.size()));
    }

    return instructions;
}

}
