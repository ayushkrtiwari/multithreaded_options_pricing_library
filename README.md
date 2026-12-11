# Multithreaded Options Pricing Library

A C++17 **header-only** quantitative options pricing library supporting **Black-Scholes-Merton**, analytical **Greeks**, **Implied Volatility**, **Cox-Ross-Rubinstein Binomial Trees** (European & American), and **Parallel Monte Carlo** using a custom `std::thread` **ThreadPool** and **per-thread `xoshiro256++` RNGs**.

## Features

- **Header-Only (`include/optprice/optprice.hpp`)**: Zero external runtime dependencies; drop directly into any C++17 project.
- **Factory Pattern (`PricerFactory`)**: Instantiates `BlackScholesPricer`, `BinomialTreePricer`, or `MonteCarloPricer` behind `IOptionPricer`.
- **Black-Scholes & Greeks**: Closed-form European prices with continuous dividend yield plus analytical Delta, Gamma, Vega, Theta, and Rho.
- **Implied Volatility**: Safeguarded Newton-Raphson + bisection solver (`try_implied_volatility` / `implied_volatility`).
- **Binomial Trees (CRR)**: $O(N)$ memory backward-induction solver supporting both European and American early-exercise options.
- **Parallel Monte Carlo**: Custom `ThreadPool` + `SplitMix64`-seeded per-thread `ThreadLocalRng` (`xoshiro256++` + Box-Muller + antithetic variates) for lock-free multi-core scaling.

## Building & Running Tests

### GCC / Clang
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/optprice_benchmarks
```

### MSVC (Visual Studio)
```powershell
cmake -S . -B build-msvc -G "Visual Studio 17 2022" -A x64
cmake --build build-msvc --config Release
ctest --test-dir build-msvc -C Release --output-on-failure
.\build-msvc\Release\optprice_benchmarks.exe
```

## Verification

GoogleTest suite (`tests/test_pricing.cpp`) verifies:
- Analytical Black-Scholes prices against closed-form reference values
- Analytical Greeks against central finite-difference numerical derivatives
- Put-call parity across Black-Scholes, Binomial CRR, and Monte Carlo
- Implied volatility round-trip accuracy and arbitrage bound rejection
- American early-exercise bounds and single/multi-threaded Monte Carlo convergence

## Development & Contribution

Use CMake 3.21+ and Ninja. Run both development and production-release checks with:

```powershell
pwsh -File scripts/check.ps1
```

The script uses `dev` (Debug) and `release` (Release) CMake presets. See [CONTRIBUTING.md](CONTRIBUTING.md) for workflow, coding, testing, and pull-request expectations. Security reports follow [SECURITY.md](SECURITY.md).

Until remote CI is re-enabled, the local check is the source of truth for validation.
