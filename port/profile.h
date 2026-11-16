// Sampling profiler (port/profile.cpp); a no-op off Linux x86-64.
#pragma once

void profile_start();
void profile_stop(const char* path);

// Wall-clock stack samples of one host thread (blocked time included), every 1 ms.
void profile_wall_start(unsigned long thread);
void profile_wall_stop(const char* path);
