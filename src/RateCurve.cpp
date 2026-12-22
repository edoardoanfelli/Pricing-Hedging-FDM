#include "fdpricer/RateCurve.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace fdp {

// D(t1,t2) = exp(-int_{t1}^{t2} r(s) ds): value at t1 of 1 paid at t2.
double RateCurve::discountFactor(double t1, double t2) const {
    return std::exp(-integral(t1, t2));
}

// r_bar = 1/(t2 - t1) int_{t1}^{t2} r(s) ds: the rate used in the Black-Scholes formula.
double RateCurve::averageRate(double t1, double t2) const {
    if (t2 <= t1) return rate(t1);
    return integral(t1, t2) / (t2 - t1);
}

// A piecewise linear function reaches its min/max either at an end point or
// at a node, so checking those points is exact.
double RateCurve::minRate(double t1, double t2) const {
    double m = std::min(rate(t1), rate(t2));
    for (double t : breakPoints())
        if (t > t1 && t < t2) m = std::min(m, rate(t));
    return m;
}

double RateCurve::maxRate(double t1, double t2) const {
    double m = std::max(rate(t1), rate(t2));
    for (double t : breakPoints())
        if (t > t1 && t < t2) m = std::max(m, rate(t));
    return m;
}

PiecewiseLinearRateCurve::PiecewiseLinearRateCurve(std::vector<double> times, std::vector<double> rates)
    : times_(std::move(times)), rates_(std::move(rates)) {
    if (times_.empty() || times_.size() != rates_.size())
        throw std::invalid_argument("RateCurve: need the same (non zero) number of dates and rates");
    // std::adjacent_find with a lambda: finds the first pair that is NOT strictly increasing.
    auto bad = std::adjacent_find(times_.begin(), times_.end(),
                                  [](double a, double b) { return !(a < b); });
    if (bad != times_.end())
        throw std::invalid_argument("RateCurve: dates must be strictly increasing");
}

// Linear interpolation between the nodes around t:
//   r(t) = (1 - w) r_{k-1} + w r_k,   w = (t - t_{k-1}) / (t_k - t_{k-1}).
double PiecewiseLinearRateCurve::rate(double t) const {
    if (t <= times_.front()) return rates_.front();
    if (t >= times_.back()) return rates_.back();
    // upper_bound: first node strictly after t (binary search, O(log n)).
    const auto it = std::upper_bound(times_.begin(), times_.end(), t);
    const std::size_t k = static_cast<std::size_t>(it - times_.begin());
    const double w = (t - times_[k - 1]) / (times_[k] - times_[k - 1]);
    return (1.0 - w) * rates_[k - 1] + w * rates_[k];
}

// Integral from times_.front() to t (negative if t < times_.front()).
// On each linear segment the trapezoidal rule is EXACT, so no quadrature error.
double PiecewiseLinearRateCurve::integralFromZero(double t) const {
    const double t0 = times_.front();
    if (t <= t0) return rates_.front() * (t - t0);
    double sum = 0.0;
    for (std::size_t k = 1; k < times_.size(); ++k) {
        const double a = times_[k - 1];
        if (t <= a) break;
        const double b = std::min(t, times_[k]);
        sum += 0.5 * (rate(a) + rate(b)) * (b - a);
    }
    if (t > times_.back()) sum += rates_.back() * (t - times_.back());
    return sum;
}

// int_{t1}^{t2} = int_{first node}^{t2} - int_{first node}^{t1}.
double PiecewiseLinearRateCurve::integral(double t1, double t2) const {
    return integralFromZero(t2) - integralFromZero(t1);
}

// Returns a NEW curve and leaves this one unchanged. The lambda captures eps by value.
std::shared_ptr<const RateCurve> PiecewiseLinearRateCurve::parallelShift(double eps) const {
    std::vector<double> shifted(rates_);
    std::transform(shifted.begin(), shifted.end(), shifted.begin(),
                   [eps](double r) { return r + eps; });
    return std::make_shared<PiecewiseLinearRateCurve>(times_, shifted);
}

std::shared_ptr<const RateCurve> makeConstantRateCurve(double r) {
    return std::make_shared<PiecewiseLinearRateCurve>(std::vector<double>{0.0}, std::vector<double>{r});
}

} // namespace fdp
