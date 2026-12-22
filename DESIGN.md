# Design notes: what was built and why

This file is the script for the presentation. Each section gives the choice, the reason, and where it is in the code. "Course" refers to the slides `C++.pptx` (slide numbers in brackets).

## 1. Architecture (inspired by finmath-lib)

finmath-lib (A. Gnoatto, C. Fries) separates the **model** (market dynamics), the **product** (payoff, exercise) and the **numerical method** (solver). Its `net.finmath.finitedifference` package has `FDMBlackScholesModel` (model), `FiniteDifference1DBoundary` (boundary conditions, an interface) and `FDMThetaMethod` (solver, built from a model, a boundary, a time horizon and theta, taking the payoff as a `DoubleUnaryOperator` function object). Exercise types live in `net.finmath.modelling`. We keep only what the spec needs:

| Our class | Role | finmath counterpart |
|---|---|---|
| `BlackScholesModel` (Model.h) | S0, sigma, rate curve; bumped copies for Greeks | `FDMBlackScholesModel`, `getCloneWithModifiedData` |
| `RateCurve`, `PiecewiseLinearRateCurve` | r(t), its integral, parallel shift | curves in `net.finmath.marketdata` (much richer there) |
| `Payoff`, `CallPayoff`, `PutPayoff`, `VanillaOption` | product: payoff functor + exercise type | `valueAtMaturity` operator, `Exercise` |
| `BoundaryCondition`, `EuropeanBoundary`, `AmericanBoundary` | Dirichlet values at 0 and Smax | `FiniteDifference1DBoundary` |
| `CrankNicolsonSolver` | theta scheme + Rannacher + American step | `FDMThetaMethod` |
| `StepSolver`: `ThomasSolver`, `PsorSolver`, `BrennanSchwartzSolver` | one linear (complementarity) solve per step | inside the theta method |
| `Pricer` | price + all Greeks + curves | `getValue` of the products |
| C API (`api/`) | bridge to Excel | (none: Java) |

Why this split: each piece can be changed alone. A new payoff does not touch the solver; a new American method is one new `StepSolver`; the bumped Greeks are just new models given to the same solver.

What we left out on purpose (not in the spec): trees, Monte Carlo, hedging simulation, dividends, local volatility.

## 2. Numerical choices (the "you will choose and justify" part of the spec)

### 2.1 Grid in S, not in log S
* The spec's boundary conditions are written at S = 0 and S = Smax. S = 0 is a node of an S grid; a log S grid cannot reach 0 and would need an artificial lower bound with its own boundary condition.
* Delta and Gamma are read directly by central differences in S. In log S they need the chain rule: Delta = V_x / S, Gamma = (V_xx - V_x) / S^2.
* With a uniform S grid, K and S0 can both be nodes (e.g. Smax = 3K, K = S0 = 100). The payoff kink on a node gives clean second order convergence (see section 3).
* Downside, said honestly: a log grid is more natural for the PDE (constant coefficients) and puts more points at low S. For one vanilla option on a reasonable domain, the S grid works very well (errors below 1e-3 with M = 601).

**S0 on a node** (spec recommendation): `SpaceGrid` keeps M, picks the node index i0 closest to S0, sets dS = S0 / i0, so Smax is adjusted a little. The effective Smax is shown in Excel. Code: `Grid.cpp`.

**Smax**: default 3K. Rule of thumb: Smax several standard deviations above S0, here S0 exp(3 sigma sqrt(T)) is about 1.8 S0 for sigma = 20%, T = 1, so 3K is safe; the validation shows the boundary error is negligible.

### 2.2 Time variable and the scheme
We solve in tau = T - t (time to maturity), so the PDE becomes an initial value problem starting from the payoff:
dV/dtau = 1/2 sigma^2 S^2 V_SS + r(t) S V_S - r(t) V.
Crank-Nicolson (theta = 1/2) averages the explicit and implicit operators: second order in time and space, unconditionally stable (no CFL condition: an explicit scheme would need dt of order dS^2 / (sigma^2 Smax^2), i.e. thousands of time steps). With a time dependent rate, the explicit part uses r(t_n) and the implicit part r(t_{n+1}). Each step is a tridiagonal system solved in O(M) by the Thomas algorithm. Code: `CrankNicolsonSolver.cpp`, lambda `thetaStep`.

### 2.3 Boundary conditions
Exactly the spec's: call P(0,t) = 0, P(Smax,t) = Smax - K D(t,T); put P(0,t) = K D(t,T), P(Smax,t) = 0, with D(t,T) = exp(-int_t^T r) computed exactly from the piecewise linear curve. For American options we take max(European value, payoff) at each end (holder can exercise), e.g. P(0,t) = K for the American put when r >= 0. Implemented as a decorator (`AmericanBoundary` wraps `EuropeanBoundary`).

### 2.4 Rannacher smoothing
The payoff has a kink at K. Crank-Nicolson is stable but does not damp high frequencies (its amplification factor tends to -1), so the kink makes Delta and Gamma oscillate near K. We replace each of the first 2 CN steps by two fully implicit half steps (Rannacher 1984; Giles and Carter 2006 show that this keeps second order). The time grid is unchanged.
Evidence (`results/gamma_rannacher.csv`, N = 25, M = 801): Gamma error at S0 = 0.42 with pure CN, 0.000009 with Rannacher. Plot the CSV on a slide.

### 2.5 American exercise: PSOR and Brennan-Schwartz (both implemented)
At each step we must solve A V >= b, V >= payoff, with equality in one of the two (linear complementarity problem).
* **PSOR** (projected successive over-relaxation, Cryer 1971): Gauss-Seidel sweep with relaxation omega = 1.2, then projection max(V, payoff). Iterative; converges because A is strictly diagonally dominant. Simple and general.
* **Brennan-Schwartz** (1977): one Thomas solve where the back substitution applies max(., payoff). Direct, exact in one sweep, about 10 times faster here. It needs the exercise region to be one interval at one end of the grid ([0, S*] for a put), and the elimination must start from the continuation side, so the put eliminates from the top and the call from the bottom (`LinearSolvers.cpp`). Default in Excel.
* Check: both give 6.089494 for the standard American put (S0 = K = 100, r = 5%, sigma = 20%, T = 1), and a 4000 step binomial tree gives 6.0905. The difference to the tree shrinks with refinement (6.0900 at M = 961).

The two are a **strategy pattern**: `StepSolver` abstract class, the solver only calls `solve(A, b, payoff, x)`.

### 2.6 Greeks
* Price, Delta, Gamma: read on the grid at S0 (a node), central differences. Free, no extra solve.
* Theta (calendar time, per year): from the three time levels T0, T0 + dt, T0 + 2dt, second order formula (-3V0 + 4V1 - V2) / (2 dt). Valid for American options too (where the PDE identity is not).
* Rho: the whole curve shifted by +/- 1bp (`parallelShift`), two extra solves, central difference. This is exactly d/d eps P(r + eps) of the spec.
* Vega: sigma +/- 0.001, two extra solves.
Bumped solves use the **same grid**, so the discretisation error nearly cancels. Total: 5 PDE solves per click, a fraction of a second.
* Black-Scholes Theta has a subtlety with a term structure: d/dt int_t^T r(s) ds = -r(t), so it uses r(T0), not the average rate. Our FD Theta matches it to 3e-4.

### 2.7 Dates and rates
ACT/365: year fraction = actual days / 365. Dates are integers (days since 1970, Hinnant's civil calendar algorithm). Excel passes date serial numbers; only differences are used, so the 1900/1904 date system of the workbook does not matter. The rate curve's times are year fractions from T0; outside the given nodes the curve is flat (guess: the spec gives nodes from T0 to T, so this only matters if the user's table is shorter).

## 3. Validation results (`results/validation_output.txt`)

Curve: r = 2% at T0, 3% in 6 months, 3.5% at T (average 2.876%). K = S0 = 100, sigma = 20%, T = 1 year, N = 400, M = 601, Smax = 3K.

| | FD | Black-Scholes (avg rate) | error |
|---|---|---|---|
| Call price | 9.350343 | 9.350960 | 6e-4 |
| Call Delta | 0.596294 | 0.596308 | 1e-5 |
| Call Gamma | 0.019365 | 0.019363 | 2e-6 |
| Call Theta | -4.8785 | -4.8782 | 3e-4 |
| Call rho | 50.2797 | 50.2798 | 2e-4 |
| Call vega | 38.729 | 38.726 | 3e-3 |

Convergence (N and M doubled together): the price error is divided by 4.00 each time (second order), Gamma too.

American vs European: American call = European call when r >= 0 (difference 0 with Brennan-Schwartz, 1e-11 with PSOR). American put = European put with a negative curve (difference 1e-14). American put > European put with positive rates (premium 0.32).

## 4. C++ concepts from the course, where to show them

| Concept (slides) | Where |
|---|---|
| Abstract classes, virtual functions, inheritance | `RateCurve`, `Payoff`, `BoundaryCondition`, `StepSolver` |
| Smart pointers `unique_ptr`, `shared_ptr` [17-24] | `shared_ptr<const RateCurve>` shared by bumped models; `unique_ptr<StepSolver>`, `unique_ptr<BoundaryCondition>` owned by the solver; decorator owns the wrapped boundary |
| Exceptions [25-27] | input checks throw `std::invalid_argument`; PSOR non convergence throws `std::runtime_error`; the C API catches everything (an exception must never reach VBA) and returns an error code + message |
| Functors [92-98] | `Payoff::operator()`; the payoff is evaluated like a function |
| Lambdas [99-102] | `thetaStep` in the solver (captures the solver state), sort check in the curve (`adjacent_find` with a lambda), `transform` for the parallel shift, `guarded` in the C API (template taking a lambda) |
| STL containers [36-51] | `std::vector<double>` everywhere, memory reused across time steps (no allocation in the loop) |
| Algorithms [103-129] | `upper_bound` (binary search of the curve segment), `adjacent_find`, `transform`, `copy`, `max` |
| auto, ranged for [31-34] | throughout |
| Streams and files [155-185] | `validation.cpp`: formatted tables (`setw`, `setprecision`, `scientific`) and CSV output with `ofstream` |

## 5. Interface choice: C API + VBA Declare
VBA can only call plain C functions. `api/fdpricer_c_api.cpp` is a thin layer: Excel serial dates in, `double*` arrays out (VBA passes the first element of an array ByRef), all exceptions caught. The library itself never knows Excel exists, so the same engine is used by the validation program and by Excel. Same code builds a `.dylib` on Mac and a `.dll` on Windows (`FDP_API` macro).

## 6. Open points / guesses to confirm
* Mac Excel library folder: `/Library/Application Support/Microsoft/` is a guess based on other projects; to be tested on your Mac (README section 3 has the fallback).
* Rannacher: 2 CN steps replaced by 4 implicit half steps by default; can be changed in Excel.
* Exercise boundary is the last exercised node, so it is a staircase with step dS. Refine M for a smoother curve.
* Flat extrapolation of the rate curve outside the given dates.
