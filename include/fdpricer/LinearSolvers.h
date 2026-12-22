#pragma once
// LinearSolvers.h : solve one implicit step  A x = b  (A tridiagonal),
// possibly with the American constraint x >= g (g = payoff, the "obstacle").
//
// Design choice: STRATEGY pattern. The time stepping loop calls
//     stepSolver.solve(A, b, g, x)
// and does not know whether it is a plain Thomas solve (European), a
// projected SOR iteration or the Brennan-Schwartz direct method (American).
// Switching method is a one line change in the settings.
//
//  * Thomas: Gaussian elimination specialised to tridiagonal matrices, O(M).
//  * PSOR: iterative Gauss-Seidel with over-relaxation omega, projected on
//    x >= g after each update (Cryer 1971). Converges because A is strictly
//    diagonally dominant. Cost: O(M) per iteration, a few tens of iterations.
//  * Brennan-Schwartz (1977): Thomas elimination, but the back substitution
//    applies the projection max(., g). Direct and exact in one sweep, O(M).
//    Valid when the exercise region is one interval touching one end of the
//    grid: [0, S*] for a put, [S*, Smax] for a call. The elimination must start
//    from the CONTINUATION side, so the direction depends on call / put
//    (Jaillet, Lamberton, Lapeyre 1990 proved convergence for the put).

#include "fdpricer/Option.h"

#include <memory>
#include <string>
#include <vector>

namespace fdp {

// Tridiagonal matrix: row j is  lower[j] x[j-1] + diag[j] x[j] + upper[j] x[j+1].
struct Tridiagonal {
    std::vector<double> lower, diag, upper;
    explicit Tridiagonal(std::size_t n = 0) : lower(n), diag(n), upper(n) {}
    std::size_t size() const { return diag.size(); }
};

class StepSolver {
public:
    virtual ~StepSolver() = default;
    // x: on input an initial guess (used by iterative methods), on output the solution.
    // obstacle: empty for European options.
    virtual void solve(const Tridiagonal& A, const std::vector<double>& rhs,
                       const std::vector<double>& obstacle, std::vector<double>& x) = 0;
    virtual std::string name() const = 0;
    virtual long iterations() const { return 0; }  // total iterations (PSOR only)
};

class ThomasSolver : public StepSolver {
public:
    void solve(const Tridiagonal& A, const std::vector<double>& rhs,
               const std::vector<double>& obstacle, std::vector<double>& x) override;
    std::string name() const override { return "Thomas (European)"; }
};

class PsorSolver : public StepSolver {
public:
    PsorSolver(double omega, double tolerance, int maxIterations);
    void solve(const Tridiagonal& A, const std::vector<double>& rhs,
               const std::vector<double>& obstacle, std::vector<double>& x) override;
    std::string name() const override { return "PSOR"; }
    long iterations() const override { return totalIterations_; }
private:
    double omega_, tolerance_;
    int maxIterations_;
    long totalIterations_ = 0;
};

class BrennanSchwartzSolver : public StepSolver {
public:
    explicit BrennanSchwartzSolver(OptionType type) : type_(type) {}
    void solve(const Tridiagonal& A, const std::vector<double>& rhs,
               const std::vector<double>& obstacle, std::vector<double>& x) override;
    std::string name() const override { return "Brennan-Schwartz"; }
private:
    OptionType type_;
};

} // namespace fdp
