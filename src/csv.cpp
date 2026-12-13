#include "backtest/csv.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <fstream>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>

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

    const bool leap =
        year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    const std::array<int, 12> days = {
        31, leap ? 29 : 28, 31, 30, 31, 30,
        31, 31, 30, 31, 30, 31
    };

    return day >= 1 && day <= days[month - 1];
}

std::runtime_error row_error(
    const std::string& path,
    std::size_t line,
    const std::string& message) {
    return std::runtime_error(
        path + ":" + std::to_string(line) + ": " + message);
}

std::array<std::string, 5> parse_row(
    const std::string& line,
    const std::string& path,
    std::size_t line_number) {
    std::array<std::string, 5> fields;
    std::size_t start = 0;

    for (std::size_t i = 0; i < 4; ++i) {
        const std::size_t comma = line.find(',', start);
        if (comma == std::string::npos) {
            throw row_error(path, line_number, "expected 5 CSV columns");
        }
        fields[i] = trim(line.substr(start, comma - start));
        start = comma + 1;
    }

    if (line.find(',', start) != std::string::npos) {
        throw row_error(
            path, line_number, "expected exactly 5 CSV columns");
    }

    fields[4] = trim(line.substr(start));
    return fields;
}

double parse_price(
    const std::string& field,
    const std::string& path,
    std::size_t line,
    const std::string& name) {
    if (field.empty()) {
        throw row_error(path, line, "empty " + name + " value");
    }

    double value = 0.0;
    std::size_t parsed = 0;

    try {
        value = std::stod(field, &parsed);
    } catch (const std::exception&) {
        throw row_error(path, line, "invalid numeric value for " + name);
    }

    if (parsed != field.size() || !std::isfinite(value)) {
        throw row_error(path, line, "invalid numeric value for " + name);
    }

    if (value <= 0.0) {
        throw row_error(path, line, name + " must be greater than zero");
    }

    return value;
}

}

HistoricalData load_ohlc_csv(const std::string& path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("cannot open CSV file: " + path);
    }

    std::string line;
    if (!std::getline(input, line)) {
        throw std::runtime_error("CSV file is empty: " + path);
    }

    if (line.size() >= 3 &&
        static_cast<unsigned char>(line[0]) == 0xEF &&
        static_cast<unsigned char>(line[1]) == 0xBB &&
        static_cast<unsigned char>(line[2]) == 0xBF) {
        line.erase(0, 3);
    }

    if (trim(line) != "date,open,high,low,close") {
        throw row_error(
            path, 1, "expected header date,open,high,low,close");
    }

    HistoricalData data;
    std::string previous_date;
    std::size_t line_number = 1;

    while (std::getline(input, line)) {
        ++line_number;
        line = trim(line);
        if (line.empty()) {
            continue;
        }

        const auto fields = parse_row(line, path, line_number);
        const std::string date = fields[0];

        if (!valid_date(date)) {
            throw row_error(
                path, line_number,
                "date must be a valid calendar date in YYYY-MM-DD format");
        }

        if (!previous_date.empty() && date <= previous_date) {
            throw row_error(
                path, line_number,
                date == previous_date
                    ? "duplicate date: " + date
                    : "dates must be in strictly increasing order");
        }

        const double open = parse_price(fields[1], path, line_number, "open");
        const double high = parse_price(fields[2], path, line_number, "high");
        const double low = parse_price(fields[3], path, line_number, "low");
        const double close = parse_price(fields[4], path, line_number, "close");

        if (high < std::max(open, close)) {
            throw row_error(path, line_number, "high is below open or close");
        }
        if (low > std::min(open, close)) {
            throw row_error(path, line_number, "low is above open or close");
        }
        if (low > high) {
            throw row_error(path, line_number, "low exceeds high");
        }

        data.dates.push_back(date);
        data.bars.push_back({open, high, low, close});
        previous_date = date;
    }

    if (input.bad()) {
        throw std::runtime_error("error reading CSV file: " + path);
    }
    if (data.bars.empty()) {
        throw std::runtime_error(
            "CSV file contains no data rows: " + path);
    }

    return data;
}

}
