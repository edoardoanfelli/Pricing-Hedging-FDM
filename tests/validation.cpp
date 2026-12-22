// validation.cpp : the "Validation" section of the spec, as a console program.
//
//   1. European call/put vs Black-Scholes with the average rate (price + Greeks)
//   2. Convergence study when the mesh is refined (with / without Rannacher)
//   3. American call == European call when r(t) >= 0;  American put == European put when r(t) <= 0
//   4. American put: PSOR vs Brennan-Schwartz, and vs a binomial tree (independent method)
//   5. CSV files with P(S), Delta(S) and the exercise boundary, for slides / Excel
//
// Usage: fdp_validation [output_folder]     (default: current folder)
// Exit code 0 if every check passes.

#include "fdpricer/BlackScholes.h"
#include "fdpricer/Date.h"
#include "fdpricer/Pricer.h"

#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

using namespace fdp;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what) {
    std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << what << "\n";
    if (!ok) ++g_failures;
}

void title(const std::string& s) { std::cout << "\n=== " << s << " ===\n"; }

// Reference American put by a Cox-Ross-Rubinstein tree (constant rate only),
// averaging n and n+1 steps to damp the odd/even oscillation.
double crrAmerican(const VanillaOption& opt, double S0, double r, double sigma, int n) {
    auto tree = [&](int steps) {
        const double dt = opt.maturity() / steps, u = std::exp(sigma * std::sqrt(dt)), d = 1.0 / u;
        const double p = (std::exp(r * dt) - d) / (u - d), disc = std::exp(-r * dt);
        std::vector<double> v(static_cast<std::size_t>(steps) + 1);
        for (int j = 0; j <= steps; ++j) v[j] = opt.payoff()(S0 * std::pow(u, j) * std::pow(d, steps - j));
        for (int i = steps - 1; i >= 0; --i)
            for (int j = 0; j <= i; ++j) {
                const double cont = disc * (p * v[j + 1] + (1 - p) * v[j]);
                v[j] = std::max(cont, opt.payoff()(S0 * std::pow(u, j) * std::pow(d, i - j)));
            }
        return v[0];
    };
    return 0.5 * (tree(n) + tree(n + 1));
}

void writeCsv(const std::string& file, const std::vector<std::string>& header,
              const std::vector<const std::vector<double>*>& cols) {
    std::ofstream out(file);
    for (std::size_t c = 0; c < header.size(); ++c) out << header[c] << (c + 1 < header.size() ? "," : "\n");
    for (std::size_t r = 0; r < cols[0]->size(); ++r)
        for (std::size_t c = 0; c < cols.size(); ++c) out << (*cols[c])[r] << (c + 1 < cols.size() ? "," : "\n");
    std::cout << "  wrote " << file << "\n";
}

} // namespace

int main(int argc, char* argv[]) {
    const std::string outDir = argc > 1 ? std::string(argv[1]) + "/" : "";
    std::cout << std::fixed << std::setprecision(6);

    // ---- Market data used throughout (marked as an example, change freely) ----
    const Date T0(2026, 12, 7), maturity(2027, 12, 7);      // 365 days -> T = 1.0
    const double T = yearFractionACT365(T0, maturity);
    const double K = 100.0, S0 = 100.0, sigma = 0.20;
    // Piecewise linear r(t): 2% today, 3% in six months, 3.5% at maturity.
    const auto curve = std::make_shared<PiecewiseLinearRateCurve>(
        std::vector<double>{0.0, yearFractionACT365(T0, Date(2027, 6, 7)), T},
        std::vector<double>{0.02, 0.03, 0.035});
    const BlackScholesModel model(S0, sigma, curve);
    std::cout << "T0 = " << T0.toString() << ", T = " << maturity.toString() << " (" << T << " y ACT/365)"
              << ", average rate = " << curve->averageRate(0, T) << "\n";

    GridSpec grid;
    grid.timeSteps = 400;
    grid.spacePoints = 601;
    grid.sMax = 3.0 * K;
    const Pricer pricer;

    // ---------------------------------------------------------------- 1
    title("1. European options vs Black-Scholes (average rate)");
    for (OptionType type : {OptionType::Call, OptionType::Put}) {
        const VanillaOption opt(type, ExerciseType::European, K, T);
        const PricingResult fd = pricer.price(model, opt, grid);
        const Greeks bs = blackScholes(model, opt);
        std::cout << toString(type) << "        FD            BS            |error|\n";
        auto row = [](const char* n, double a, double b) {
            std::cout << "  " << std::left << std::setw(7) << n << std::right << std::setw(13) << a
                      << std::setw(14) << b << std::setw(14) << std::fabs(a - b) << "\n";
        };
        row("price", fd.price, bs.price);
        row("delta", fd.delta, bs.delta);
        row("gamma", fd.gamma, bs.gamma);
        row("theta", fd.theta, bs.theta);
        row("rho", fd.rho, bs.rho);
        row("vega", fd.vega, bs.vega);
        check(std::fabs(fd.price - bs.price) < 1e-3, "price within 1e-3");
        check(std::fabs(fd.delta - bs.delta) < 1e-4, "delta within 1e-4");
        check(std::fabs(fd.gamma - bs.gamma) < 1e-4, "gamma within 1e-4");
        check(std::fabs(fd.theta - bs.theta) < 1e-2, "theta within 1e-2");
        check(std::fabs(fd.rho - bs.rho) < 1e-2, "rho within 1e-2");
        check(std::fabs(fd.vega - bs.vega) < 1e-2, "vega within 1e-2");
    }

    // ---------------------------------------------------------------- 2
    title("2. Convergence (European call, N and M doubled together, Smax = 3K)");
    {
        const VanillaOption call(OptionType::Call, ExerciseType::European, K, T);
        const Greeks bs = blackScholes(model, call);
        std::cout << "  Rannacher = 2 steps\n     M     N    price error   ratio    gamma error   ratio\n";
        double prevP = 0, prevG = 0;
        std::vector<double> ratios;
        for (int k = 0, m = 60; k < 5; ++k, m *= 2) {
            GridSpec g{m, m + 1, 3.0 * K};
            const PricingResult r = Pricer().price(model, call, g);
            const double eP = std::fabs(r.price - bs.price), eG = std::fabs(r.gamma - bs.gamma);
            std::cout << std::setw(6) << g.spacePoints << std::setw(6) << g.timeSteps << std::scientific
                      << std::setprecision(3) << std::setw(14) << eP << std::fixed << std::setprecision(2)
                      << std::setw(8) << (k ? prevP / eP : 0.0) << std::scientific << std::setprecision(3)
                      << std::setw(14) << eG << std::fixed << std::setprecision(2) << std::setw(8)
                      << (k ? prevG / eG : 0.0) << "\n" << std::setprecision(6);
            if (k) ratios.push_back(prevP / eP);
            prevP = eP;
            prevG = eG;
        }
        check(ratios.back() > 3.0 && ratios.back() < 5.0, "price error divided by ~4 when the mesh is halved (order 2)");

        // Effect of Rannacher smoothing on Gamma near the strike (coarse time step, fine space step).
        GridSpec g{25, 801, 4.0 * K};
        SolverSettings pure;
        pure.rannacherSteps = 0;
        const PricingResult cn = Pricer(pure).price(model, call, g);
        const PricingResult ra = Pricer().price(model, call, g);
        std::cout << "  N = 25, M = 801: gamma error, pure CN = " << std::fabs(cn.gamma - bs.gamma)
                  << ", with Rannacher = " << std::fabs(ra.gamma - bs.gamma) << "\n";
        check(std::fabs(ra.gamma - bs.gamma) < std::fabs(cn.gamma - bs.gamma),
              "Rannacher reduces the gamma error near the strike");
        // Save the Gamma(S) curves to show the oscillations on a slide.
        std::vector<double> gCn(cn.spots.size(), 0.0), gRa(ra.spots.size(), 0.0), gBs(ra.spots.size(), 0.0);
        const double h = cn.spots[1] - cn.spots[0];
        for (std::size_t i = 1; i + 1 < cn.spots.size(); ++i) {
            gCn[i] = (cn.values[i + 1] - 2 * cn.values[i] + cn.values[i - 1]) / (h * h);
            gRa[i] = (ra.values[i + 1] - 2 * ra.values[i] + ra.values[i - 1]) / (h * h);
            gBs[i] = blackScholesAtSpot(model, call, cn.spots[i]).gamma;
        }
        writeCsv(outDir + "gamma_rannacher.csv", {"S", "gamma_pureCN", "gamma_rannacher", "gamma_BS"},
                 {&cn.spots, &gCn, &gRa, &gBs});
    }

    // ---------------------------------------------------------------- 3
    title("3. American vs European equivalence");
    {
        check(curve->minRate(0, T) >= 0.0, "test curve has r(t) >= 0 on [T0, T]");
        const VanillaOption amCall(OptionType::Call, ExerciseType::American, K, T);
        for (AmericanMethod m : {AmericanMethod::BrennanSchwartz, AmericanMethod::PSOR}) {
            SolverSettings s;
            s.americanMethod = m;
            const double am = Pricer(s).priceOnly(model, amCall, grid);
            const double eu = Pricer(s).priceOnly(model, amCall.withExercise(ExerciseType::European), grid);
            std::cout << "  call, " << (m == AmericanMethod::PSOR ? "PSOR            " : "Brennan-Schwartz")
                      << ": American " << am << "  European " << eu << "  diff " << std::scientific
                      << am - eu << std::fixed << "\n";
            check(std::fabs(am - eu) < 1e-7, "American call = European call when r >= 0");
        }
        // Negative rates: the put is never exercised early.
        const auto negCurve = std::make_shared<PiecewiseLinearRateCurve>(
            std::vector<double>{0.0, 0.5, T}, std::vector<double>{-0.005, -0.01, -0.002});
        const BlackScholesModel negModel(S0, sigma, negCurve);
        const VanillaOption amPut(OptionType::Put, ExerciseType::American, K, T);
        const double am = pricer.priceOnly(negModel, amPut, grid);
        const double eu = pricer.priceOnly(negModel, amPut.withExercise(ExerciseType::European), grid);
        std::cout << "  put with r(t) <= 0: American " << am << "  European " << eu << "  diff " << std::scientific
                  << am - eu << std::fixed << "\n";
        check(std::fabs(am - eu) < 1e-7, "American put = European put when r <= 0");
        const double amPos = pricer.priceOnly(model, amPut, grid);
        const double euPos = pricer.priceOnly(model, amPut.withExercise(ExerciseType::European), grid);
        std::cout << "  put with r(t) >= 0: American " << amPos << "  European " << euPos
                  << "  early exercise premium " << amPos - euPos << "\n";
        check(amPos > euPos + 1e-3, "American put > European put when r > 0");
    }

    // ---------------------------------------------------------------- 4
    title("4. American put: PSOR vs Brennan-Schwartz vs binomial tree (constant r = 5%)");
    {
        const BlackScholesModel flat(S0, sigma, makeConstantRateCurve(0.05));
        const VanillaOption amPut(OptionType::Put, ExerciseType::American, K, T);
        SolverSettings psor;
        psor.americanMethod = AmericanMethod::PSOR;
        const PricingResult rp = Pricer(psor).price(flat, amPut, grid);
        const PricingResult rb = Pricer().price(flat, amPut, grid);
        const double tree = crrAmerican(amPut, S0, 0.05, sigma, 4000);
        std::cout << "  PSOR             " << rp.price << "  (" << rp.linearSolverIterations << " iterations in total)\n"
                  << "  Brennan-Schwartz " << rb.price << "\n"
                  << "  CRR tree 4000    " << tree << "\n";
        check(std::fabs(rp.price - rb.price) < 1e-6, "PSOR and Brennan-Schwartz agree");
        check(std::fabs(rb.price - tree) < 2e-3, "FD and binomial tree agree within 2e-3");

        std::cout << "  convergence of the American put (no closed form: successive differences)\n";
        double prev = 0, prevDiff = 0;
        for (int k = 0, m = 60; k < 5; ++k, m *= 2) {
            const double p = Pricer().priceOnly(flat, amPut, GridSpec{m, m + 1, 3.0 * K});
            const double diff = p - prev;
            std::cout << "    M = " << std::setw(4) << m + 1 << "  price " << p;
            if (k > 0) std::cout << "  change " << std::scientific << std::setprecision(2) << diff << std::fixed;
            if (k > 1) std::cout << "  ratio " << std::setprecision(2) << prevDiff / diff;
            std::cout << std::setprecision(6) << "\n";
            prevDiff = diff;
            prev = p;
        }

        // ------------------------------------------------------------ 5
        title("5. CSV outputs");
        writeCsv(outDir + "american_put_curves.csv", {"S", "price", "delta"}, {&rb.spots, &rb.values, &rb.deltas});
        writeCsv(outDir + "american_put_boundary.csv", {"t_years", "S_star"}, {&rb.boundaryTimes, &rb.boundarySpots});
    }

    std::cout << "\n" << (g_failures == 0 ? "ALL CHECKS PASSED" : std::to_string(g_failures) + " CHECK(S) FAILED") << "\n";
    return g_failures == 0 ? 0 : 1;
}
