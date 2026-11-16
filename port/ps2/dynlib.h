// Run-time loading of the port's optional libraries (the GS backend, the movie decoder), from
// the executable's directory.
#pragma once

#include <string>

namespace ps2 {

// `base` without prefix or extension ("parallel_gs" -> parallel_gs.dll / libparallel_gs.so).
// Returns null when the library is missing or fails to load.
void* dynlib_open(const char* base);
void* dynlib_symbol(void* lib, const char* name);
// The executable's directory, with a trailing separator ("" if unknown).
std::string exe_dir();
// The file name dynlib_open looks for (for messages).
const char* dynlib_file(const char* base);

} // namespace ps2
