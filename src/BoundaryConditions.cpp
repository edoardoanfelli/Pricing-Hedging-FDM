#include "fdpricer/BoundaryConditions.h"

#include <algorithm>

namespace fdp {

EuropeanBoundary::EuropeanBoundary(const VanillaOption& option, const BlackScholesModel& model, double sMax)
    : option_(option), model_(model), sMax_(sMax) {}

// S = 0: the spot stays at 0 forever. The call is worthless, the put pays K at T for
// sure, so today it is worth K discounted: K D(t,T).
double EuropeanBoundary::lower(double t) const {
    if (option_.isCall()) return 0.0;
    return option_.strike() * model_.curve().discountFactor(t, option_.maturity());
}

// S = Smax: the put is (almost) worthless. The call will be exercised almost surely, so
// it is worth a forward contract: Smax - K D(t,T).
double EuropeanBoundary::upper(double t) const {
    if (!option_.isCall()) return 0.0;
    return sMax_ - option_.strike() * model_.curve().discountFactor(t, option_.maturity());
}

// std::move transfers the ownership of the wrapped boundary (a unique_ptr cannot be copied).
AmericanBoundary::AmericanBoundary(std::unique_ptr<BoundaryCondition> european,
                                   const VanillaOption& option, double sMax)
    : european_(std::move(european)), option_(option), sMax_(sMax) {}

// The holder can also exercise now, so the value is never below the payoff.
double AmericanBoundary::lower(double t) const {
    return std::max(european_->lower(t), option_.payoff()(0.0));
}

double AmericanBoundary::upper(double t) const {
    return std::max(european_->upper(t), option_.payoff()(sMax_));
}

std::unique_ptr<BoundaryCondition> makeBoundary(const VanillaOption& option,
                                                const BlackScholesModel& model, double sMax) {
    auto european = std::make_unique<EuropeanBoundary>(option, model, sMax);
    if (!option.isAmerican()) return european;
    return std::make_unique<AmericanBoundary>(std::move(european), option, sMax);
}

} // namespace fdp
