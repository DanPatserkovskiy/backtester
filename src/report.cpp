#include "backtest/report.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <stdexcept>
#include <string>
#include <vector>

namespace backtest {
namespace {

void validate_report_data(
    const std::string& path,
    const std::vector<std::string>& dates,
    const std::vector<Bar>& bars,
    const std::vector<double>& short_sma,
    const std::vector<double>& long_sma,
    const std::vector<Signal>& signals,
    const Result& strategy,
    const BuyHoldResult& buy_hold) {
    const std::size_t size = bars.size();

    if (size == 0) {
        throw std::invalid_argument("cannot report an empty run");
    }
    if (!dates.empty() && dates.size() != size) {
        throw std::invalid_argument("dates size must match bars size");
    }
    if (short_sma.size() != size || long_sma.size() != size ||
        signals.size() != size || strategy.equity_curve.size() != size ||
        buy_hold.equity_curve.size() != size) {
        throw std::invalid_argument(
            "all report series must have the same size as bars");
    }

    (void)path;
}

std::ofstream open_output(const std::string& path) {
    std::ofstream output(path);
    if (!output) {
        throw std::runtime_error("cannot open output file: " + path);
    }
    output.imbue(std::locale::classic());
    return output;
}

const char* signal_name(Signal signal) {
    switch (signal) {
        case Signal::Buy:
            return "BUY";
        case Signal::Sell:
            return "SELL";
        case Signal::Hold:
            return "HOLD";
    }
    return "UNKNOWN";
}

const Trade* trade_entered_at(const Result& result, std::size_t bar) {
    for (const Trade& trade : result.trades) {
        if (trade.entry_bar == bar) {
            return &trade;
        }
    }
    return nullptr;
}

const Trade* trade_exited_at(const Result& result, std::size_t bar) {
    for (const Trade& trade : result.trades) {
        if (trade.exit_bar == bar) {
            return &trade;
        }
    }
    return nullptr;
}

double min_of(const std::vector<double>& first,
              const std::vector<double>& second,
              const std::vector<double>& third) {
    return std::min(
        std::min(*std::min_element(first.begin(), first.end()),
                 *std::min_element(second.begin(), second.end())),
        *std::min_element(third.begin(), third.end()));
}

double max_of(const std::vector<double>& first,
              const std::vector<double>& second,
              const std::vector<double>& third) {
    return std::max(
        std::max(*std::max_element(first.begin(), first.end()),
                 *std::max_element(second.begin(), second.end())),
        *std::max_element(third.begin(), third.end()));
}

std::string polyline_points(
    const std::vector<double>& values,
    double minimum,
    double maximum,
    double width,
    double height,
    double left,
    double top) {
    const double range = maximum - minimum == 0.0 ? 1.0 : maximum - minimum;
    std::string result;

    for (std::size_t i = 0; i < values.size(); ++i) {
        const double x = left +
            (values.size() == 1
                 ? 0.0
                 : static_cast<double>(i) * width /
                       static_cast<double>(values.size() - 1));
        const double y = top + height -
            (values[i] - minimum) * height / range;

        if (i != 0) {
            result += " ";
        }
        result += std::to_string(x) + "," + std::to_string(y);
    }

    return result;
}

void write_svg_header(std::ofstream& output, const std::string& title) {
    output << "<h2>" << title << "</h2>\n"
           << "<svg viewBox=\"0 0 1000 340\" role=\"img\" "
              "style=\"width:100%;max-width:1000px;"
              "border:1px solid #ddd;background:#fff\">\n";
}

void write_price_chart(
    std::ofstream& output,
    const std::vector<Bar>& bars,
    const std::vector<double>& short_sma,
    const std::vector<double>& long_sma,
    const Result& strategy) {
    std::vector<double> prices;
    prices.reserve(bars.size());
    for (const Bar& bar : bars) {
        prices.push_back(bar.close);
    }

    const double minimum = std::min(
        *std::min_element(prices.begin(), prices.end()),
        std::min(*std::min_element(short_sma.begin(), short_sma.end()),
                 *std::min_element(long_sma.begin(), long_sma.end())));
    const double maximum = std::max(
        *std::max_element(prices.begin(), prices.end()),
        std::max(*std::max_element(short_sma.begin(), short_sma.end()),
                 *std::max_element(long_sma.begin(), long_sma.end())));

    constexpr double left = 55.0;
    constexpr double top = 25.0;
    constexpr double width = 900.0;
    constexpr double height = 270.0;

    write_svg_header(output, "Цена закрытия и SMA");
    output << "<polyline fill=\"none\" stroke=\"#2563eb\" "
              "stroke-width=\"2\" points=\""
           << polyline_points(prices, minimum, maximum, width, height,
                              left, top)
           << "\"/>\n"
           << "<polyline fill=\"none\" stroke=\"#f59e0b\" "
              "stroke-width=\"2\" points=\""
           << polyline_points(short_sma, minimum, maximum, width, height,
                              left, top)
           << "\"/>\n"
           << "<polyline fill=\"none\" stroke=\"#7c3aed\" "
              "stroke-width=\"2\" points=\""
           << polyline_points(long_sma, minimum, maximum, width, height,
                              left, top)
           << "\"/>\n";

    for (std::size_t i = 0; i < bars.size(); ++i) {
        const double x = left +
            (bars.size() == 1
                 ? 0.0
                 : static_cast<double>(i) * width /
                       static_cast<double>(bars.size() - 1));
        const double y = top + height -
            (bars[i].close - minimum) * height /
                (maximum - minimum == 0.0 ? 1.0 : maximum - minimum);

        if (trade_entered_at(strategy, i) != nullptr ||
            (strategy.has_open_position &&
             strategy.open_position_entry_bar == i)) {
            output << "<circle cx=\"" << x << "\" cy=\"" << y
                   << "\" r=\"5\" fill=\"#16a34a\"/>\n";
        }
        if (trade_exited_at(strategy, i) != nullptr) {
            output << "<circle cx=\"" << x << "\" cy=\"" << y
                   << "\" r=\"5\" fill=\"#dc2626\"/>\n";
        }
    }

    output << "<text x=\"55\" y=\"325\" font-size=\"13\">"
              "Цена close: синий | короткая SMA: оранжевая | "
              "длинная SMA: фиолетовая | вход: зелёный | выход: красный"
              "</text>\n</svg>\n";
}

void write_equity_chart(
    std::ofstream& output,
    const Result& strategy,
    const BuyHoldResult& buy_hold) {
    const double minimum = std::min(
        *std::min_element(strategy.equity_curve.begin(),
                          strategy.equity_curve.end()),
        *std::min_element(buy_hold.equity_curve.begin(),
                          buy_hold.equity_curve.end()));
    const double maximum = std::max(
        *std::max_element(strategy.equity_curve.begin(),
                          strategy.equity_curve.end()),
        *std::max_element(buy_hold.equity_curve.begin(),
                          buy_hold.equity_curve.end()));

    constexpr double left = 55.0;
    constexpr double top = 25.0;
    constexpr double width = 900.0;
    constexpr double height = 270.0;

    write_svg_header(output, "Кривая капитала");
    output << "<polyline fill=\"none\" stroke=\"#2563eb\" "
              "stroke-width=\"2\" points=\""
           << polyline_points(strategy.equity_curve, minimum, maximum,
                              width, height, left, top)
           << "\"/>\n"
           << "<polyline fill=\"none\" stroke=\"#16a34a\" "
              "stroke-width=\"2\" points=\""
           << polyline_points(buy_hold.equity_curve, minimum, maximum,
                              width, height, left, top)
           << "\"/>\n"
           << "<text x=\"55\" y=\"325\" font-size=\"13\">"
              "Стратегия: синий | Buy-and-hold: зелёный</text>\n"
              "</svg>\n";
}

}

void write_csv_report(
    const std::string& path,
    const std::vector<std::string>& dates,
    const std::vector<Bar>& bars,
    const std::vector<double>& short_sma,
    const std::vector<double>& long_sma,
    const std::vector<Signal>& signals,
    const Result& strategy,
    const BuyHoldResult& buy_hold) {
    validate_report_data(path, dates, bars, short_sma, long_sma,
                         signals, strategy, buy_hold);

    std::ofstream output = open_output(path);
    output << "date,bar_index,open,high,low,close,short_sma,long_sma,"
              "signal,entry_execution,exit_execution,trade_net_pnl,"
              "strategy_equity,buy_hold_equity\n";
    output << std::setprecision(15);

    for (std::size_t i = 0; i < bars.size(); ++i) {
        const Trade* entry = trade_entered_at(strategy, i);
        const Trade* exit = trade_exited_at(strategy, i);

        output << (dates.empty() ? "" : dates[i]) << ','
               << i << ','
               << bars[i].open << ','
               << bars[i].high << ','
               << bars[i].low << ','
               << bars[i].close << ','
               << short_sma[i] << ','
               << long_sma[i] << ','
               << signal_name(signals[i]) << ',';

        if (entry != nullptr) {
            output << entry->entry_price;
        }
        output << ',';

        if (exit != nullptr) {
            output << exit->exit_price;
        }
        output << ',';

        if (exit != nullptr) {
            output << exit->pnl;
        }
        output << ','
               << strategy.equity_curve[i] << ','
               << buy_hold.equity_curve[i] << '\n';
    }

    if (!output) {
        throw std::runtime_error("failed writing CSV report: " + path);
    }
}

void write_html_report(
    const std::string& path,
    const std::vector<std::string>& dates,
    const std::vector<Bar>& bars,
    const std::vector<double>& short_sma,
    const std::vector<double>& long_sma,
    const std::vector<Signal>& signals,
    const Result& strategy,
    const BuyHoldResult& buy_hold) {
    validate_report_data(path, dates, bars, short_sma, long_sma,
                         signals, strategy, buy_hold);

    std::ofstream output = open_output(path);
    output << "<!doctype html>\n"
              "<html lang=\"ru\"><head><meta charset=\"utf-8\">"
              "<meta name=\"viewport\" content=\"width=device-width,"
              "initial-scale=1\"><title>SMA Backtest Report</title>"
              "<style>body{font:16px system-ui,sans-serif;max-width:1100px;"
              "margin:32px auto;padding:0 16px;color:#172033}"
              "table{border-collapse:collapse}td,th{padding:8px 12px;"
              "border:1px solid #ddd;text-align:left}"
              "</style></head><body>\n"
              "<h1>Отчёт бэктеста SMA</h1>\n"
              "<table><tr><th>Метрика</th><th>Стратегия</th>"
              "<th>Buy-and-hold</th></tr>\n"
              "<tr><td>Total Return</td><td>"
           << strategy.total_return * 100.0
           << "%</td><td>" << buy_hold.total_return * 100.0
           << "%</td></tr>\n"
              "<tr><td>Max Drawdown</td><td>"
           << strategy.max_drawdown * 100.0
           << "%</td><td>" << buy_hold.max_drawdown * 100.0
           << "%</td></tr>\n"
              "<tr><td>Sharpe (per bar, not annualized)</td><td>"
           << strategy.sharpe
           << "</td><td>" << buy_hold.sharpe
           << "</td></tr>\n"
              "<tr><td>Закрытых сделок</td><td>"
           << strategy.trades.size()
           << "</td><td>—</td></tr>\n"
              "<tr><td>Realized PnL</td><td>"
           << strategy.realized_pnl
           << "</td><td>—</td></tr>\n"
              "<tr><td>Unrealized PnL</td><td>"
           << strategy.unrealized_pnl
           << "</td><td>—</td></tr></table>\n";

    write_price_chart(output, bars, short_sma, long_sma, strategy);
    write_equity_chart(output, strategy, buy_hold);

    output << "</body></html>\n";

    if (!output) {
        throw std::runtime_error("failed writing HTML report: " + path);
    }
}

}
