#include "fdpricer/Date.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <sstream>
#include <stdexcept>

namespace fdp {

namespace {
// Howard Hinnant's "days_from_civil" algorithm (public domain): converts a
// proleptic Gregorian date into the number of days since 1970-01-01.
// The year is counted from 1 March, so that 29 February is the LAST day of the year:
// leap days then need no special case. An era is a 400 year cycle = 146097 days,
// yoe / doy / doe = year of era, day of year, day of era. 719468 is the number of
// days from 0000-03-01 to 1970-01-01.
int daysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int>(doe) - 719468;
}

// Inverse of the function above: number of days -> (year, month, day), same notation.
void civilFromDays(int z, int& y, int& m, int& d) {
    z += 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    y = static_cast<int>(yoe) + era * 400 + (m <= 2);
}

// Excel serial 25569 is 1970-01-01 in the 1900 date system.
constexpr int kExcelSerialOf1970 = 25569;
} // namespace

Date::Date(int year, int month, int day) {
    if (month < 1 || month > 12 || day < 1 || day > 31)
        throw std::invalid_argument("Date: invalid month or day");
    days_ = daysFromCivil(year, month, day);
    // Round trip check rejects dates such as 31 February.
    if (this->day() != day)
        throw std::invalid_argument("Date: day does not exist in this month");
}

// floor drops the time of day: in Excel the decimal part of a serial is the hour.
Date Date::fromExcelSerial(double serial) {
    return Date(static_cast<int>(std::floor(serial)) - kExcelSerialOf1970);
}

Date Date::today() {
    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    return Date(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
}

Date Date::parse(const std::string& s) {
    int y = 0, m = 0, d = 0;
    char c1 = 0, c2 = 0;
    std::istringstream in(s);
    if (!(in >> y >> c1 >> m >> c2 >> d) || c1 != '-' || c2 != '-')
        throw std::invalid_argument("Date::parse: expected YYYY-MM-DD, got '" + s + "'");
    return Date(y, m, d);
}

int Date::year() const { int y, m, d; civilFromDays(days_, y, m, d); return y; }
int Date::month() const { int y, m, d; civilFromDays(days_, y, m, d); return m; }
int Date::day() const { int y, m, d; civilFromDays(days_, y, m, d); return d; }

std::string Date::toString() const {
    int y, m, d;
    civilFromDays(days_, y, m, d);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", y, m, d);
    return buf;
}

// ACT/365: actual number of days / 365. Dividing by 365.0 (a double) avoids integer division.
double yearFractionACT365(const Date& from, const Date& to) {
    return (to.daysSinceEpoch() - from.daysSinceEpoch()) / 365.0;
}

} // namespace fdp
