// Logging for the PS2 replacement layer.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void ps2_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
// Logs `name` the first time an unimplemented SDK function is reached.
void ps2_unimplemented(const char* name);

#ifdef __cplusplus
}
#endif

#define PS2_UNIMPLEMENTED(name) \
    do { \
        static int ps2_reported_; \
        if (!ps2_reported_) { \
            ps2_reported_ = 1; \
            ps2_unimplemented(name); \
        } \
    } while (0)

// Marks a hand-written definition of an SDK variable so tools/gen_sdk_stubs.py skips it.
#define PS2_DEFINES(name)
