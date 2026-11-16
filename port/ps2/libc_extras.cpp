// newlib pieces the game uses that host C libraries lack.
#include <cctype>
#include <cstdio>

extern "C" {

// Non-standard newlib string functions (declared by port/include/string.h).
char* strupr(char* s)
{
    for (char* p = s; *p; p++) {
        *p = static_cast<char>(std::toupper(static_cast<unsigned char>(*p)));
    }
    return s;
}

char* strlwr(char* s)
{
    for (char* p = s; *p; p++) {
        *p = static_cast<char>(std::tolower(static_cast<unsigned char>(*p)));
    }
    return s;
}

// newlib's per-thread state. ungzip.cpp prints errors with
// fprintf(_impure_ptr->_stderr, ...), declaring only the stream fields, so the host's
// FILE pointers stand in for newlib's.
struct NewlibReent {
    int _errno;
    std::FILE* _stdin;
    std::FILE* _stdout;
    std::FILE* _stderr;
};

static NewlibReent g_reent = { 0, stdin, stdout, stderr };
NewlibReent* _impure_ptr = &g_reent;

} // extern "C"
