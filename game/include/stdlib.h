#ifndef STDLIB_H
#define STDLIB_H

#define RAND_MAX 0x7FFFFFFF

#ifdef __cplusplus
extern "C" {
#endif
int abs(int n);
int rand(void);
void srand(unsigned int seed);
void abort(void) __attribute__((noreturn));
void* malloc(unsigned int nbytes);
void free(void* aptr);
#ifdef __cplusplus
}
#endif

#endif
