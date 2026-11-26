#ifndef MSL_CONFIG_H
#define MSL_CONFIG_H

#ifndef _MSL_NO_EXCEPTIONS
#ifdef __MWERKS__
#if !__option(exceptions)
#define _MSL_NO_EXCEPTIONS
#endif
#elif !defined(__EXCEPTIONS)
#define _MSL_NO_EXCEPTIONS
#endif
#endif

#ifdef _MSL_NO_EXCEPTIONS
#include "stdio.h"
#include "stdlib.h"

namespace std {
inline void __msl_error(const char* message)
{
    fprintf(_impure_ptr->_stderr, message);
    abort();
}
}

#elif defined(__MWERKS__)
#if !__option(wchar_type)
// The exception declarations use wstring when wchar_t is disabled.
typedef unsigned short wchar_t;
#endif
#endif

#endif
