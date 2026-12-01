#ifndef IMOQ_TEXT_H
#define IMOQ_TEXT_H

#include <stdio.h>
#include <string.h>

namespace imoq {

// Copies a NUL-terminated string into a fixed buffer, truncating text that does not fit.
// Logs text that did not fit, so undersized buffers show up in the console.
inline void ReportTruncation(unsigned int size, const char* text)
{
    printf("imoq: text truncated to %u bytes: %.48s\n", size - 1, text);
}

template <unsigned int N> inline void CopyText(char (&dst)[N], const char* src)
{
    if (strlen(src) >= N) {
        ReportTruncation(N, src);
    }
    strncpy(dst, src, N - 1);
    dst[N - 1] = '\0';
}

// Appends to a NUL-terminated string in a fixed buffer, truncating text that does not fit.
template <unsigned int N> inline void AppendText(char (&dst)[N], const char* src)
{
    const unsigned int len = strlen(dst);
    if (len + strlen(src) >= N) {
        ReportTruncation(N, src);
    }
    if (len < N - 1) {
        strncpy(dst + len, src, N - 1 - len);
        dst[N - 1] = '\0';
    }
}

// sprintf into a fixed buffer, truncating output that does not fit.
template <unsigned int N, class... Args> inline int FormatText(char (&dst)[N], const char* fmt, Args... args)
{
    const int len = snprintf(dst, N, fmt, args...);
    if (len >= static_cast<int>(N)) {
        ReportTruncation(N, dst);
    }
    return len;
}

// Number of decimal digits in a non-negative value (at least 1).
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
