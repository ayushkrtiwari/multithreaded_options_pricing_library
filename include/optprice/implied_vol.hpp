#pragma once

#include "optprice/black_scholes.hpp"
#include "optprice/types.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>

namespace optprice {

/// Solves for Black-Scholes implied volatility using safeguarded Newton-Raphson + bisection.
/// Returns std::nullopt if market_price violates no-arbitrage bounds or inputs are invalid.
[[nodiscard]] inline std::optional<double> try_implied_volatility(
    const OptionContract& base_contract, double market_price,
    double tol = 1e-8, int max_iterations = 100) noexcept {
    if (base_contract.maturity <= 0.0 || base_contract.spot <= 0.0 || base_contract.strike <= 0.0 ||
        market_price < 0.0) {
        return std::nullopt;
    }

    const double disc_q = std::exp(-base_contract.dividend_yield * base_contract.maturity);
    const double disc_r = std::exp(-base_contract.rate * base_contract.maturity);
    const double fwd_spot = base_contract.spot * disc_q;
    const double disc_strike = base_contract.strike * disc_r;

    const double lower_bound = (base_contract.type == OptionType::Call)
                                   ? std::max(0.0, fwd_spot - disc_strike)
                                   : std::max(0.0, disc_strike - fwd_spot);
    const double upper_bound = (base_contract.type == OptionType::Call) ? fwd_spot : disc_strike;

    if (market_price < lower_bound - 1e-12 || market_price > upper_bound + 1e-12) {
        return std::nullopt;
    }
    if (std::abs(market_price - lower_bound) <= tol) {
        return 0.0;
    }

    double low = 1e-7;
    double high = 10.0;
    OptionContract c = base_contract;
    c.style = ExerciseStyle::European;

    // Ensure upper bracket covers market_price
    c.volatility = high;
    if (BlackScholesPricer::price_european(c) < market_price) {
        return std::nullopt;
    }

    // Brenner-Subrahmanyam-inspired initial guess clamped inside bracket
    double sigma = std::sqrt(2.0 * 3.14159265358979323846 / c.maturity) *
                   (market_price / c.spot);
    if (!(sigma > low && sigma < high)) {
        sigma = 0.25;
    }

    for (int iter = 0; iter < max_iterations; ++iter) {
        c.volatility = sigma;
        const double price = BlackScholesPricer::price_european(c);
        const double diff = price - market_price;

        if (diff < 0.0) {
            low = sigma;
        } else {
            high = sigma;
        }

        if ((high - low) <= tol) {
            return 0.5 * (low + high);
        }

        const double vega = BlackScholesPricer::greeks(c).vega;
        if (std::abs(diff) <= 1e-13 || (vega > 1e-12 && std::abs(diff / vega) <= tol)) {
            return sigma;
        }

        double next_sigma = 0.5 * (low + high);
        if (vega > 1e-12) {
            const double newton_step = sigma - diff / vega;
            if (newton_step > low && newton_step < high) {
                next_sigma = newton_step;
            }
        }
        sigma = next_sigma;
    }

    return 0.5 * (low + high);
}

/// Convenience wrapper returning implied volatility or throwing std::domain_error.
[[nodiscard]] inline double implied_volatility(const OptionContract& base_contract,
                                               double market_price,
                                               double tol = 1e-8,
                                               int max_iterations = 100) {
    const auto iv = try_implied_volatility(base_contract, market_price, tol, max_iterations);
    if (!iv.has_value()) {
        throw std::domain_error("Market price outside arbitrage bounds for implied volatility");
    }
    return *iv;
}

}  // namespace optprice
