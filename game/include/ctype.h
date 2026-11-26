#ifndef CTYPE_H
#define CTYPE_H

#ifdef __cplusplus
extern "C" {
#endif

extern const char _ctype_[];
int tolower(int c);
int toupper(int c);

#ifdef __cplusplus
}
#endif

#define _U 01
#define _L 02
#define _N 04
#define _S 010
#define _P 020
#define _C 040
#define _X 0100
#define _B 0200
#define isupper(c) ((_ctype_ + 1)[(unsigned)(c)] & _U)
#define islower(c) ((_ctype_ + 1)[(unsigned)(c)] & _L)

#ifdef __GNUC__
#define tolower(c)                                                                                                                                                       \
    __extension__({                                                                                                                                                      \
        int __x = (c);                                                                                                                                                   \
        isupper(__x) ? (__x - 'A' + 'a') : __x;                                                                                                                          \
    })
#define toupper(c)                                                                                                                                                       \
    __extension__({                                                                                                                                                      \
        int __x = (c);                                                                                                                                                   \
        islower(__x) ? (__x - 'a' + 'A') : __x;                                                                                                                          \
    })
#endif

#endif
