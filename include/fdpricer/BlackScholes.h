#pragma once
// BlackScholes.h : closed form prices and Greeks for EUROPEAN options, used to
// validate the PDE solver.
//
// With a time dependent rate the Black-Scholes formula still holds if the
// constant r*tau is replaced by the integral of r over [T0, T], i.e. by the
// AVERAGE rate r_bar = 1/(T - T0) int r(s) ds (spec, "Validation").
// Careful with Theta: d/dt int_t^T r(s) ds = -r(t), so Theta uses the
// instantaneous rate r(T0), not r_bar.

#include "fdpricer/Model.h"
#include "fdpricer/Option.h"

namespace fdp {

struct Greeks {
    double price = 0, delta = 0, gamma = 0, theta = 0, rho = 0, vega = 0;
};

double normalCdf(double x);
double normalPdf(double x);

// Throws std::invalid_argument for an American option (no closed form).
Greeks blackScholes(const BlackScholesModel& model, const VanillaOption& option);

// Same, at an arbitrary spot (for curves P(S) and Delta(S)).
Greeks blackScholesAtSpot(const BlackScholesModel& model, const VanillaOption& option, double spot);

} // namespace fdp
