#include "fdpricer/Grid.h"

#include <cmath>
#include <stdexcept>

namespace fdp {

// Builds S_i = i dS, i = 0..M-1, with S0 exactly on a node:
//   1. requested step        dS_req = Smax / (M - 1)
//   2. nearest node to S0    i0 = round(S0 / dS_req)
//   3. adjusted step         dS = S0 / i0    =>  S_{i0} = S0
//   4. effective upper bound Smax_eff = (M - 1) dS, close to the requested one.
// Why: the price and the Greeks are read at S0 without any interpolation.
SpaceGrid::SpaceGrid(double spot, const GridSpec& spec) {
    const int M = spec.spacePoints;
    if (M < 5) throw std::invalid_argument("Grid: need at least 5 spot points (M >= 5)");
    if (spec.timeSteps < 1) throw std::invalid_argument("Grid: need at least 1 time step (N >= 1)");
    if (!(spec.sMax > spot)) throw std::invalid_argument("Grid: Smax must be larger than S0");

    const double dSRequested = spec.sMax / (M - 1);
    int i0 = static_cast<int>(std::lround(spot / dSRequested));
    // S0 must be an interior node: Delta and Gamma need one neighbour on each side.
    if (i0 < 1) i0 = 1;
    if (i0 > M - 2)
        throw std::invalid_argument("Grid: S0 is too close to Smax, increase Smax or M");

    spotIndex_ = i0;
    dS_ = spot / i0;
    s_.resize(static_cast<std::size_t>(M));
    for (int i = 0; i < M; ++i) s_[static_cast<std::size_t>(i)] = i * dS_;
    s_[static_cast<std::size_t>(i0)] = spot;  // exact, no rounding error at S0
}

} // namespace fdp
