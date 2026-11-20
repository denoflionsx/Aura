#ifndef LIBGCC_FP_H
#define LIBGCC_FP_H

typedef enum {
    CLASS_SNAN,
    CLASS_QNAN,
    CLASS_ZERO,
    CLASS_NUMBER,
    CLASS_INFINITY
} fp_class_type;

#ifdef FLOAT
typedef unsigned int fractype;
typedef unsigned short halffractype;
#else
typedef unsigned long long fractype;
typedef unsigned int halffractype;
#endif

typedef struct {
    fp_class_type class;
    unsigned int sign;
    int normal_exp;
    union {
        fractype ll;
        halffractype l[2];
    } fraction;
} fp_number_type;

static inline int isnan(fp_number_type* x)
{
    return x->class == CLASS_SNAN || x->class == CLASS_QNAN;
}

static inline int isinf(fp_number_type* x)
{
    return x->class == CLASS_INFINITY;
}

static inline int iszero(fp_number_type* x)
{
    return x->class == CLASS_ZERO;
}

#endif
