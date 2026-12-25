// The towns' holiday decorations (Aura Settings, System, Holiday decorations; docs/desktop.md).
#ifndef PC_HOLIDAY_H
#define PC_HOLIDAY_H

enum PcHoliday {
    PC_HOLIDAY_NONE,
    PC_HOLIDAY_WINTER,
};

// The holiday whose season a date falls in (month 1-12, day 1-31).
constexpr PcHoliday PC_HolidayOn(int month, int day)
{
    return month == 12 || (month == 1 && day <= 6) ? PC_HOLIDAY_WINTER : PC_HOLIDAY_NONE;
}
// New Year's, on top of the winter decorations.
constexpr bool PC_NewYearOn(int month, int day)
{
    return (month == 12 && day == 31) || (month == 1 && day == 1);
}
static_assert(PC_NewYearOn(12, 31) && PC_NewYearOn(1, 1) && !PC_NewYearOn(12, 30) && !PC_NewYearOn(1, 2) && !PC_NewYearOn(1, 31));
static_assert(PC_HolidayOn(12, 1) == PC_HOLIDAY_WINTER && PC_HolidayOn(12, 31) == PC_HOLIDAY_WINTER && PC_HolidayOn(1, 6) == PC_HOLIDAY_WINTER);
static_assert(PC_HolidayOn(11, 30) == PC_HOLIDAY_NONE && PC_HolidayOn(1, 7) == PC_HOLIDAY_NONE && PC_HolidayOn(7, 4) == PC_HOLIDAY_NONE);

// The holiday the towns are decorated for (a PcHoliday), read once when first asked: the setting,
// else today's date. port/host/config_file.cpp.
extern "C" int imoq_holiday();

// Whether it's New Year's now, by the player's clock (asked again and again: midnight comes while the
// game runs), or by the setting. since_midnight: the seconds since January 1 began, on that day; else -1.
extern "C" bool imoq_new_year(int* since_midnight);

#endif
