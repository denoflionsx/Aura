#ifndef IMOQ_TEXT_H
#define IMOQ_TEXT_H

#include <stdio.h>
#include <string.h>

namespace imoq {

inline void ReportTruncation(size_t size, const char* text)
{
    printf("Aura: text truncated to %zu bytes: %.48s\n", size - 1, text);
}

template <size_t N> inline void CopyText(char (&dst)[N], const char* src)
{
    strncpy(dst, src, N);
    if (dst[N - 1]) {
        dst[N - 1] = '\0';
        ReportTruncation(N, dst);
    }
}

template <size_t N> inline void AppendText(char (&dst)[N], const char* src)
{
    const size_t length = strnlen(dst, N);
    if (length < N) {
        strncpy(dst + length, src, N - length);
    }
    if (dst[N - 1]) {
        dst[N - 1] = '\0';
        ReportTruncation(N, dst);
    }
}

template <size_t N, class First, class... Args> inline int FormatText(char (&dst)[N], const char* fmt, First first, Args... args)
{
    const int len = snprintf(dst, N, fmt, first, args...);
    if (len > 0 && static_cast<size_t>(len) >= N) {
        ReportTruncation(N, dst);
    }
    return len;
}

constexpr int DecimalDigits(int value)
{
    int digits = 1;
    while (value >= 10) {
        value /= 10;
        digits++;
    }
    return digits;
}

} // namespace imoq

#endif
