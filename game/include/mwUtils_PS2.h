#ifndef MWUTILS_PS2_H
#define MWUTILS_PS2_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ExceptionTableIndex {
    /* 0x0 */ char* function_address;
    /* 0x4 */ unsigned int function_size;
    /* 0x8 */ char* exception_table;
} ExceptionTableIndex; /* size 0xc */

// The typedef name is ours
typedef void (*StaticInitializer)(void);

// Linker symbols for the main program
extern StaticInitializer __static_init[];
extern StaticInitializer __static_init_end[];
extern ExceptionTableIndex __exception_table_start__[];
extern ExceptionTableIndex __exception_table_end__[];

void __initialize_cpp_rts(StaticInitializer* si_start, StaticInitializer* si_end, ExceptionTableIndex* et_start, ExceptionTableIndex* et_end);

void mwInit(void);
int mwBload(char* pFilePath, void* pAddress);
int mwLoadOverlay(char* pFilePath, void* pAddress);

#ifdef __cplusplus
}
#endif

#endif
