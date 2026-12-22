#pragma once
// CrankNicolsonSolver.h : theta-scheme solver for the Black-Scholes PDE.
//
// In time-to-maturity tau = T - t the PDE reads
//     dV/dtau = 1/2 sigma^2 S^2 V_SS + r(t) S V_S - r(t) V  =: L(t) V,
// with initial condition V(S, tau = 0) = payoff(S). One step from tau_n to
// tau_{n+1} = tau_n + h of the theta-scheme is
//     (I - theta h L(t_{n+1})) V^{n+1} = (I + (1 - theta) h L(t_n)) V^n.
// theta = 1/2 is Crank-Nicolson (second order in time), theta = 1 is fully
// implicit (first order, but strongly damping).
//
// RANNACHER SMOOTHING: the payoff has a kink at K. Crank-Nicolson does not damp
// the high frequency error this creates, so Delta and Gamma oscillate near K.
// We replace each of the first `rannacherSteps` CN steps by TWO fully implicit
// half steps (Rannacher 1984; Giles & Carter 2006). The time grid is unchanged,
// and second order convergence is kept.
//
// AMERICAN exercise: at every (sub)step we solve the linear complementarity
// problem  A V >= b, V >= payoff, (A V - b)(V - payoff) = 0  with PSOR or
// Brennan-Schwartz (see LinearSolvers.h).

#include "fdpricer/Grid.h"
#include "fdpricer/Model.h"
#include "fdpricer/Option.h"

#include <vector>

namespace fdp {

enum class AmericanMethod { PSOR, BrennanSchwartz };

struct SolverSettings {
    int rannacherSteps = 2;               // CN steps replaced by 2 implicit half steps each (0 = pure CN)
    AmericanMethod americanMethod = AmericanMethod::BrennanSchwartz;
    double psorOmega = 1.2;               // over-relaxation parameter, 1 < omega < 2
    double psorTolerance = 1e-10;         // relative stopping criterion
    int psorMaxIterations = 10000;
};

// Everything the solver produces at the valuation date T0 (tau = T).
struct FDSolution {
    std::vector<double> spots;        // grid nodes S_i
    std::vector<double> values;       // P(S_i, T0)
    std::vector<double> valuesNext;   // P(S_i, T0 + dt)    (for Theta)
    std::vector<double> valuesNext2;  // P(S_i, T0 + 2 dt)  (for Theta)
    double dt = 0.0;                  // time step in years
    int spotIndex = 0;                // index of S0 in the grid
    double dS = 0.0;
    // Exercise boundary t -> S*(t), one point per time level (American only).
    // NaN when no node is in the exercise region at that date.
    std::vector<double> boundaryTimes;   // calendar time t (years from T0)
    std::vector<double> boundarySpots;
    long linearSolverIterations = 0;     // PSOR iterations (diagnostics)
};

class CrankNicolsonSolver {
public:
    explicit CrankNicolsonSolver(SolverSettings settings = {}) : settings_(settings) {}
    FDSolution solve(const BlackScholesModel& model, const VanillaOption& option, const GridSpec& grid) const;
    const SolverSettings& settings() const { return settings_; }
private:
    SolverSettings settings_;
};

} // namespace fdp
