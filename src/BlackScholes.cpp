#include "fdpricer/BlackScholes.h"

#include <cmath>
#include <stdexcept>

namespace fdp {

namespace { constexpr double kPi = 3.14159265358979323846; }

// Standard normal distribution function N(x), written with the complementary error
// function of <cmath>: N(x) = 1/2 erfc(-x / sqrt(2)). Density: n(x) = exp(-x^2/2) / sqrt(2 pi).
double normalCdf(double x) { return 0.5 * std::erfc(-x / std::sqrt(2.0)); }
double normalPdf(double x) { return std::exp(-0.5 * x * x) / std::sqrt(2.0 * kPi); }

// Black-Scholes with a time dependent rate, R = int_0^T r(s) ds, D = exp(-R):
//   d1 = [ln(S/K) + R + 1/2 sigma^2 T] / (sigma sqrt(T)),   d2 = d1 - sigma sqrt(T)
//   call = S N(d1) - K D N(d2),     put = K D N(-d2) - S N(-d1)
// Only R enters the price, which is why a constant rate equal to the average rate
// r_bar = R / T gives exactly the same price (the validation required by the spec).
Greeks blackScholesAtSpot(const BlackScholesModel& model, const VanillaOption& option, double S) {
    if (option.isAmerican()) throw std::invalid_argument("Black-Scholes formula: European options only");
    const double K = option.strike(), T = option.maturity(), sigma = model.volatility();
    const double R = model.curve().integral(0.0, T);   // int_0^T r = r_bar * T
    const double D = std::exp(-R);
    const double r0 = model.curve().rate(0.0);         // instantaneous rate at T0
    const double sq = sigma * std::sqrt(T);
    const double d1 = (std::log(S / K) + R + 0.5 * sigma * sigma * T) / sq;
    const double d2 = d1 - sq;

    Greeks g;
    // Gamma and vega are the same for a call and a put (put-call parity).
    g.gamma = normalPdf(d1) / (S * sq);
    g.vega = S * normalPdf(d1) * std::sqrt(T);
    // Theta = dP/dt in calendar time. First term: loss of time value, common to both.
    // Second term (below): discounting of the strike, at the instantaneous rate r(T0).
    const double thetaCommon = -S * normalPdf(d1) * sigma / (2.0 * std::sqrt(T));
    if (option.isCall()) {
        g.price = S * normalCdf(d1) - K * D * normalCdf(d2);
        g.delta = normalCdf(d1);
        g.theta = thetaCommon - r0 * K * D * normalCdf(d2);
        g.rho = K * T * D * normalCdf(d2);
    } else {
        g.price = K * D * normalCdf(-d2) - S * normalCdf(-d1);
        g.delta = normalCdf(d1) - 1.0;
        g.theta = thetaCommon + r0 * K * D * normalCdf(-d2);
        g.rho = -K * T * D * normalCdf(-d2);
    }
    return g;
}

Greeks blackScholes(const BlackScholesModel& model, const VanillaOption& option) {
    return blackScholesAtSpot(model, option, model.spot());
}

} // namespace fdp
