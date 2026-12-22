// Model.cpp : constructors of the model and of the option. They validate their inputs,
// so an object that exists is always usable by the solver.

#include "fdpricer/Model.h"
#include "fdpricer/Option.h"

#include <stdexcept>

namespace fdp {

BlackScholesModel::BlackScholesModel(double spot, double volatility, std::shared_ptr<const RateCurve> curve)
    : spot_(spot), volatility_(volatility), curve_(std::move(curve)) {
    // !(x > 0) instead of x <= 0: it also rejects NaN, for which every comparison is false.
    if (!(spot_ > 0.0)) throw std::invalid_argument("Model: spot S0 must be > 0");
    if (!(volatility_ > 0.0)) throw std::invalid_argument("Model: volatility must be > 0");
    if (!curve_) throw std::invalid_argument("Model: missing rate curve");
}

std::string toString(OptionType t) { return t == OptionType::Call ? "Call" : "Put"; }
std::string toString(ExerciseType e) { return e == ExerciseType::European ? "European" : "American"; }

VanillaOption::VanillaOption(OptionType type, ExerciseType exercise, double strike, double maturity)
    : type_(type), exercise_(exercise), strike_(strike), maturity_(maturity) {
    if (!(strike_ > 0.0)) throw std::invalid_argument("Option: strike must be > 0");
    if (!(maturity_ > 0.0)) throw std::invalid_argument("Option: maturity must be after the valuation date");
    // The only place where call / put becomes a concrete payoff class.
    if (type_ == OptionType::Call) payoff_ = std::make_shared<CallPayoff>(strike_);
    else payoff_ = std::make_shared<PutPayoff>(strike_);
}

} // namespace fdp
