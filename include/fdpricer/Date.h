#pragma once
// Date.h : calendar dates and the ACT/365 day count convention.
//
// Design choice: a date is stored as a single integer (days since 1970-01-01).
// Differences of dates are then just integer subtractions, which is exactly
// what ACT/365 needs: yearFraction = (actual number of days) / 365.
//
// Excel stores dates as "serial numbers" (days since an epoch). Because the
// ACT/365 year fraction only uses DIFFERENCES of dates, we do not care whether
// the workbook uses the 1900 or the 1904 date system: the epoch cancels out.

#include <string>

namespace fdp {

class Date {
public:
    Date(int year, int month, int day);          // throws std::invalid_argument on bad dates
    static Date fromExcelSerial(double serial);  // 1900 date system (Windows and Mac default)
    static Date today();                         // uses <chrono>
    static Date parse(const std::string& isoDate); // "YYYY-MM-DD"

    int daysSinceEpoch() const { return days_; }
    int year() const;
    int month() const;
    int day() const;
    std::string toString() const;                // "YYYY-MM-DD"

    bool operator<(const Date& o) const { return days_ < o.days_; }
    bool operator==(const Date& o) const { return days_ == o.days_; }

private:
    explicit Date(int days) : days_(days) {}
    int days_;
};

// ACT/365 Fixed: actual days between the two dates divided by 365.
double yearFractionACT365(const Date& from, const Date& to);

} // namespace fdp
