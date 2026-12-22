/* fdpricer_c_api.h : flat C interface, called from Excel VBA.
 *
 * Why a C interface? VBA's "Declare" statement can only call plain C functions:
 * no C++ classes, no std::vector, no exceptions. So this thin layer
 *   1. converts Excel inputs (date serials, arrays of doubles) into C++ objects,
 *   2. calls the C++ library,
 *   3. copies results into arrays allocated by VBA,
 *   4. CATCHES every C++ exception (an exception must never cross into VBA,
 *      it would crash Excel) and turns it into an error code + message.
 *
 * Conventions (identical on Mac and Windows 64 bit):
 *   int    <-> VBA Long (32 bit)       double <-> VBA Double
 *   double* <-> VBA "ByRef x As Double", called with the FIRST array element, e.g. arr(1)
 *   Return value: 0 = success, otherwise an error code; fdp_last_error() gives the text.
 */
#ifndef FDPRICER_C_API_H
#define FDPRICER_C_API_H

#if defined(_WIN32)
#  define FDP_API __declspec(dllexport)
#else
#  define FDP_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Error codes */
#define FDP_OK 0
#define FDP_ERR_INVALID_INPUT 1
#define FDP_ERR_NUMERICAL 2
#define FDP_ERR_UNKNOWN 3

/* Main entry point.
 *  isCall: 1 call, 0 put.  isAmerican: 1 American, 0 European.
 *  valuationDate, maturityDate: Excel date serials (T0 and T).
 *  nRates, rateDates[nRates], rates[nRates]: curve nodes (Excel serials, decimal rates, 0.03 = 3%).
 *  N time steps, M spot points, sMax requested upper bound (adjusted so S0 is a node).
 *  rannacherSteps: number of CN steps replaced by implicit half steps (2 recommended).
 *  americanMethod: 0 = Brennan-Schwartz, 1 = PSOR.
 * Outputs:
 *  results[8]: price, delta, gamma, theta (per year), rho, vega, effective Smax, PSOR iterations.
 *  spots[M], values[M], deltas[M]: curves at T0.
 *  boundaryTimes[N], boundarySpots[N]: exercise boundary (Excel serial dates, spot);
 *      NaN is replaced by -1 when there is no exercise at that date (or European).
 */
FDP_API int fdp_price(int isCall, int isAmerican,
                      double valuationDate, double maturityDate,
                      double strike, double spot, double volatility,
                      int nRates, const double* rateDates, const double* rates,
                      int N, int M, double sMax,
                      int rannacherSteps, int americanMethod,
                      double* results,
                      double* spots, double* values, double* deltas,
                      double* boundaryTimes, double* boundarySpots);

/* Closed form Black-Scholes with the average rate (European only), for the
 * validation block of the sheet. results[6]: price, delta, gamma, theta, rho, vega. */
FDP_API int fdp_black_scholes(int isCall,
                              double valuationDate, double maturityDate,
                              double strike, double spot, double volatility,
                              int nRates, const double* rateDates, const double* rates,
                              double* results);

/* Average rate over [T0, T] (shown on the sheet next to the BS reference). */
FDP_API double fdp_average_rate(double valuationDate, double maturityDate,
                                int nRates, const double* rateDates, const double* rates);

/* Copies the last error message into buffer (zero terminated, ASCII). Returns its length.
 * VBA passes the first element of a Byte array. */
FDP_API int fdp_last_error(unsigned char* buffer, int bufferLength);

/* Smoke test for the VBA Declare: returns 42. */
FDP_API int fdp_ping(void);

#ifdef __cplusplus
}
#endif

#endif /* FDPRICER_C_API_H */
