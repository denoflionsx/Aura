// The towns' holiday decorations (PC Settings, Display, Holiday decorations; docs/desktop.md).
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
static_assert(PC_HolidayOn(12, 1) == PC_HOLIDAY_WINTER && PC_HolidayOn(12, 31) == PC_HOLIDAY_WINTER && PC_HolidayOn(1, 6) == PC_HOLIDAY_WINTER);
static_assert(PC_HolidayOn(11, 30) == PC_HOLIDAY_NONE && PC_HolidayOn(1, 7) == PC_HOLIDAY_NONE && PC_HolidayOn(7, 4) == PC_HOLIDAY_NONE);

// The holiday the towns are decorated for (a PcHoliday), read once when first asked: the setting,
// else today's date. port/host/config_file.cpp.
extern "C" int imoq_holiday();

#endif
