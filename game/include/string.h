#ifndef STRING_H
#define STRING_H

#ifdef __cplusplus
extern "C" {
#endif

void* memchr(const void* s, int c, unsigned int n);
int memcmp(const void* a, const void* b, unsigned int n);
void* memset(void* dst, int c, unsigned int n);
void* memmove(void* dst, const void* src, unsigned int n);
void* memcpy(void* dst, const void* src, unsigned int n);
char* strcpy(char* dst, const char* src);
char* strncpy(char* dst, const char* src, unsigned int n);
char* strcat(const char* dst, const char* src);
char* strchr(const char* s, int c);
char* strstr(const char* s, const char* needle);
char* strtok(char* s, const char* separators);
char* strupr(char* s);
char* strlwr(char* s);
int strcmp(const char* a, const char* b);
int strncmp(const char* a, const char* b, unsigned int n);
unsigned int strlen(const char* s);

#ifdef __cplusplus
}
#endif

#endif
