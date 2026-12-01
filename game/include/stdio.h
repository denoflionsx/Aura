#ifndef STDIO_H
#define STDIO_H

#define BUFSIZ 1024
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

#include "newlib_reent.h"

#define stdin (_REENT->_stdin)
#define stdout (_REENT->_stdout)
#define stderr (_REENT->_stderr)

#ifdef __cplusplus
extern "C" {
#endif

int fflush(struct __sFILE* fp);
int fprintf(struct __sFILE* fp, const char* fmt, ...);
int sprintf(char* buf, const char* fmt, ...);
int snprintf(char* buf, unsigned int size, const char* fmt, ...);
int printf(const char* fmt, ...);

#ifdef __cplusplus
}
#endif

#endif
