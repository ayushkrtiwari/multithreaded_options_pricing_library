#pragma once

#include "optprice/types.hpp"

#include <string_view>

namespace optprice {

/// Abstract interface for option pricing models (Factory pattern target).
class IOptionPricer {
public:
    virtual ~IOptionPricer() = default;

    /// Returns the human-readable model name.
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;

    /// Computes the fair value of the given option contract.
    [[nodiscard]] virtual double price(const OptionContract& contract) const = 0;
};

}  // namespace optprice
