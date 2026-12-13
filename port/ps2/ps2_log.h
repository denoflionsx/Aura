// Logging for the PS2 replacement layer.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void ps2_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

#ifdef __cplusplus
}
#endif

#define PS2_UNIMPLEMENTED(name) \
    do { \
        [[maybe_unused]] static const bool reported = (ps2_log("[ps2] unimplemented: %s", name), true); \
    } while (0)
