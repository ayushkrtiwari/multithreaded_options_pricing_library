#include "optprice/optprice.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <thread>
#include <vector>

namespace {

volatile double g_sink = 0.0;

void bench_black_scholes_latency() {
    constexpr std::size_t kIterations = 10'000'000;
    optprice::OptionContract c{
        100.0, 100.0, 0.05, 0.01, 0.20, 1.0,
        optprice::OptionType::Call, optprice::ExerciseStyle::European
    };

    double acc = 0.0;
    const auto t0 = std::chrono::steady_clock::now();
    for (std::size_t i = 0; i < kIterations; ++i) {
        c.spot = 95.0 + static_cast<double>(i & 15U);
        acc += optprice::BlackScholesPricer::price_european(c);
    }
    const auto t1 = std::chrono::steady_clock::now();
    g_sink = acc;

    const double total_ns = static_cast<double>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
    const double ns_per_opt = total_ns / static_cast<double>(kIterations);

    std::cout << "[Black-Scholes Latency] " << kIterations << " evaluations in "
              << std::fixed << std::setprecision(2) << (total_ns / 1e6) << " ms -> "
              << std::setprecision(2) << ns_per_opt << " ns/option\n";
}

void bench_monte_carlo_scaling() {
    constexpr std::size_t kPaths = 100'000'000;
    const optprice::OptionContract c{
        100.0, 100.0, 0.05, 0.01, 0.20, 1.0,
        optprice::OptionType::Call, optprice::ExerciseStyle::European
    };

    const std::size_t hw = std::max<std::size_t>(1, std::thread::hardware_concurrency());
    std::vector<std::size_t> thread_counts = {1};
    if (hw >= 2) thread_counts.push_back(2);
    if (hw >= 4) thread_counts.push_back(4);
    if (hw >= 8) thread_counts.push_back(8);
    if (hw != 1 && hw != 2 && hw != 4 && hw != 8) thread_counts.push_back(hw);

    std::cout << "\n[Monte Carlo Scaling] " << (kPaths / 1'000'000) << "M paths (antithetic)\n";
    std::cout << std::left << std::setw(12) << "Threads"
              << std::right << std::setw(14) << "Time (ms)"
              << std::setw(18) << "Throughput"
              << std::setw(12) << "Speedup"
              << std::setw(14) << "Price" << "\n";
    std::cout << std::string(70, '-') << "\n";

    double single_ms = 0.0;
    for (std::size_t threads : thread_counts) {
        optprice::MonteCarloPricer mc(kPaths, threads, 0x123456789ABCDEF0ULL, true);
        // Warm-up pool threads
        (void)mc.price(c);

        const auto t0 = std::chrono::steady_clock::now();
        const optprice::PricingResult res = mc.price_with_stats(c);
        const auto t1 = std::chrono::steady_clock::now();

        const double ms = static_cast<double>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count()) / 1e6;
        if (threads == 1) {
            single_ms = ms;
        }
        const double paths_per_sec = static_cast<double>(kPaths) / (ms * 1e-3);
        const double speedup = (single_ms > 0.0) ? (single_ms / ms) : 1.0;

        std::cout << std::left << std::setw(12) << threads
                  << std::right << std::fixed << std::setprecision(2)
                  << std::setw(14) << ms
                  << std::setw(13) << (paths_per_sec / 1e6) << " M/s"
                  << std::setw(11) << speedup << "x"
                  << std::setw(14) << std::setprecision(4) << res.price << "\n";
    }
}

}  // namespace

int main() {
    bench_black_scholes_latency();
    bench_monte_carlo_scaling();
    return 0;
}
