#include "fdpricer/Pricer.h"

namespace fdp {

double Pricer::priceOnly(const BlackScholesModel& model, const VanillaOption& option, const GridSpec& grid) const {
    const FDSolution sol = solver_.solve(model, option, grid);
    return sol.values[static_cast<std::size_t>(sol.spotIndex)];
}

PricingResult Pricer::price(const BlackScholesModel& model, const VanillaOption& option, const GridSpec& grid) const {
    const FDSolution sol = solver_.solve(model, option, grid);
    const std::vector<double>& V = sol.values;
    const std::size_t i = static_cast<std::size_t>(sol.spotIndex);
    const double h = sol.dS;

    PricingResult res;
    res.price = V[i];
    res.delta = (V[i + 1] - V[i - 1]) / (2.0 * h);
    res.gamma = (V[i + 1] - 2.0 * V[i] + V[i - 1]) / (h * h);

    if (!sol.valuesNext2.empty())
        res.theta = (-3.0 * V[i] + 4.0 * sol.valuesNext[i] - sol.valuesNext2[i]) / (2.0 * sol.dt);
    else if (!sol.valuesNext.empty())
        res.theta = (sol.valuesNext[i] - V[i]) / sol.dt;   // N = 2: first order
    // N = 1: theta left at 0 (not enough time levels)

    const double eps = bumps_.rateShift;
    res.rho = (priceOnly(model.withRateShift(eps), option, grid) -
               priceOnly(model.withRateShift(-eps), option, grid)) / (2.0 * eps);

    const double dv = bumps_.volShift;
    const double sigma = model.volatility();
    const double volDown = sigma - dv > 0.0 ? sigma - dv : sigma;   // stay positive
    res.vega = (priceOnly(model.withVolatility(sigma + dv), option, grid) -
                priceOnly(model.withVolatility(volDown), option, grid)) / (sigma + dv - volDown);

    // Curves on the whole grid. Delta: central inside, one sided at the two ends.
    res.spots = sol.spots;
    res.values = V;
    const std::size_t M = V.size();
    res.deltas.resize(M);
    res.deltas[0] = (V[1] - V[0]) / h;
    res.deltas[M - 1] = (V[M - 1] - V[M - 2]) / h;
    for (std::size_t k = 1; k + 1 < M; ++k) res.deltas[k] = (V[k + 1] - V[k - 1]) / (2.0 * h);

    res.boundaryTimes = sol.boundaryTimes;
    res.boundarySpots = sol.boundarySpots;
    res.effectiveSMax = sol.spots.back();
    res.linearSolverIterations = sol.linearSolverIterations;
    return res;
}

} // namespace fdp
