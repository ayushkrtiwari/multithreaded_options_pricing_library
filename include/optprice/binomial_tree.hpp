#pragma once

#include "optprice/math_utils.hpp"
#include "optprice/pricer_interface.hpp"
#include "optprice/types.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace optprice {

/// Cox-Ross-Rubinstein (CRR) binomial tree pricer for European and American options.
class BinomialTreePricer final : public IOptionPricer {
public:
    explicit BinomialTreePricer(std::size_t steps = 500) : steps_(steps) {
        if (steps_ == 0) {
            throw std::invalid_argument("BinomialTreePricer requires steps >= 1");
        }
    }

    [[nodiscard]] std::string_view name() const noexcept override { return "BinomialCRR"; }
    [[nodiscard]] std::size_t steps() const noexcept { return steps_; }

    [[nodiscard]] double price(const OptionContract& c) const override {
        if (c.maturity <= 0.0) {
            return math::intrinsic_payoff(c.spot, c.strike, c.type);
        }
        if (c.volatility <= 0.0) {
            const double fwd = c.spot * std::exp((c.rate - c.dividend_yield) * c.maturity);
            const double eu = std::exp(-c.rate * c.maturity) *
                              math::intrinsic_payoff(fwd, c.strike, c.type);
            if (c.style == ExerciseStyle::American) {
                return std::max(eu, math::intrinsic_payoff(c.spot, c.strike, c.type));
            }
            return eu;
        }

        const double dt = c.maturity / static_cast<double>(steps_);
        const double u = std::exp(c.volatility * std::sqrt(dt));
        const double d = 1.0 / u;
        const double growth = std::exp((c.rate - c.dividend_yield) * dt);
        const double p = (growth - d) / (u - d);
        if (p < 0.0 || p > 1.0) {
            throw std::domain_error("Binomial tree risk-neutral probability out of [0, 1]");
        }
        const double one_minus_p = 1.0 - p;
        const double disc = std::exp(-c.rate * dt);

        std::vector<double> values(steps_ + 1);
        const double u_sq = u * u;

        // Terminal payoffs at step N
        double spot_j = c.spot * std::pow(d, static_cast<double>(steps_));
        for (std::size_t j = 0; j <= steps_; ++j) {
            values[j] = math::intrinsic_payoff(spot_j, c.strike, c.type);
            spot_j *= u_sq;
        }

        // Backward induction
        for (std::size_t i = steps_; i > 0; --i) {
            const std::size_t step_idx = i - 1;
            double spot_node = (c.style == ExerciseStyle::American)
                                   ? c.spot * std::pow(d, static_cast<double>(step_idx))
                                   : 0.0;

            for (std::size_t j = 0; j <= step_idx; ++j) {
                double val = disc * (p * values[j + 1] + one_minus_p * values[j]);
                if (c.style == ExerciseStyle::American) {
                    const double exercise = math::intrinsic_payoff(spot_node, c.strike, c.type);
                    val = std::max(val, exercise);
                    spot_node *= u_sq;
                }
                values[j] = val;
            }
        }

        return values[0];
    }

private:
    std::size_t steps_;
};

}  // namespace optprice
