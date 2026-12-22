#include "fdpricer/BlackScholes.h"

#include <cmath>
#include <stdexcept>

namespace fdp {

namespace { constexpr double kPi = 3.14159265358979323846; }

double normalCdf(double x) { return 0.5 * std::erfc(-x / std::sqrt(2.0)); }
double normalPdf(double x) { return std::exp(-0.5 * x * x) / std::sqrt(2.0 * kPi); }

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
    g.gamma = normalPdf(d1) / (S * sq);
    g.vega = S * normalPdf(d1) * std::sqrt(T);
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
