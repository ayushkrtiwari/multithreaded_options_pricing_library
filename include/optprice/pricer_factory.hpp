#pragma once

#include "optprice/binomial_tree.hpp"
#include "optprice/black_scholes.hpp"
#include "optprice/monte_carlo.hpp"
#include "optprice/pricer_interface.hpp"
#include "optprice/types.hpp"

#include <memory>
#include <stdexcept>

namespace optprice {

/// Factory creating concrete IOptionPricer instances from PricingModelType (Factory pattern).
class PricerFactory {
public:
    [[nodiscard]] static std::unique_ptr<IOptionPricer> create(
        PricingModelType model, const PricerConfig& config = PricerConfig{}) {
        switch (model) {
            case PricingModelType::BlackScholes:
                return std::make_unique<BlackScholesPricer>();
            case PricingModelType::BinomialCRR:
                return std::make_unique<BinomialTreePricer>(config.binomial_steps);
            case PricingModelType::MonteCarlo:
                return std::make_unique<MonteCarloPricer>(
                    config.mc_paths, 1, config.seed, config.antithetic);
            case PricingModelType::MonteCarloParallel:
                return std::make_unique<MonteCarloPricer>(
                    config.mc_paths, config.num_threads, config.seed, config.antithetic);
        }
        throw std::invalid_argument("Unknown PricingModelType");
    }
};

}  // namespace optprice
