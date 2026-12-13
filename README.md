# SMA Backtester

Бэктестер для проверки встроенной SMA-стратегии или пользовательских сигналов на исторических данных.

[![CI/CD Pipeline](https://github.com/DanPatserkovskiy/backtester/actions/workflows/ci.yml/badge.svg)](https://github.com/DanPatserkovskiy/backtester/actions/workflows/ci.yml)

## Возможности

- Загрузка исторических OHLC-данных из CSV.
- Проверка встроенной стратегии пересечения короткой и длинной SMA.
- Проверка пользовательских сигналов `BUY`, `SELL`, `HOLD` из CSV.
- Расчёт размера позиции как процента доступных средств или текущей позиции.
- Учёт комиссии и проскальзывания.
- Расчёт доходности, максимальной просадки, Sharpe на бар, PnL и итоговой стоимости счёта.
- Создание CSV- и HTML/SVG-отчётов.

## Структура проекта

- `include/backtest/` — заголовочные файлы.
- `src/` — реализация бэктестера, CSV-загрузчиков, отчётов и CLI.
- `tests/` — модульные тесты на doctest.
- `benchmarks/` — бенчмарки на Google Benchmark.
- `data/` — примеры входных CSV-файлов.

## Сборка и тесты

Требуются CMake 3.14 или новее, компилятор C++17 и Git. Зависимости doctest и Google Benchmark загружаются через CMake.

В Windows откройте PowerShell или терминал VSCode в папке проекта:

```powershell
cmake -S . -B build -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure