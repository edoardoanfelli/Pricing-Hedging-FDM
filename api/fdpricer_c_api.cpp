// fdpricer_c_api.cpp : implementation of the C bridge between Excel and the C++ library.
// No numerical method here, only conversions and error handling (see the header).

#include "fdpricer_c_api.h"

#include "fdpricer/BlackScholes.h"
#include "fdpricer/Date.h"
#include "fdpricer/Pricer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>

using namespace fdp;

namespace {

std::string g_lastError;   // last error message (one Excel process, one thread)

// Builds the rate curve with times as ACT/365 year fractions from T0.
std::shared_ptr<const RateCurve> buildCurve(const Date& t0, int nRates, const double* dates, const double* rates) {
    if (nRates < 1 || !dates || !rates) throw std::invalid_argument("Rate curve: at least one (date, rate) pair is needed");
    std::vector<double> t(static_cast<std::size_t>(nRates)), r(static_cast<std::size_t>(nRates));
    for (int k = 0; k < nRates; ++k) {
        t[k] = yearFractionACT365(t0, Date::fromExcelSerial(dates[k]));
        r[k] = rates[k];
    }
    return std::make_shared<PiecewiseLinearRateCurve>(t, r);
}

// Runs f and converts exceptions into error codes. Template on a lambda.
template <typename F>
int guarded(F&& f) {
    try {
        g_lastError.clear();
        f();
        return FDP_OK;
    } catch (const std::invalid_argument& e) {
        g_lastError = std::string("Invalid input: ") + e.what();
        return FDP_ERR_INVALID_INPUT;
    } catch (const std::runtime_error& e) {
        g_lastError = std::string("Numerical error: ") + e.what();
        return FDP_ERR_NUMERICAL;
    } catch (const std::exception& e) {
        g_lastError = e.what();
        return FDP_ERR_UNKNOWN;
    } catch (...) {
        g_lastError = "Unknown error";
        return FDP_ERR_UNKNOWN;
    }
}

} // namespace

extern "C" {

int fdp_price(int isCall, int isAmerican, double valuationDate, double maturityDate,
              double strike, double spot, double volatility,
              int nRates, const double* rateDates, const double* rates,
              int N, int M, double sMax, int rannacherSteps, int americanMethod,
              double* results, double* spots, double* values, double* deltas,
              double* boundaryTimes, double* boundarySpots) {
    return guarded([&] {
        if (!results || !spots || !values || !deltas || !boundaryTimes || !boundarySpots)
            throw std::invalid_argument("null output array");
        // 1. Excel inputs -> C++ objects (their constructors check the values).
        const Date t0 = Date::fromExcelSerial(valuationDate);
        const double T = yearFractionACT365(t0, Date::fromExcelSerial(maturityDate));
        const BlackScholesModel model(spot, volatility, buildCurve(t0, nRates, rateDates, rates));
        const VanillaOption option(isCall ? OptionType::Call : OptionType::Put,
                                   isAmerican ? ExerciseType::American : ExerciseType::European, strike, T);
        SolverSettings settings;
        settings.rannacherSteps = std::max(0, rannacherSteps);
        settings.americanMethod = americanMethod == 1 ? AmericanMethod::PSOR : AmericanMethod::BrennanSchwartz;
        GridSpec grid;
        grid.timeSteps = N;
        grid.spacePoints = M;
        grid.sMax = sMax;

        // 2. All the numerical work.
        const PricingResult res = Pricer(settings).price(model, option, grid);

        // 3. C++ results -> arrays allocated by VBA. The boundary times become Excel dates;
        //    -1 means "no exercise at this date" (NaN has no simple equivalent in VBA).
        const double out[8] = {res.price, res.delta, res.gamma, res.theta, res.rho, res.vega,
                               res.effectiveSMax, static_cast<double>(res.linearSolverIterations)};
        std::copy(out, out + 8, results);
        std::copy(res.spots.begin(), res.spots.end(), spots);
        std::copy(res.values.begin(), res.values.end(), values);
        std::copy(res.deltas.begin(), res.deltas.end(), deltas);
        for (int k = 0; k < N; ++k) {
            const bool has = k < static_cast<int>(res.boundarySpots.size()) && !std::isnan(res.boundarySpots[k]);
            boundaryTimes[k] = has ? valuationDate + res.boundaryTimes[k] * 365.0 : -1.0;
            boundarySpots[k] = has ? res.boundarySpots[k] : -1.0;
        }
    });
}

int fdp_black_scholes(int isCall, double valuationDate, double maturityDate,
                      double strike, double spot, double volatility,
                      int nRates, const double* rateDates, const double* rates, double* results) {
    return guarded([&] {
        if (!results) throw std::invalid_argument("null output array");
        const Date t0 = Date::fromExcelSerial(valuationDate);
        const double T = yearFractionACT365(t0, Date::fromExcelSerial(maturityDate));
        const BlackScholesModel model(spot, volatility, buildCurve(t0, nRates, rateDates, rates));
        const VanillaOption option(isCall ? OptionType::Call : OptionType::Put, ExerciseType::European, strike, T);
        const Greeks g = blackScholes(model, option);
        const double out[6] = {g.price, g.delta, g.gamma, g.theta, g.rho, g.vega};
        std::copy(out, out + 6, results);
    });
}

double fdp_average_rate(double valuationDate, double maturityDate, int nRates, const double* rateDates, const double* rates) {
    double avg = std::nan("");
    guarded([&] {
        const Date t0 = Date::fromExcelSerial(valuationDate);
        const double T = yearFractionACT365(t0, Date::fromExcelSerial(maturityDate));
        avg = buildCurve(t0, nRates, rateDates, rates)->averageRate(0.0, T);
    });
    return avg;
}

int fdp_last_error(unsigned char* buffer, int bufferLength) {
    if (!buffer || bufferLength <= 0) return 0;
    const int n = std::min(static_cast<int>(g_lastError.size()), bufferLength - 1);
    std::memcpy(buffer, g_lastError.data(), static_cast<std::size_t>(n));
    buffer[n] = 0;
    return n;
}

int fdp_ping(void) { return 42; }

} // extern "C"
