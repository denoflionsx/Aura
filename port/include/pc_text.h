#pragma once

#include <stddef.h>

// Generated registries describe the native layout of the game's text tables.
struct PcTextTable {
    const char* name;
    void* address;
    size_t bytes;
    const char* type;         // "s" string pointers, "T:<struct>", "P:<struct>" pointers to them, a number code
    size_t rowBytes;   // a two-dimensional table's row, else 0
    const short* lengths;     // each string slot's literal length with its NUL, in memory order (-1: not a literal)
    int lengthCount;
};

// A struct type's fields as the PC build lays them out (offsetof): kind s string pointer, c char
// buffer, p other pointer, t struct (of type `type`), or a number code (b B h H i I q Q f d).
struct PcTextField {
    const char* name;
    size_t offset;
    char kind;
    int count;
    const char* type;
};

extern "C" void PC_TextRegisterType(const char* type, size_t size, const PcTextField* fields, int count);

struct PcTextTypeRegistrar {
    PcTextTypeRegistrar(const char* type, size_t size, const PcTextField* fields, int count)
    {
        PC_TextRegisterType(type, size, fields, count);
    }
};

extern "C" void PC_TextRegister(const char* unit, const PcTextTable* tables, int count);

struct PcTextRegistrar {
    PcTextRegistrar(const char* unit, const PcTextTable* tables, int count)
    {
        PC_TextRegister(unit, tables, count);
    }
};
