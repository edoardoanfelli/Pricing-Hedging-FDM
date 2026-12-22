#include "fdpricer/Pricer.h"

namespace fdp {

// One PDE solve, value read at the node of S0.
double Pricer::priceOnly(const BlackScholesModel& model, const VanillaOption& option, const GridSpec& grid) const {
    const FDSolution sol = solver_.solve(model, option, grid);
    return sol.values[static_cast<std::size_t>(sol.spotIndex)];
}

// Five PDE solves in total: 1 for price, Delta, Gamma and Theta, 2 for rho, 2 for vega.
PricingResult Pricer::price(const BlackScholesModel& model, const VanillaOption& option, const GridSpec& grid) const {
    const FDSolution sol = solver_.solve(model, option, grid);
    const std::vector<double>& V = sol.values;
    const std::size_t i = static_cast<std::size_t>(sol.spotIndex);
    const double h = sol.dS;

    PricingResult res;
    // Central differences at S0, error of order dS^2:
    //   Delta = (V_{i+1} - V_{i-1}) / (2 dS),   Gamma = (V_{i+1} - 2 V_i + V_{i-1}) / dS^2
    res.price = V[i];
    res.delta = (V[i + 1] - V[i - 1]) / (2.0 * h);
    res.gamma = (V[i + 1] - 2.0 * V[i] + V[i - 1]) / (h * h);

    // Theta = dP/dt at T0. There is no time level before T0, hence a one sided formula:
    //   Theta = (-3 P(T0) + 4 P(T0 + dt) - P(T0 + 2 dt)) / (2 dt),   error of order dt^2
    if (!sol.valuesNext2.empty())
        res.theta = (-3.0 * V[i] + 4.0 * sol.valuesNext[i] - sol.valuesNext2[i]) / (2.0 * sol.dt);
    else if (!sol.valuesNext.empty())
        res.theta = (sol.valuesNext[i] - V[i]) / sol.dt;   // N = 2: first order
    // N = 1: theta left at 0 (not enough time levels)

    // rho = [P(r + eps) - P(r - eps)] / (2 eps), the whole curve being shifted by eps.
    const double eps = bumps_.rateShift;
    res.rho = (priceOnly(model.withRateShift(eps), option, grid) -
               priceOnly(model.withRateShift(-eps), option, grid)) / (2.0 * eps);

    // vega = [P(sigma + dv) - P(sigma - dv)] / (2 dv).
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
