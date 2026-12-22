#pragma once
// Pricer.h : top level entry point. Runs the solver and computes all outputs
// required by the spec at S = S0, t = T0.
//
//  price, Delta, Gamma : read on the grid at S0 (S0 is a node), central differences.
//  Theta  (per year)   : dP/dt in CALENDAR time, from the three time levels
//                        T0, T0 + dt, T0 + 2dt (second order one sided difference).
//  rho                 : central difference with the whole curve shifted by +/- eps
//                        (two extra PDE solves on the SAME grid).
//  vega                : central difference in sigma (two extra solves).
// Using the same grid for the bumped solves makes the discretisation error
// almost cancel in the difference, so the bumped Greeks are smooth.

#include "fdpricer/CrankNicolsonSolver.h"

#include <vector>

namespace fdp {

struct PricingResult {
    double price = 0, delta = 0, gamma = 0, theta = 0, rho = 0, vega = 0;
    std::vector<double> spots, values, deltas;           // curves P(S, T0), Delta(S, T0)
    std::vector<double> boundaryTimes, boundarySpots;    // exercise boundary (American)
    double effectiveSMax = 0;
    long linearSolverIterations = 0;
};

struct BumpSettings {
    double rateShift = 1e-4;   // 1 basis point
    double volShift = 1e-3;    // 0.1 volatility point
};

class Pricer {
public:
    explicit Pricer(SolverSettings solver = {}, BumpSettings bumps = {}) : solver_(solver), bumps_(bumps) {}

    PricingResult price(const BlackScholesModel& model, const VanillaOption& option, const GridSpec& grid) const;

    // Only the price at S0 (no Greeks): used by bumps and by the convergence study.
    double priceOnly(const BlackScholesModel& model, const VanillaOption& option, const GridSpec& grid) const;

private:
    CrankNicolsonSolver solver_;
    BumpSettings bumps_;
};

} // namespace fdp
