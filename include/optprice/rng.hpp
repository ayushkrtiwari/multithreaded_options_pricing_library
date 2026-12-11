#pragma once

#include "optprice/math_utils.hpp"

#include <array>
#include <cmath>
#include <cstdint>

namespace optprice {

/// SplitMix64 generator used to expand 64-bit seeds into independent per-thread RNG states.
class SplitMix64 {
public:
    explicit constexpr SplitMix64(std::uint64_t seed) noexcept : state_(seed) {}

    constexpr std::uint64_t next() noexcept {
        std::uint64_t z = (state_ += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30U)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27U)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31U);
    }

private:
    std::uint64_t state_;
};

/// Fast, high-quality xoshiro256++ per-thread PRNG with Box-Muller normal generation.
class ThreadLocalRng {
public:
    explicit ThreadLocalRng(std::uint64_t seed = 0x123456789ABCDEF0ULL,
                            std::uint64_t stream_id = 0) noexcept {
        SplitMix64 sm(seed ^ (stream_id * 0x9e3779b97f4a7c15ULL + 0xbf58476d1ce4e5b9ULL));
        state_[0] = sm.next();
        state_[1] = sm.next();
        state_[2] = sm.next();
        state_[3] = sm.next();
        if ((state_[0] | state_[1] | state_[2] | state_[3]) == 0ULL) {
            state_[0] = 0x9e3779b97f4a7c15ULL;
        }
    }

    [[nodiscard]] inline std::uint64_t next_u64() noexcept {
        const std::uint64_t result = rotl(state_[0] + state_[3], 23) + state_[0];
        const std::uint64_t t = state_[1] << 17U;

        state_[2] ^= state_[0];
        state_[3] ^= state_[1];
        state_[1] ^= state_[2];
        state_[0] ^= state_[3];

        state_[2] ^= t;
        state_[3] = rotl(state_[3], 45);
        return result;
    }

    /// Returns a uniform double in (0, 1].
    [[nodiscard]] inline double next_uniform_open_left() noexcept {
        constexpr double kInv2Pow53 = 1.0 / 9007199254740992.0;  // 2^-53
        const std::uint64_t bits = next_u64() >> 11U;
        return (static_cast<double>(bits) + 0.5) * kInv2Pow53;
    }

    /// Generates two independent N(0, 1) variates via Box-Muller transform.
    inline void next_normal_pair(double& z0, double& z1) noexcept {
        const double u1 = next_uniform_open_left();
        const double u2 = next_uniform_open_left();
        const double r = std::sqrt(-2.0 * std::log(u1));
        const double theta = math::kTwoPi * u2;
        z0 = r * std::cos(theta);
        z1 = r * std::sin(theta);
    }

    /// Generates an N(0, 1) variate via 128-layer Marsaglia-Tsang Ziggurat (fast path ~98.5%).
    [[nodiscard]] inline double next_normal() noexcept {
        const auto& tbl = ziggurat_tables();
        for (;;) {
            const std::uint64_t r = next_u64();
            const std::size_t iz = static_cast<std::size_t>(r & 127ULL);
            const std::uint32_t mag = static_cast<std::uint32_t>((r >> 7U) & 0x7FFFFFFFULL);
            const double sign = ((r >> 38U) & 1ULL) ? -1.0 : 1.0;

            if (mag < tbl.kn[iz]) {
                return sign * static_cast<double>(mag) * tbl.wn[iz];
            }

            if (iz == 0) {
                for (;;) {
                    const double x = -std::log(next_uniform_open_left()) / kZigguratR;
                    const double y = -std::log(next_uniform_open_left());
                    if (y + y >= x * x) {
                        return sign * (kZigguratR + x);
                    }
                }
            }

            const double x = static_cast<double>(mag) * tbl.wn[iz];
            if (tbl.fn[iz] + next_uniform_open_left() * (tbl.fn[iz - 1] - tbl.fn[iz]) <
                std::exp(-0.5 * x * x)) {
                return sign * x;
            }
        }
    }

private:
    static constexpr double kZigguratR = 3.442619855899;

    struct ZigguratTables {
        std::array<std::uint32_t, 128> kn{};
        std::array<double, 128> wn{};
        std::array<double, 128> fn{};

        ZigguratTables() noexcept {
            constexpr double kScale = 2147483648.0;  // 2^31
            std::array<double, 128> x{};
            x[127] = kZigguratR;
            fn[127] = std::exp(-0.5 * kZigguratR * kZigguratR);

            const double tail_area =
                std::sqrt(0.5 * 3.14159265358979323846) * std::erfc(kZigguratR * math::kInvSqrt2);
            const double v = kZigguratR * fn[127] + tail_area;

            for (int i = 126; i >= 1; --i) {
                fn[static_cast<std::size_t>(i)] =
                    fn[static_cast<std::size_t>(i + 1)] + v / x[static_cast<std::size_t>(i + 1)];
                x[static_cast<std::size_t>(i)] =
                    std::sqrt(-2.0 * std::log(fn[static_cast<std::size_t>(i)]));
            }
            x[0] = 0.0;
            fn[0] = 1.0;

            const double x_base = v / fn[127];
            wn[0] = x_base / kScale;
            kn[0] = static_cast<std::uint32_t>(std::floor((kZigguratR / x_base) * kScale));

            for (std::size_t i = 1; i < 128; ++i) {
                wn[i] = x[i] / kScale;
                kn[i] = static_cast<std::uint32_t>(std::floor((x[i - 1] / x[i]) * kScale));
            }
        }
    };

    static const ZigguratTables& ziggurat_tables() noexcept {
        static const ZigguratTables tables;
        return tables;
    }

    static constexpr std::uint64_t rotl(std::uint64_t x, int k) noexcept {
        return (x << k) | (x >> (64 - k));
    }

    std::array<std::uint64_t, 4> state_{};
};

}  // namespace optprice
