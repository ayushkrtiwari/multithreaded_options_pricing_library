#pragma once

#include <cstddef>
#include <cstdint>

namespace optprice {

/// Option payoff right.
enum class OptionType : std::uint8_t {
    Call = 0,
    Put = 1
};

/// Exercise style.
enum class ExerciseStyle : std::uint8_t {
    European = 0,
    American = 1
};

/// Pricing model selector used by PricerFactory.
enum class PricingModelType : std::uint8_t {
    BlackScholes = 0,
    BinomialCRR = 1,
    MonteCarlo = 2,
    MonteCarloParallel = 3
};

/// Vanilla option contract parameters.
struct OptionContract {
    double spot{100.0};            // S: Current underlying price
    double strike{100.0};          // K: Strike price
    double rate{0.05};             // r: Continuously compounded risk-free rate
    double dividend_yield{0.0};    // q: Continuous dividend yield
    double volatility{0.20};       // sigma: Annualized volatility
    double maturity{1.0};          // T: Time to maturity in years
    OptionType type{OptionType::Call};
    ExerciseStyle style{ExerciseStyle::European};
};

/// First- and second-order analytical Black-Scholes Greeks.
struct Greeks {
    double delta{0.0};   // dV / dS
    double gamma{0.0};   // d^2V / dS^2
    double vega{0.0};    // dV / d(sigma) (per 1.0 vol unit)
    double theta{0.0};   // dV / dt (per year, negative as time passes)
    double rho{0.0};     // dV / dr (per 1.0 rate unit)
};

/// Pricing result with optional Monte Carlo standard error.
struct PricingResult {
    double price{0.0};
    double std_error{0.0};
};

/// Configuration parameters for PricerFactory.
struct PricerConfig {
    std::size_t binomial_steps{500};
    std::size_t mc_paths{1'000'000};
    std::size_t num_threads{0};  // 0 = hardware_concurrency()
    std::uint64_t seed{0x9E3779B97F4A7C15ULL};
    bool antithetic{true};
};

}  // namespace optprice
