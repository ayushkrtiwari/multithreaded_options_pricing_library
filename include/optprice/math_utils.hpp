#pragma once

#include "optprice/types.hpp"

#include <algorithm>
#include <cmath>

namespace optprice::math {

inline constexpr double kInvSqrt2 = 0.70710678118654752440;
inline constexpr double kInvSqrt2Pi = 0.39894228040143267794;
inline constexpr double kTwoPi = 6.28318530717958647693;

/// Standard normal probability density function phi(x).
[[nodiscard]] inline double norm_pdf(double x) noexcept {
    return kInvSqrt2Pi * std::exp(-0.5 * x * x);
}

/// Standard normal cumulative distribution function Phi(x).
[[nodiscard]] inline double norm_cdf(double x) noexcept {
    return 0.5 * std::erfc(-x * kInvSqrt2);
}

/// Intrinsic payoff of a European/American call or put at spot S.
[[nodiscard]] inline double intrinsic_payoff(double spot, double strike, OptionType type) noexcept {
    if (type == OptionType::Call) {
        return std::max(spot - strike, 0.0);
    }
    return std::max(strike - spot, 0.0);
}

}  // namespace optprice::math
