#ifndef NEWLIB_STRING_H
#define NEWLIB_STRING_H

#include "string.h"
#include "newlib_reent.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef __STRICT_ANSI__
char* strtok_r(char* string, const char* separators, char** last);
char* _strdup_r(struct _reent* ptr, const char* string);
#endif

#ifdef __cplusplus
}
#endif

#endif
