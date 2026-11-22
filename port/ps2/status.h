// What a long job (unpacking, packing, importing Blender edits) is doing, for the window's status
// box: the job runs on a worker thread while the main thread keeps the window responding and
// shows this (main.cpp: busy(), host::set_busy).
#pragma once

#include <cstddef>
#include <string>

namespace ps2 {

void status_set(const std::string& what);
// "stage: item (done of total)"
void status_progress(const std::string& stage, size_t done, size_t total, const std::string& item = "");
std::string status_get();

} // namespace ps2
