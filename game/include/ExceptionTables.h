#ifndef EXCEPTIONTABLES_H
#define EXCEPTIONTABLES_H

typedef struct ExceptionTableIndex {
    /* 0x0 */ char* function_address;
    /* 0x4 */ unsigned int function_size;
    /* 0x8 */ char* exception_table;
} ExceptionTableIndex; /* size 0xc */

typedef unsigned char exaction_type;
typedef char local_cond_type;
typedef char vbase_ctor_arg_type;

enum {
    EXACTION_ENDOFLIST = 0,
    EXACTION_BRANCH = 1,
    EXACTION_DESTROYLOCAL = 2,
    EXACTION_DESTROYLOCALCOND = 3,
    EXACTION_DESTROYLOCALPOINTER = 4,
    EXACTION_DESTROYLOCALARRAY = 5,
    EXACTION_DESTROYBASE = 6,
    EXACTION_DESTROYMEMBER = 7,
    EXACTION_DESTROYMEMBERCOND = 8,
    EXACTION_DESTROYMEMBERARRAY = 9,
    EXACTION_DELETEPOINTER = 10,
    EXACTION_DELETEPOINTERCOND = 11,
    EXACTION_CATCHBLOCK = 12,
    EXACTION_ACTIVECATCHBLOCK = 13,
    EXACTION_TERMINATE = 14,
    EXACTION_SPECIFICATION = 15,
    REGPTR = 0x20,
    REGCOND = 0x40,
    EXACTION_MASK = 31,
    EXACTION_ENDBIT = 0x80
};

#endif
