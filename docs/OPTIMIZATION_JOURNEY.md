# Optimization Journey — Multithreaded Options Pricing Library

All benchmarks below were compiled with **GCC 16.2.0 (`-O3`, MinGW-w64 UCRT x64)** and executed on an **AMD Ryzen 5 7640HS (6 cores / 12 logical threads, Windows)**.

---

## How the Project Started (Initial Design)

1. **Header-Only Architecture (`include/optprice/optprice.hpp`)**:
   - `IOptionPricer` interface + `PricerFactory` (Factory pattern) covering `BlackScholesPricer`, `BinomialTreePricer`, and `MonteCarloPricer`.
   - Analytical Black-Scholes-Merton prices and first/second-order Greeks (Delta, Gamma, Vega, Theta, Rho) with continuous dividend yield.
   - Safeguarded Newton-Raphson + bisection implied volatility solver (`try_implied_volatility`).
   - $O(N)$-space Cox-Ross-Rubinstein binomial tree for European and American options.
2. **Parallel Monte Carlo**:
   - Custom `std::thread` `ThreadPool` dividing `num_paths` into one chunk per worker thread (`parallel_for`).
   - Lock-free `SplitMix64`-seeded per-thread `xoshiro256++` PRNG (`ThreadLocalRng`) with antithetic variates ($+Z$ and $-Z$ sharing one `std::exp` via reciprocal `base_spot / f`).

### Bugs Caught During Initial Bring-Up
- **Constructor Overload Ambiguity**: Reordered `MonteCarloPricer(std::shared_ptr<ThreadPool> pool, std::size_t num_paths, ...)` so passing literal `0` for `num_threads` never collides with a null `std::shared_ptr`.
- **Deep-OTM Implied Volatility Tolerance**: In low-vega wings (`S=100, K=130, sigma=0.05`), stopping on price residual `|diff| <= tol` left `~3.7e-5` error in `sigma`. Updated stopping criterion to check `|diff / vega| <= tol` (vol-space convergence), passing all 14 GoogleTest cases.

---

## Stage 1: Initial Baseline Benchmark (Box-Muller RNG)
- **Tests**: 14 / 14 passed (0.48 s)
- **Black-Scholes Latency**: 10,000,000 evaluations in 497.95 ms → **49.79 ns/option**
- **Monte Carlo (100M antithetic paths, Box-Muller `log` + `sqrt` + `cos` + `sin`)**:

| Threads | Time (ms) | Throughput | Speedup |
|---:|---:|---:|---:|
| 1 | 2680.49 | 37.31 M/s | 1.00x |
| 2 | 1372.39 | 72.87 M/s | 1.95x |
| 4 | 709.93 | 140.86 M/s | 3.78x |
| 8 | 366.75 | 272.66 M/s | 7.31x |
| 12 | 307.57 | 325.13 M/s | 8.72x |

---

## Stage 2: Breaking Scalar Accumulation Dependencies
### Changes Made
- Split `acc.sum` and `acc.sum_sq` inside `MonteCarloPricer::simulate_chunk` into independent dual accumulators (`sum0`/`sum1` and `sum_sq0`/`sum_sq1`) to break the loop-carried floating-point addition dependency chain.

### Stage 2 Results *(executed concurrently alongside sibling project builds)*
- **Tests**: 14 / 14 passed (0.44 s)
- **Black-Scholes Latency**: 10,000,000 evaluations in 489.94 ms → **48.99 ns/option**
- **Monte Carlo (100M antithetic paths)**:
  - 1T: 35.97 M/s | 2T: 72.34 M/s (2.01x) | 4T: 140.73 M/s (3.91x) | 8T: 235.88 M/s (6.56x) | 12T: 281.02 M/s (7.81x)

---

## Stage 3: 128-Layer Ziggurat Normal Generator, `-fno-math-errno`, `-march=native` & LTO
### Changes Made
1. **128-Layer Marsaglia-Tsang Ziggurat (`ThreadLocalRng::next_normal()`)**:
   - Replaced Box-Muller transcendental calls (`std::log`, `std::sqrt`, `std::cos`, `std::sin`) on every sample with a 128-entry Ziggurat lookup table using a single `next_u64()` draw split into layer index, 31-bit magnitude, and sign bit (~98.5% branchless integer compare + 1 multiply; tail/edge rejection only ~1.5%).
2. **Compiler & Linker Tuning**:
   - Added `-fno-math-errno` and `-march=native` (`OPTPRICE_ENABLE_NATIVE_OPT`) plus CMake `INTERPROCEDURAL_OPTIMIZATION_RELEASE` (LTO) on `optprice_benchmarks`.

### Stage 3 Results
- **Tests**: 14 / 14 passed (0.43 s)
- **Black-Scholes Latency**: 10,000,000 evaluations in 493.28 ms → **49.33 ns/option**
- **Monte Carlo (100M antithetic paths)**:

| Threads | Time (ms) | Throughput | Speedup | Price |
|---:|---:|---:|---:|---:|
| 1 | 954.45 | **104.77 M/s** | 1.00x | 9.8265 |
| 2 | 490.69 | **203.79 M/s** | 1.95x | 9.8263 |
| 4 | 275.78 | **362.61 M/s** | 3.46x | 9.8284 |
| 8 | 147.28 | **678.99 M/s** | 6.48x | 9.8258 |
| 12 | **126.17** | **792.60 M/s** | 7.57x | 9.8271 |

- **Net Improvement (Stage 1 → Stage 3)**:
  - Single-thread Monte Carlo: **37.31 M/s → 104.77 M/s (2.81x faster)**
  - 8-thread Monte Carlo: **272.66 M/s → 678.99 M/s (2.49x faster)**
  - 12-thread Monte Carlo: **325.13 M/s → 792.60 M/s (2.44x faster)**
