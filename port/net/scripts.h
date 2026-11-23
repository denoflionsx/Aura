// Server scripting (docs/server-scripting.md): a dedicated server's Lua scripts, from
// server-content/*.lua, in a sandboxed state of its own per process.
#pragma once

#include <filesystem>
#include <functional>
#include <string>

namespace scripts {

// Whether Lua is built in (the third_party/lua submodule).
bool available();

// Loads every *.lua of `dir` in name order into a new state; `role` is what server.role() gives
// ("own", "hub", "instance"). Errors are logged; the scripts that load run.
void start(const std::filesystem::path& dir, const std::string& role);
void stop();

// From any thread: load them all again at the next frame(); run a line of Lua there (the
// console: an administrator's), its result or error to the log.
void request_reload();
void request_eval(const std::string& code);

// Each frame of the thread that runs them (the game thread): timers due, a reload or lines asked
// for. Does nothing before start().
void frame();

// The server's console (its standard input: "reload", "lua CODE", "help"), read on a thread of
// its own. Not for an instance: it shares its hub's input.
void start_console();

// --scripts-selftest: the sandbox's rules checked (what scripts can't reach, the instruction
// budget, the memory cap, errors kept to their call, timers, reloads); the count of failures.
int selftest();

// Where players' data (player.data) is kept: <dir>/players/<name>.json. Before start().
void set_data_dir(const std::filesystem::path& dir);

// An instance's enemy died (port/game/net_enemies.cpp): on("kill") at the next frame().
void queue_kill(int kind, int peer, const float* pos);

// Tests: where log lines go instead of the log (null: the log).
void set_log_sink(std::function<void(const std::string&)> sink);

} // namespace scripts
