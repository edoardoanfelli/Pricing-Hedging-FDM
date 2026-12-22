#include "fdpricer/BoundaryConditions.h"

#include <algorithm>

namespace fdp {

EuropeanBoundary::EuropeanBoundary(const VanillaOption& option, const BlackScholesModel& model, double sMax)
    : option_(option), model_(model), sMax_(sMax) {}

double EuropeanBoundary::lower(double t) const {
    if (option_.isCall()) return 0.0;
    return option_.strike() * model_.curve().discountFactor(t, option_.maturity());
}

double EuropeanBoundary::upper(double t) const {
    if (!option_.isCall()) return 0.0;
    return sMax_ - option_.strike() * model_.curve().discountFactor(t, option_.maturity());
}

AmericanBoundary::AmericanBoundary(std::unique_ptr<BoundaryCondition> european,
                                   const VanillaOption& option, double sMax)
    : european_(std::move(european)), option_(option), sMax_(sMax) {}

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
