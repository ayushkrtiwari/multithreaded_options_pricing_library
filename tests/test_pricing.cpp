#include "optprice/optprice.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <vector>

namespace optprice::testing {

namespace {

OptionContract make_atm_call() {
    OptionContract c;
    c.spot = 100.0;
    c.strike = 100.0;
    c.rate = 0.05;
    c.dividend_yield = 0.0;
    c.volatility = 0.20;
    c.maturity = 1.0;
    c.type = OptionType::Call;
    c.style = ExerciseStyle::European;
    return c;
}

}  // namespace

TEST(BlackScholesTest, MatchesTextbookClosedFormCallAndPut) {
    OptionContract call = make_atm_call();
    OptionContract put = call;
    put.type = OptionType::Put;

    EXPECT_NEAR(BlackScholesPricer::price_european(call), 10.4505836, 1e-5);
    EXPECT_NEAR(BlackScholesPricer::price_european(put), 5.5735260, 1e-5);
}

TEST(BlackScholesTest, SatisfiesPutCallParityAcrossGrid) {
    const double spots[] = {80.0, 100.0, 125.0};
    const double strikes[] = {90.0, 100.0, 115.0};
    const double divs[] = {0.0, 0.03};
    const double mats[] = {0.25, 1.0, 2.5};

    for (double s : spots) {
        for (double k : strikes) {
            for (double q : divs) {
                for (double t : mats) {
                    OptionContract call{s, k, 0.04, q, 0.25, t, OptionType::Call, ExerciseStyle::European};
                    OptionContract put{s, k, 0.04, q, 0.25, t, OptionType::Put, ExerciseStyle::European};

                    const double c_px = BlackScholesPricer::price_european(call);
                    const double p_px = BlackScholesPricer::price_european(put);
                    const double rhs = s * std::exp(-q * t) - k * std::exp(-0.04 * t);
                    EXPECT_NEAR(c_px - p_px, rhs, 1e-10);
                }
            }
        }
    }
}

TEST(BlackScholesTest, HandlesZeroMaturityAndZeroVolatilityEdgeCases) {
    OptionContract at_expiry = make_atm_call();
    at_expiry.spot = 112.0;
    at_expiry.maturity = 0.0;
    EXPECT_DOUBLE_EQ(BlackScholesPricer::price_european(at_expiry), 12.0);

    at_expiry.type = OptionType::Put;
    EXPECT_DOUBLE_EQ(BlackScholesPricer::price_european(at_expiry), 0.0);

    OptionContract zero_vol = make_atm_call();
    zero_vol.volatility = 0.0;
    const double expected_det = 100.0 - 100.0 * std::exp(-0.05);
    EXPECT_NEAR(BlackScholesPricer::price_european(zero_vol), expected_det, 1e-12);
}

TEST(BlackScholesTest, AnalyticalGreeksMatchCentralFiniteDifferences) {
    for (OptionType type : {OptionType::Call, OptionType::Put}) {
        OptionContract c{105.0, 100.0, 0.045, 0.015, 0.28, 0.75, type, ExerciseStyle::European};
        const Greeks g = BlackScholesPricer::greeks(c);

        const double v0 = BlackScholesPricer::price_european(c);

        // Delta & Gamma
        const double ds = 1e-4;
        OptionContract c_up = c;
        OptionContract c_dn = c;
        c_up.spot += ds;
        c_dn.spot -= ds;
        const double v_up = BlackScholesPricer::price_european(c_up);
        const double v_dn = BlackScholesPricer::price_european(c_dn);
        EXPECT_NEAR(g.delta, (v_up - v_dn) / (2.0 * ds), 1e-6);
        EXPECT_NEAR(g.gamma, (v_up - 2.0 * v0 + v_dn) / (ds * ds), 1e-4);

        // Vega
        const double dv = 1e-5;
        c_up = c;
        c_dn = c;
        c_up.volatility += dv;
        c_dn.volatility -= dv;
        EXPECT_NEAR(g.vega,
                    (BlackScholesPricer::price_european(c_up) -
                     BlackScholesPricer::price_european(c_dn)) /
                        (2.0 * dv),
                    1e-5);

        // Theta (-dV/dT)
        const double dt = 1e-5;
        c_up = c;
        c_dn = c;
        c_up.maturity += dt;
        c_dn.maturity -= dt;
        EXPECT_NEAR(g.theta,
                    -(BlackScholesPricer::price_european(c_up) -
                      BlackScholesPricer::price_european(c_dn)) /
                        (2.0 * dt),
                    1e-5);

        // Rho
        const double dr = 1e-5;
        c_up = c;
        c_dn = c;
        c_up.rate += dr;
        c_dn.rate -= dr;
        EXPECT_NEAR(g.rho,
                    (BlackScholesPricer::price_european(c_up) -
                     BlackScholesPricer::price_european(c_dn)) /
                        (2.0 * dr),
                    1e-5);
    }
}

TEST(ImpliedVolTest, RecoversVolatilityAcrossItmAtmOtmAndDividends) {
    const double vols[] = {0.05, 0.20, 0.45, 0.90};
    const double strikes[] = {75.0, 100.0, 130.0};

    for (OptionType type : {OptionType::Call, OptionType::Put}) {
        for (double k : strikes) {
            for (double true_vol : vols) {
                OptionContract c{100.0, k, 0.03, 0.02, true_vol, 1.25, type, ExerciseStyle::European};
                const double px = BlackScholesPricer::price_european(c);
                const auto solved = try_implied_volatility(c, px, 1e-9);
                ASSERT_TRUE(solved.has_value());
                EXPECT_NEAR(*solved, true_vol, 1e-6);
            }
        }
    }
}

TEST(ImpliedVolTest, RejectsArbitrageViolatingPrices) {
    OptionContract c = make_atm_call();
    EXPECT_FALSE(try_implied_volatility(c, -1.0).has_value());
    EXPECT_FALSE(try_implied_volatility(c, 150.0).has_value());
    EXPECT_THROW((void)implied_volatility(c, 150.0), std::domain_error);
}

TEST(BinomialTreeTest, ConvergesToBlackScholesForEuropeanOptions) {
    BinomialTreePricer tree(800);
    for (OptionType type : {OptionType::Call, OptionType::Put}) {
        OptionContract c{100.0, 105.0, 0.05, 0.01, 0.25, 1.0, type, ExerciseStyle::European};
        const double bs_px = BlackScholesPricer::price_european(c);
        const double tree_px = tree.price(c);
        EXPECT_NEAR(tree_px, bs_px, 0.02);
    }
}

TEST(BinomialTreeTest, SatisfiesPutCallParityForEuropeanOptions) {
    BinomialTreePricer tree(400);
    OptionContract call{110.0, 100.0, 0.05, 0.02, 0.30, 1.5, OptionType::Call, ExerciseStyle::European};
    OptionContract put = call;
    put.type = OptionType::Put;

    const double c_px = tree.price(call);
    const double p_px = tree.price(put);
    const double rhs = call.spot * std::exp(-call.dividend_yield * call.maturity) -
                       call.strike * std::exp(-call.rate * call.maturity);
    EXPECT_NEAR(c_px - p_px, rhs, 1e-9);
}

TEST(BinomialTreeTest, EnforcesAmericanExercisePremiumAndBounds) {
    BinomialTreePricer tree(400);

    // Non-dividend American call equals European call.
    OptionContract eu_call{100.0, 95.0, 0.06, 0.0, 0.25, 1.0, OptionType::Call, ExerciseStyle::European};
    OptionContract am_call = eu_call;
    am_call.style = ExerciseStyle::American;
    EXPECT_NEAR(tree.price(am_call), tree.price(eu_call), 1e-9);

    // Deep ITM American put has strictly positive early exercise premium.
    OptionContract eu_put{70.0, 100.0, 0.08, 0.0, 0.20, 1.0, OptionType::Put, ExerciseStyle::European};
    OptionContract am_put = eu_put;
    am_put.style = ExerciseStyle::American;
    const double eu_px = tree.price(eu_put);
    const double am_px = tree.price(am_put);
    EXPECT_GE(am_px, 100.0 - 70.0 - 1e-9);
    EXPECT_GT(am_px, eu_px + 0.5);
}

TEST(ThreadPoolTest, ExecutesTasksConcurrentlyAndReturnsCorrectResults) {
    ThreadPool pool(4);
    EXPECT_EQ(pool.thread_count(), 4u);

    std::vector<std::future<int>> futs;
    for (int i = 1; i <= 100; ++i) {
        futs.push_back(pool.submit([i]() { return i * i; }));
    }

    int sum = 0;
    for (auto& f : futs) {
        sum += f.get();
    }
    EXPECT_EQ(sum, 100 * 101 * 201 / 6);
}

TEST(MonteCarloTest, ConvergesToBlackScholesClosedFormSingleAndMultiThreaded) {
    OptionContract call{100.0, 102.0, 0.04, 0.01, 0.25, 1.0, OptionType::Call, ExerciseStyle::European};
    OptionContract put = call;
    put.type = OptionType::Put;

    const double bs_call = BlackScholesPricer::price_european(call);
    const double bs_put = BlackScholesPricer::price_european(put);

    MonteCarloPricer mc_single(400'000, 1, 42ULL, true);
    MonteCarloPricer mc_parallel(400'000, 4, 42ULL, true);

    const PricingResult r_single_c = mc_single.price_with_stats(call);
    const PricingResult r_par_c = mc_parallel.price_with_stats(call);
    const PricingResult r_par_p = mc_parallel.price_with_stats(put);

    EXPECT_NEAR(r_single_c.price, bs_call, 4.0 * r_single_c.std_error);
    EXPECT_NEAR(r_par_c.price, bs_call, 4.0 * r_par_c.std_error);
    EXPECT_NEAR(r_par_p.price, bs_put, 4.0 * r_par_p.std_error);

    // Put-call parity check on parallel Monte Carlo
    const double parity_rhs = call.spot * std::exp(-call.dividend_yield * call.maturity) -
                              call.strike * std::exp(-call.rate * call.maturity);
    const double combined_se = std::sqrt(r_par_c.std_error * r_par_c.std_error +
                                         r_par_p.std_error * r_par_p.std_error);
    EXPECT_NEAR(r_par_c.price - r_par_p.price, parity_rhs, 4.0 * combined_se);
}

TEST(MonteCarloTest, AntitheticVariatesReducesStandardError) {
    OptionContract call = make_atm_call();
    MonteCarloPricer plain(200'000, 4, 999ULL, false);
    MonteCarloPricer anti(200'000, 4, 999ULL, true);

    const PricingResult r_plain = plain.price_with_stats(call);
    const PricingResult r_anti = anti.price_with_stats(call);

    EXPECT_LT(r_anti.std_error, r_plain.std_error);
}

TEST(MonteCarloTest, HandlesOddPathCountsAndExternalThreadPool) {
    auto pool = std::make_shared<ThreadPool>(3);
    MonteCarloPricer mc(pool, 100'003, 777ULL, true);
    OptionContract call = make_atm_call();
    const PricingResult res = mc.price_with_stats(call);
    EXPECT_NEAR(res.price, BlackScholesPricer::price_european(call), 4.0 * res.std_error);
}

TEST(PricerFactoryTest, CreatesAllSupportedModels) {
    PricerConfig cfg;
    cfg.binomial_steps = 400;
    cfg.mc_paths = 250'000;
    cfg.num_threads = 4;

    OptionContract c = make_atm_call();
    const double bs_ref = BlackScholesPricer::price_european(c);

    auto p_bs = PricerFactory::create(PricingModelType::BlackScholes, cfg);
    auto p_crr = PricerFactory::create(PricingModelType::BinomialCRR, cfg);
    auto p_mc1 = PricerFactory::create(PricingModelType::MonteCarlo, cfg);
    auto p_mcp = PricerFactory::create(PricingModelType::MonteCarloParallel, cfg);

    EXPECT_EQ(p_bs->name(), "BlackScholes");
    EXPECT_EQ(p_crr->name(), "BinomialCRR");
    EXPECT_EQ(p_mc1->name(), "MonteCarlo");
    EXPECT_EQ(p_mcp->name(), "MonteCarloParallel");

    EXPECT_NEAR(p_bs->price(c), bs_ref, 1e-12);
    EXPECT_NEAR(p_crr->price(c), bs_ref, 0.02);
    EXPECT_NEAR(p_mc1->price(c), bs_ref, 0.15);
    EXPECT_NEAR(p_mcp->price(c), bs_ref, 0.15);
}

}  // namespace optprice::testing
