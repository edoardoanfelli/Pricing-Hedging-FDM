#pragma once
// Option.h : the PRODUCT side: payoff (call/put) and exercise (European/American).
//
// Design choice: the payoff is a FUNCTOR (an object with operator()) behind an
// abstract base class. The solver evaluates payoff(S) at every grid node
// without knowing whether it is a call or a put.
// Exercise is a separate attribute (finmath: net.finmath.modelling.Exercise),
// so "American put" = PutPayoff + American exercise, no class explosion.
// Course link: functors, abstract classes, std::unique_ptr / shared_ptr.

#include <memory>
#include <string>

namespace fdp {

enum class OptionType { Call, Put };
enum class ExerciseType { European, American };

std::string toString(OptionType t);
std::string toString(ExerciseType e);

class Payoff {
public:
    virtual ~Payoff() = default;
    virtual double operator()(double spot) const = 0;
    virtual OptionType type() const = 0;
};

class CallPayoff : public Payoff {
public:
    explicit CallPayoff(double strike) : strike_(strike) {}
    double operator()(double s) const override { return s > strike_ ? s - strike_ : 0.0; }
    OptionType type() const override { return OptionType::Call; }
private:
    double strike_;
};

class PutPayoff : public Payoff {
public:
    explicit PutPayoff(double strike) : strike_(strike) {}
    double operator()(double s) const override { return s < strike_ ? strike_ - s : 0.0; }
    OptionType type() const override { return OptionType::Put; }
private:
    double strike_;
};

// Vanilla option. Maturity is a year fraction from the valuation date T0.
class VanillaOption {
public:
    VanillaOption(OptionType type, ExerciseType exercise, double strike, double maturity);

    OptionType type() const { return type_; }
    ExerciseType exercise() const { return exercise_; }
    bool isCall() const { return type_ == OptionType::Call; }
    bool isAmerican() const { return exercise_ == ExerciseType::American; }
    double strike() const { return strike_; }
    double maturity() const { return maturity_; }
    const Payoff& payoff() const { return *payoff_; }

    VanillaOption withExercise(ExerciseType e) const { return {type_, e, strike_, maturity_}; }

private:
    OptionType type_;
    ExerciseType exercise_;
    double strike_;
    double maturity_;
    std::shared_ptr<const Payoff> payoff_;  // shared so that VanillaOption stays copyable
};

} // namespace fdp
