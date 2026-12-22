#pragma once
// BoundaryConditions.h : Dirichlet values at S = 0 and S = Smax.
//
// European (spec), with D(t,T) = exp(-int_t^T r(s) ds):
//   call: P(0,t) = 0               P(Smax,t) = Smax - K D(t,T)
//   put : P(0,t) = K D(t,T)        P(Smax,t) = 0
// American: the holder can always exercise, so the value is at least the payoff.
//   We take max(European value, payoff) at each boundary. For an American put
//   with r > 0 this gives P(0,t) = K (exercise immediately at S = 0).
//
// Design choice: abstract interface + two implementations; the American one is
// a DECORATOR around the European one (it wraps it and adds the max). finmath
// has the same idea with its FiniteDifference1DBoundary interface.

#include "fdpricer/Model.h"
#include "fdpricer/Option.h"

#include <memory>

namespace fdp {

class BoundaryCondition {
public:
    virtual ~BoundaryCondition() = default;
    virtual double lower(double t) const = 0;  // value at S = 0, calendar time t
    virtual double upper(double t) const = 0;  // value at S = Smax
};

class EuropeanBoundary : public BoundaryCondition {
public:
    EuropeanBoundary(const VanillaOption& option, const BlackScholesModel& model, double sMax);
    double lower(double t) const override;
    double upper(double t) const override;
private:
    VanillaOption option_;
    BlackScholesModel model_;
    double sMax_;
};

class AmericanBoundary : public BoundaryCondition {
public:
    AmericanBoundary(std::unique_ptr<BoundaryCondition> european, const VanillaOption& option, double sMax);
    double lower(double t) const override;
    double upper(double t) const override;
private:
    std::unique_ptr<BoundaryCondition> european_;
    VanillaOption option_;
    double sMax_;
};

// Factory: picks the right boundary for the option's exercise type.
std::unique_ptr<BoundaryCondition> makeBoundary(const VanillaOption& option,
                                                const BlackScholesModel& model, double sMax);

} // namespace fdp
