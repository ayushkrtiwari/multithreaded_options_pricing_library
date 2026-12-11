#pragma once

#include "optprice/math_utils.hpp"
#include "optprice/pricer_interface.hpp"
#include "optprice/rng.hpp"
#include "optprice/thread_pool.hpp"
#include "optprice/types.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

namespace optprice {

/// Monte Carlo European option pricer parallelized via a custom ThreadPool and per-thread RNGs.
class MonteCarloPricer final : public IOptionPricer {
public:
    explicit MonteCarloPricer(std::size_t num_paths = 1'000'000,
                              std::size_t num_threads = 0,
                              std::uint64_t seed = 0x9E3779B97F4A7C15ULL,
                              bool antithetic = true)
        : num_paths_(num_paths),
          num_threads_(resolve_threads(num_threads)),
          seed_(seed),
          antithetic_(antithetic) {
        if (num_paths_ == 0) {
            throw std::invalid_argument("MonteCarloPricer requires num_paths >= 1");
        }
        if (num_threads_ > 1) {
            pool_ = std::make_shared<ThreadPool>(num_threads_);
        }
    }

    /// Construct using an externally managed ThreadPool.
    MonteCarloPricer(std::shared_ptr<ThreadPool> pool,
                     std::size_t num_paths,
                     std::uint64_t seed = 0x9E3779B97F4A7C15ULL,
                     bool antithetic = true)
        : num_paths_(num_paths),
          num_threads_(pool ? pool->thread_count() : 1),
          seed_(seed),
          antithetic_(antithetic),
          pool_(std::move(pool)) {
        if (num_paths_ == 0) {
            throw std::invalid_argument("MonteCarloPricer requires num_paths >= 1");
        }
    }

    [[nodiscard]] std::string_view name() const noexcept override {
        return (num_threads_ > 1) ? "MonteCarloParallel" : "MonteCarlo";
    }

    [[nodiscard]] std::size_t num_paths() const noexcept { return num_paths_; }
    [[nodiscard]] std::size_t num_threads() const noexcept { return num_threads_; }

    [[nodiscard]] double price(const OptionContract& contract) const override {
        return price_with_stats(contract).price;
    }

    /// Prices a European option and returns both discounted price and standard error.
    [[nodiscard]] PricingResult price_with_stats(const OptionContract& c) const {
        if (c.style != ExerciseStyle::European) {
            throw std::invalid_argument("MonteCarloPricer only supports European options");
        }
        if (c.maturity <= 0.0) {
            return PricingResult{math::intrinsic_payoff(c.spot, c.strike, c.type), 0.0};
        }

        const double disc = std::exp(-c.rate * c.maturity);
        if (c.volatility <= 0.0) {
            const double fwd = c.spot * std::exp((c.rate - c.dividend_yield) * c.maturity);
            return PricingResult{disc * math::intrinsic_payoff(fwd, c.strike, c.type), 0.0};
        }

        const std::size_t tasks = (pool_ && num_threads_ > 1) ? num_threads_ : 1;
        std::vector<ChunkAccumulator> accumulators(tasks);

        if (tasks == 1) {
            accumulators[0] = simulate_chunk(c, num_paths_, 0);
        } else {
            const std::size_t base_chunk = num_paths_ / tasks;
            const std::size_t rem = num_paths_ % tasks;

            pool_->parallel_for(tasks, [&](std::size_t tid) {
                const std::size_t count = base_chunk + (tid < rem ? 1 : 0);
                if (count > 0) {
                    accumulators[tid] = simulate_chunk(c, count, static_cast<std::uint64_t>(tid));
                }
            });
        }

        double total_sum = 0.0;
        double total_sum_sq = 0.0;
        std::size_t total_samples = 0;

        for (const auto& acc : accumulators) {
            total_sum += acc.sum;
            total_sum_sq += acc.sum_sq;
            total_samples += acc.sample_count;
        }

        if (total_samples == 0) {
            return PricingResult{0.0, 0.0};
        }

        const double n = static_cast<double>(total_samples);
        const double mean = total_sum / n;
        const double variance = std::max(0.0, (total_sum_sq / n) - (mean * mean));
        const double std_err = disc * std::sqrt(variance / n);
        return PricingResult{disc * mean, std_err};
    }

private:
    struct ChunkAccumulator {
        double sum{0.0};
        double sum_sq{0.0};
        std::size_t sample_count{0};
    };

    static std::size_t resolve_threads(std::size_t requested) noexcept {
        if (requested > 0) {
            return requested;
        }
        return std::max<std::size_t>(1, std::thread::hardware_concurrency());
    }

    [[nodiscard]] ChunkAccumulator simulate_chunk(const OptionContract& c,
                                                  std::size_t paths,
                                                  std::uint64_t stream_id) const noexcept {
        ThreadLocalRng rng(seed_, stream_id);
        const double drift = (c.rate - c.dividend_yield - 0.5 * c.volatility * c.volatility) *
                             c.maturity;
        const double vol_sqrt_t = c.volatility * std::sqrt(c.maturity);
        const double base_spot = c.spot * std::exp(drift);
        const double strike = c.strike;
        const bool is_call = (c.type == OptionType::Call);

        auto payoff = [strike, is_call](double s) noexcept -> double {
            return is_call ? (s > strike ? s - strike : 0.0)
                           : (strike > s ? strike - s : 0.0);
        };

        ChunkAccumulator acc;

        if (antithetic_) {
            const std::size_t pairs = paths / 2;
            const std::size_t quad_blocks = pairs / 2;
            double sum0 = 0.0;
            double sum1 = 0.0;
            double sum_sq0 = 0.0;
            double sum_sq1 = 0.0;

            for (std::size_t i = 0; i < quad_blocks; ++i) {
                const double z0 = rng.next_normal();
                const double z1 = rng.next_normal();

                const double f0 = std::exp(vol_sqrt_t * z0);
                const double y0 = 0.5 * (payoff(base_spot * f0) + payoff(base_spot / f0));
                sum0 += y0;
                sum_sq0 += y0 * y0;

                const double f1 = std::exp(vol_sqrt_t * z1);
                const double y1 = 0.5 * (payoff(base_spot * f1) + payoff(base_spot / f1));
                sum1 += y1;
                sum_sq1 += y1 * y1;
            }
            acc.sum += sum0 + sum1;
            acc.sum_sq += sum_sq0 + sum_sq1;
            acc.sample_count += quad_blocks * 2;

            if (pairs % 2 == 1) {
                const double z0 = rng.next_normal();
                const double f0 = std::exp(vol_sqrt_t * z0);
                const double y0 = 0.5 * (payoff(base_spot * f0) + payoff(base_spot / f0));
                acc.sum += y0;
                acc.sum_sq += y0 * y0;
                acc.sample_count += 1;
            }

            if (paths % 2 == 1) {
                const double z0 = rng.next_normal();
                const double y = payoff(base_spot * std::exp(vol_sqrt_t * z0));
                acc.sum += y;
                acc.sum_sq += y * y;
                acc.sample_count += 1;
            }
        } else {
            const std::size_t pair_blocks = paths / 2;
            double sum0 = 0.0;
            double sum1 = 0.0;
            double sum_sq0 = 0.0;
            double sum_sq1 = 0.0;
            for (std::size_t i = 0; i < pair_blocks; ++i) {
                const double z0 = rng.next_normal();
                const double z1 = rng.next_normal();

                const double y0 = payoff(base_spot * std::exp(vol_sqrt_t * z0));
                const double y1 = payoff(base_spot * std::exp(vol_sqrt_t * z1));
                sum0 += y0;
                sum1 += y1;
                sum_sq0 += y0 * y0;
                sum_sq1 += y1 * y1;
            }
            acc.sum += sum0 + sum1;
            acc.sum_sq += sum_sq0 + sum_sq1;
            acc.sample_count += pair_blocks * 2;

            if (paths % 2 == 1) {
                const double z0 = rng.next_normal();
                const double y = payoff(base_spot * std::exp(vol_sqrt_t * z0));
                acc.sum += y;
                acc.sum_sq += y * y;
                acc.sample_count += 1;
            }
        }

        return acc;
    }

    std::size_t num_paths_;
    std::size_t num_threads_;
    std::uint64_t seed_;
    bool antithetic_;
    std::shared_ptr<ThreadPool> pool_;
};

}  // namespace optprice
