#include "fdpricer/CrankNicolsonSolver.h"

#include "fdpricer/BoundaryConditions.h"
#include "fdpricer/LinearSolvers.h"

#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>

namespace fdp {

namespace {

// Central difference coefficients of L at node i, for a uniform grid with S_i = i dS:
//   L V_i = a_i V_{i-1} + b_i V_i + c_i V_{i+1}
// with x = S_i / dS (= i):  a = 1/2 sigma^2 x^2 - 1/2 r x,  b = -sigma^2 x^2 - r,
//                          c = 1/2 sigma^2 x^2 + 1/2 r x.
struct Stencil { double a, b, c; };

Stencil stencil(double x, double sigma, double r) {
    const double diffusion = 0.5 * sigma * sigma * x * x;
    const double drift = 0.5 * r * x;
    return {diffusion - drift, -2.0 * diffusion - r, diffusion + drift};
}

std::unique_ptr<StepSolver> makeStepSolver(const VanillaOption& option, const SolverSettings& s) {
    if (!option.isAmerican()) return std::make_unique<ThomasSolver>();
    if (s.americanMethod == AmericanMethod::PSOR)
        return std::make_unique<PsorSolver>(s.psorOmega, s.psorTolerance, s.psorMaxIterations);
    return std::make_unique<BrennanSchwartzSolver>(option.type());
}

// Exercise boundary on one time level: the last node (put: from S = 0 upwards,
// call: from Smax downwards) where the value equals the payoff.
double exerciseBoundary(const std::vector<double>& V, const std::vector<double>& g,
                        const std::vector<double>& S, OptionType type, double tol) {
    const int M = static_cast<int>(V.size());
    auto exercised = [&](int i) { return g[i] > 0.0 && V[i] - g[i] <= tol; };
    double boundary = std::numeric_limits<double>::quiet_NaN();
    if (type == OptionType::Put) {
        for (int i = 1; i < M - 1 && exercised(i); ++i) boundary = S[i];
    } else {
        for (int i = M - 2; i > 0 && exercised(i); --i) boundary = S[i];
    }
    return boundary;
}

} // namespace

FDSolution CrankNicolsonSolver::solve(const BlackScholesModel& model, const VanillaOption& option,
                                      const GridSpec& gridSpec) const {
    const SpaceGrid grid(model.spot(), gridSpec);
    const int M = grid.size();
    const int N = gridSpec.timeSteps;
    const double T = option.maturity();
    const double dtau = T / N;
    const double sigma = model.volatility();
    const RateCurve& curve = model.curve();

    const auto boundary = makeBoundary(option, model, grid.sMax());
    const auto stepSolver = makeStepSolver(option, settings_);
    const bool american = option.isAmerican();

    // Initial condition (tau = 0): payoff. Also the obstacle for American options.
    std::vector<double> V(static_cast<std::size_t>(M)), payoff(static_cast<std::size_t>(M));
    for (int i = 0; i < M; ++i) payoff[i] = V[i] = option.payoff()(grid[i]);
    V[0] = boundary->lower(T);
    V[M - 1] = boundary->upper(T);

    // Work vectors for the interior unknowns i = 1..M-2 (j = i - 1). Allocated once.
    const std::size_t n = static_cast<std::size_t>(M - 2);
    Tridiagonal A(n);
    std::vector<double> rhs(n), x(n), obstacle;
    if (american) obstacle.assign(payoff.begin() + 1, payoff.end() - 1);

    // One theta step from tau_from to tau_to (lambda capturing the solver state).
    auto thetaStep = [&](double tauFrom, double tauTo, double theta) {
        const double h = tauTo - tauFrom;
        const double tFrom = T - tauFrom, tTo = T - tauTo;   // calendar times
        const double rFrom = curve.rate(tFrom), rTo = curve.rate(tTo);
        const double lowerNew = boundary->lower(tTo), upperNew = boundary->upper(tTo);
        for (int i = 1; i <= M - 2; ++i) {
            const std::size_t j = static_cast<std::size_t>(i - 1);
            const double xi = static_cast<double>(i);  // S_i / dS
            const Stencil e = stencil(xi, sigma, rFrom);  // explicit part, old rate
            const Stencil m = stencil(xi, sigma, rTo);    // implicit part, new rate
            rhs[j] = V[i] + (1.0 - theta) * h * (e.a * V[i - 1] + e.b * V[i] + e.c * V[i + 1]);
            A.lower[j] = -theta * h * m.a;
            A.diag[j] = 1.0 - theta * h * m.b;
            A.upper[j] = -theta * h * m.c;
            x[j] = V[i];  // initial guess for PSOR: previous time level
        }
        // Known boundary values move to the right hand side.
        rhs.front() -= A.lower.front() * lowerNew;
        rhs.back() -= A.upper.back() * upperNew;
        stepSolver->solve(A, rhs, obstacle, x);
        V[0] = lowerNew;
        for (std::size_t j = 0; j < n; ++j) V[j + 1] = x[j];
        V[M - 1] = upperNew;
    };

    FDSolution out;
    out.dt = dtau;
    out.dS = grid.dS();
    out.spotIndex = grid.spotIndex();
    out.spots = grid.nodes();
    if (american) {
        out.boundaryTimes.reserve(static_cast<std::size_t>(N));
        out.boundarySpots.reserve(static_cast<std::size_t>(N));
    }
    const double tol = 1e-9 * option.strike();

    for (int k = 0; k < N; ++k) {
        const double tauFrom = k * dtau, tauTo = (k + 1) * dtau;
        if (k < settings_.rannacherSteps) {
            const double mid = 0.5 * (tauFrom + tauTo);
            thetaStep(tauFrom, mid, 1.0);   // two fully implicit half steps
            thetaStep(mid, tauTo, 1.0);
        } else {
            thetaStep(tauFrom, tauTo, 0.5); // Crank-Nicolson
        }
        if (american) {
            out.boundaryTimes.push_back(T - tauTo);
            out.boundarySpots.push_back(exerciseBoundary(V, payoff, out.spots, option.type(), tol));
        }
        if (k == N - 3) out.valuesNext2 = V;  // t = T0 + 2 dt
        if (k == N - 2) out.valuesNext = V;   // t = T0 + dt
    }
    out.values = V;
    out.linearSolverIterations = stepSolver->iterations();
    return out;
}

} // namespace fdp
