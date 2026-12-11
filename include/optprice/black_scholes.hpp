#pragma once

#include "optprice/math_utils.hpp"
#include "optprice/pricer_interface.hpp"
#include "optprice/types.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace optprice {

/// Analytical Black-Scholes-Merton pricer and Greeks calculator for European options.
class BlackScholesPricer final : public IOptionPricer {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "BlackScholes"; }

    [[nodiscard]] double price(const OptionContract& contract) const override {
        if (contract.style != ExerciseStyle::European) {
            throw std::invalid_argument("BlackScholesPricer only supports European options");
        }
        return price_european(contract);
    }

    /// Fast inline analytical Black-Scholes-Merton price.
    [[nodiscard]] static inline double price_european(const OptionContract& c) noexcept {
        if (c.maturity <= 0.0) {
            return math::intrinsic_payoff(c.spot, c.strike, c.type);
        }
        if (c.spot <= 0.0 || c.strike <= 0.0) {
            if (c.type == OptionType::Call) {
                return std::max(0.0, c.spot * std::exp(-c.dividend_yield * c.maturity) -
                                         c.strike * std::exp(-c.rate * c.maturity));
            }
            return std::max(0.0, c.strike * std::exp(-c.rate * c.maturity) -
                                     c.spot * std::exp(-c.dividend_yield * c.maturity));
        }
        if (c.volatility <= 0.0) {
            const double fwd_spot = c.spot * std::exp(-c.dividend_yield * c.maturity);
            const double disc_strike = c.strike * std::exp(-c.rate * c.maturity);
            return (c.type == OptionType::Call) ? std::max(0.0, fwd_spot - disc_strike)
                                                : std::max(0.0, disc_strike - fwd_spot);
        }

        const double sqrt_t = std::sqrt(c.maturity);
        const double vol_sqrt_t = c.volatility * sqrt_t;
        const double d1 = (std::log(c.spot / c.strike) +
                           (c.rate - c.dividend_yield + 0.5 * c.volatility * c.volatility) *
                               c.maturity) /
                          vol_sqrt_t;
        const double d2 = d1 - vol_sqrt_t;

        const double disc_q = std::exp(-c.dividend_yield * c.maturity);
        const double disc_r = std::exp(-c.rate * c.maturity);

        if (c.type == OptionType::Call) {
            return c.spot * disc_q * math::norm_cdf(d1) -
                   c.strike * disc_r * math::norm_cdf(d2);
        }
        return c.strike * disc_r * math::norm_cdf(-d2) -
               c.spot * disc_q * math::norm_cdf(-d1);
    }

    /// Computes analytical Black-Scholes-Merton Greeks (Delta, Gamma, Vega, Theta, Rho).
    [[nodiscard]] static inline Greeks greeks(const OptionContract& c) noexcept {
        Greeks g{};
        if (c.maturity <= 0.0 || c.volatility <= 0.0 || c.spot <= 0.0 || c.strike <= 0.0) {
            return g;
        }

        const double sqrt_t = std::sqrt(c.maturity);
        const double vol_sqrt_t = c.volatility * sqrt_t;
        const double d1 = (std::log(c.spot / c.strike) +
                           (c.rate - c.dividend_yield + 0.5 * c.volatility * c.volatility) *
                               c.maturity) /
                          vol_sqrt_t;
        const double d2 = d1 - vol_sqrt_t;

        const double disc_q = std::exp(-c.dividend_yield * c.maturity);
        const double disc_r = std::exp(-c.rate * c.maturity);
        const double pdf_d1 = math::norm_pdf(d1);

        g.gamma = (disc_q * pdf_d1) / (c.spot * vol_sqrt_t);
        g.vega = c.spot * disc_q * pdf_d1 * sqrt_t;

        const double common_theta = -(c.spot * disc_q * pdf_d1 * c.volatility) / (2.0 * sqrt_t);

        if (c.type == OptionType::Call) {
            const double cdf_d1 = math::norm_cdf(d1);
            const double cdf_d2 = math::norm_cdf(d2);
            g.delta = disc_q * cdf_d1;
            g.theta = common_theta - c.rate * c.strike * disc_r * cdf_d2 +
                      c.dividend_yield * c.spot * disc_q * cdf_d1;
            g.rho = c.strike * c.maturity * disc_r * cdf_d2;
        } else {
            const double cdf_neg_d1 = math::norm_cdf(-d1);
            const double cdf_neg_d2 = math::norm_cdf(-d2);
            g.delta = -disc_q * cdf_neg_d1;
            g.theta = common_theta + c.rate * c.strike * disc_r * cdf_neg_d2 -
                      c.dividend_yield * c.spot * disc_q * cdf_neg_d1;
            g.rho = -c.strike * c.maturity * disc_r * cdf_neg_d2;
        }
        return g;
    }
};

}  // namespace optprice
