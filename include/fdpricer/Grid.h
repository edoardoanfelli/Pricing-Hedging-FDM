#pragma once
// Grid.h : space (S) and time discretisation.
//
// Design choice: UNIFORM grid in S (not in log S). Reasons, detailed in DESIGN.md:
//  * the spec's boundary conditions are written at S = 0 and S = Smax, and S = 0
//    is a natural node of an S grid (log S cannot reach 0);
//  * Delta and Gamma are read directly with central differences in S;
//  * the strike and S0 can both be exact nodes, which keeps the payoff kink on a
//    node and makes second order convergence visible.
//
// The spot S0 is placed EXACTLY on a node (recommended by the spec): we keep the
// number of points M, choose the node index i0 closest to S0, set dS = S0 / i0
// and therefore adjust Smax slightly: Smax_eff = (M - 1) * dS. The effective
// Smax is reported to the user.

#include <vector>

namespace fdp {

struct GridSpec {
    int timeSteps = 500;     // N
    int spacePoints = 501;   // M (number of nodes, including S = 0 and S = Smax)
    double sMax = 0.0;       // requested upper bound of the domain
};

class SpaceGrid {
public:
    SpaceGrid(double spot, const GridSpec& spec);

    int size() const { return static_cast<int>(s_.size()); }
    double dS() const { return dS_; }
    double sMax() const { return s_.back(); }
    int spotIndex() const { return spotIndex_; }
    double operator[](int i) const { return s_[static_cast<std::size_t>(i)]; }
    const std::vector<double>& nodes() const { return s_; }

private:
    std::vector<double> s_;
    double dS_;
    int spotIndex_;
};

} // namespace fdp
