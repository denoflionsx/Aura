// Starting and stopping other processes: a dedicated server's hub runs its instances this way
// (docs/server.md, milestone 5).
#pragma once

#include <string>
#include <vector>

namespace spawn {

// Starts exe with args in folder dir (created if missing), with env ("NAME=value" each) added to
// this process's environment and its output (stdout and stderr) added to the end of the file log
// (empty: ours).
// It ends with this process. Returns a handle (0: it couldn't start).
long long start(const std::string& exe, const std::vector<std::string>& args, const std::string& dir, const std::vector<std::string>& env,
    const std::string& log);
// Whether it still runs; stopping it (it's killed).
bool running(long long handle);
void stop(long long handle);
// This executable's own path.
std::string self_exe();

} // namespace spawn
