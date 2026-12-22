#pragma once
// RateCurve.h : the instantaneous risk-free rate r(t).
//
// Spec: r is piecewise linear in t, given by nodes (t_k, r(t_k)), k = 0..n,
// with T0 = t_0 < ... < t_n = T. Time t is measured in years (ACT/365) from
// the valuation date T0, so t_0 = 0.
//
// Design choice (finmath style): an ABSTRACT base class "RateCurve" exposes
// what the solver needs (r(t), its integral, discount factors) and concrete
// classes implement it. The solver never knows the curve is piecewise linear,
// so a different curve shape could be plugged in without touching the solver.
// Course link: abstract classes + virtual functions, std::shared_ptr.

#include <memory>
#include <vector>

namespace fdp {

class RateCurve {
public:
    virtual ~RateCurve() = default;

    // Instantaneous short rate at time t (years from T0).
    virtual double rate(double t) const = 0;

    // Exact integral of r(s) ds over [t1, t2].
    virtual double integral(double t1, double t2) const = 0;

    // Same curve shifted in parallel by eps: r(t) + eps. Used for rho.
    virtual std::shared_ptr<const RateCurve> parallelShift(double eps) const = 0;

    // Helpers built on the two virtual functions above (no need to override).
    double discountFactor(double t1, double t2) const;   // exp(-int_{t1}^{t2} r)
    double averageRate(double t1, double t2) const;      // used for Black-Scholes validation
    double minRate(double t1, double t2) const;          // to test r >= 0 or r <= 0 on [t1,t2]
    double maxRate(double t1, double t2) const;

protected:
    // Points where the curve can change slope (for min/max). Default: none.
    virtual std::vector<double> breakPoints() const { return {}; }
};

// r(t) linearly interpolated between nodes, flat outside the first and last node.
class PiecewiseLinearRateCurve : public RateCurve {
public:
    // times must be strictly increasing; one node means a constant rate.
    PiecewiseLinearRateCurve(std::vector<double> times, std::vector<double> rates);

    double rate(double t) const override;
    double integral(double t1, double t2) const override;
    std::shared_ptr<const RateCurve> parallelShift(double eps) const override;

    const std::vector<double>& times() const { return times_; }
    const std::vector<double>& rates() const { return rates_; }

protected:
    std::vector<double> breakPoints() const override { return times_; }

private:
    double integralFromZero(double t) const;  // int_{-inf..t} handled via flat extrapolation
    std::vector<double> times_;
    std::vector<double> rates_;
};

// Convenience: constant rate r (one node).
std::shared_ptr<const RateCurve> makeConstantRateCurve(double r);

} // namespace fdp
