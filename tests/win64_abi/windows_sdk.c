#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

int main(void) {
    const SYSTEMTIME leap_day = {2024, 2, 0, 29, 12, 34, 56, 789};
    FILETIME encoded, creation, exit_time, kernel, user;
    SYSTEMTIME decoded;
    SYSTEM_INFO info;
    if (!SystemTimeToFileTime(&leap_day, &encoded) ||
        !FileTimeToSystemTime(&encoded, &decoded) ||
        !GetProcessTimes(GetCurrentProcess(), &creation, &exit_time, &kernel, &user))
        return 1;
    GetSystemInfo(&info);
    printf("text %u %d\n", GetACP(), lstrlenA("Thava ABI"));
    printf("ids %d %d\n", GetCurrentProcessId() != 0, GetCurrentThreadId() != 0);
    printf("system %lu %lu\n", info.dwPageSize, info.dwAllocationGranularity);
    printf("filetime %lu %lu %ld\n", encoded.dwHighDateTime, encoded.dwLowDateTime,
           CompareFileTime(&encoded, &encoded));
    printf("roundtrip %u %u %u %u %u %u %u\n", (unsigned)decoded.wYear, (unsigned)decoded.wMonth, (unsigned)decoded.wDay,
           (unsigned)decoded.wHour, (unsigned)decoded.wMinute, (unsigned)decoded.wSecond,
           (unsigned)decoded.wMilliseconds);
    printf("creation %d\n", creation.dwHighDateTime != 0);
    return 0;
}
