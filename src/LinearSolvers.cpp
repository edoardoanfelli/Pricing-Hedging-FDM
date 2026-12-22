#include "fdpricer/LinearSolvers.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace fdp {

namespace {
// Elimination from the TOP (last row) down to row 0. After it, row j reads
//   lower[j] x[j-1] + d[j] x[j] = r[j]
// so x can be computed from x[0] upwards. Used for puts (exercise at low S).
void eliminateFromTop(const Tridiagonal& A, const std::vector<double>& rhs,
                      std::vector<double>& d, std::vector<double>& r) {
    // Row j minus m times row j+1, with m = upper[j] / d[j+1], removes x[j+1]:
    //   d[j] = diag[j] - m lower[j+1],   r[j] = rhs[j] - m r[j+1].
    const std::size_t n = A.size();
    d.assign(A.diag.begin(), A.diag.end());
    r.assign(rhs.begin(), rhs.end());
    for (std::size_t j = n - 1; j-- > 0;) {
        const double m = A.upper[j] / d[j + 1];
        d[j] -= m * A.lower[j + 1];
        r[j] -= m * r[j + 1];
    }
}

// Classical forward elimination (from row 0 to the last row). After it, row j reads
//   d[j] x[j] + upper[j] x[j+1] = r[j]
// so x can be computed from the last row downwards.
void eliminateFromBottom(const Tridiagonal& A, const std::vector<double>& rhs,
                         std::vector<double>& d, std::vector<double>& r) {
    // Row j minus m times row j-1, with m = lower[j] / d[j-1], removes x[j-1]:
    //   d[j] = diag[j] - m upper[j-1],   r[j] = rhs[j] - m r[j-1].
    const std::size_t n = A.size();
    d.assign(A.diag.begin(), A.diag.end());
    r.assign(rhs.begin(), rhs.end());
    for (std::size_t j = 1; j < n; ++j) {
        const double m = A.lower[j] / d[j - 1];
        d[j] -= m * A.upper[j - 1];
        r[j] -= m * r[j - 1];
    }
}
} // namespace

// European step. Forward elimination, then back substitution from the last unknown:
//   x[n-1] = r[n-1] / d[n-1],   x[j] = (r[j] - upper[j] x[j+1]) / d[j].
// Cost O(M), against O(M^3) for Gaussian elimination on a full matrix.
void ThomasSolver::solve(const Tridiagonal& A, const std::vector<double>& rhs,
                         const std::vector<double>&, std::vector<double>& x) {
    const std::size_t n = A.size();
    std::vector<double> d, r;
    eliminateFromBottom(A, rhs, d, r);
    x.resize(n);
    x[n - 1] = r[n - 1] / d[n - 1];
    for (std::size_t j = n - 1; j-- > 0;) x[j] = (r[j] - A.upper[j] * x[j + 1]) / d[j];
}

PsorSolver::PsorSolver(double omega, double tolerance, int maxIterations)
    : omega_(omega), tolerance_(tolerance), maxIterations_(maxIterations) {
    if (!(omega_ > 0.0 && omega_ < 2.0)) throw std::invalid_argument("PSOR: omega must be in (0, 2)");
}

// American step by iteration. For every unknown j, in order:
//   y      = (rhs[j] - lower[j] x_new[j-1] - upper[j] x_old[j+1]) / diag[j]   Gauss-Seidel
//   x_new  = max( x_old + omega (y - x_old), g[j] )                            relax + project
// Repeated until ||x_new - x_old|| <= tolerance * max(1, ||x_new||).
void PsorSolver::solve(const Tridiagonal& A, const std::vector<double>& rhs,
                       const std::vector<double>& g, std::vector<double>& x) {
    const std::size_t n = A.size();
    for (int it = 1; it <= maxIterations_; ++it) {
        double error2 = 0.0, norm2 = 0.0;
        for (std::size_t j = 0; j < n; ++j) {
            double s = rhs[j];
            if (j > 0) s -= A.lower[j] * x[j - 1];      // already updated (Gauss-Seidel)
            if (j + 1 < n) s -= A.upper[j] * x[j + 1];
            const double gaussSeidel = s / A.diag[j];
            double xNew = x[j] + omega_ * (gaussSeidel - x[j]);  // over-relaxation
            if (!g.empty()) xNew = std::max(xNew, g[j]);        // projection on x >= g
            error2 += (xNew - x[j]) * (xNew - x[j]);
            norm2 += xNew * xNew;
            x[j] = xNew;
        }
        ++totalIterations_;
        if (std::sqrt(error2) <= tolerance_ * std::max(1.0, std::sqrt(norm2))) return;
    }
    // Reached only if the loop ends without meeting the stopping criterion.
    throw std::runtime_error("PSOR did not converge: increase the maximum number of iterations or change omega");
}

// American step in one sweep: Thomas, with x[j] = max(x[j], g[j]) applied DURING the
// substitution, so that each projected value is used to compute the next one. (Solving
// first and projecting at the end would be a different, less accurate algorithm.)
void BrennanSchwartzSolver::solve(const Tridiagonal& A, const std::vector<double>& rhs,
                                  const std::vector<double>& g, std::vector<double>& x) {
    const std::size_t n = A.size();
    std::vector<double> d, r;
    x.resize(n);
    auto project = [&g](std::size_t j, double v) { return g.empty() ? v : std::max(v, g[j]); };
    if (type_ == OptionType::Put) {
        // Exercise region at LOW S: eliminate from the top, then substitute upwards.
        eliminateFromTop(A, rhs, d, r);
        x[0] = project(0, r[0] / d[0]);
        for (std::size_t j = 1; j < n; ++j) x[j] = project(j, (r[j] - A.lower[j] * x[j - 1]) / d[j]);
    } else {
        // Exercise region (if any) at HIGH S: eliminate from the bottom, substitute downwards.
        eliminateFromBottom(A, rhs, d, r);
        x[n - 1] = project(n - 1, r[n - 1] / d[n - 1]);
        for (std::size_t j = n - 1; j-- > 0;) x[j] = project(j, (r[j] - A.upper[j] * x[j + 1]) / d[j]);
    }
}

} // namespace fdp
