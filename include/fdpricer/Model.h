#pragma once
// Model.h : the Black-Scholes model dS = r(t) S dt + sigma S dW (no dividends).
//
// Design choice (finmath split "model / product / solver"): the MODEL holds
// market data only (spot, volatility, rate curve). It knows nothing about the
// option or the grid. Bumped models for the Greeks (sigma + h, r + eps) are
// built with "clone with modified data" methods, like finmath's
// getCloneWithModifiedData: the original model is never mutated.

#include "fdpricer/RateCurve.h"

#include <memory>

namespace fdp {

class BlackScholesModel {
public:
    BlackScholesModel(double spot, double volatility, std::shared_ptr<const RateCurve> curve);

    double spot() const { return spot_; }
    double volatility() const { return volatility_; }
    const RateCurve& curve() const { return *curve_; }
    std::shared_ptr<const RateCurve> curvePtr() const { return curve_; }

    BlackScholesModel withVolatility(double sigma) const { return {spot_, sigma, curve_}; }
    BlackScholesModel withRateShift(double eps) const { return {spot_, volatility_, curve_->parallelShift(eps)}; }

private:
    double spot_;
    double volatility_;
    std::shared_ptr<const RateCurve> curve_;  // shared: bumped models reuse the same curve object
};

} // namespace fdp
