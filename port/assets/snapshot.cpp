// What an unpacked tree held when it was written (<tree>/.unpacked: each file's path, size and
// time), so the asset overlay can tell which files were edited since: one whose size or time
// differs, either way, or that's new. A file copied in keeps its own (often older) time, which a
// "newer than the unpack" test missed. Trees without the snapshot (unpacked before it, or by the
// decomp's tools) fall back to that test.
#include "assets/ccs.h"

#include "ps2/memory.h"

#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <unordered_map>

namespace fs = std::filesystem;

namespace assets {

namespace {

struct Seen {
    uint64_t size;
    long long time;
};
using Snapshot = std::unordered_map<std::string, Seen>; // relative path ('/') -> as unpacked

std::mutex g_mutex;
std::map<fs::path, std::shared_ptr<const Snapshot>> g_loaded; // (null: the tree has none)

long long time_of(const fs::directory_entry& e, std::error_code& ec)
{
    return static_cast<long long>(e.last_write_time(ec).time_since_epoch().count());
}

std::shared_ptr<const Snapshot> load(const fs::path& tree)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_loaded.find(tree);
    if (it != g_loaded.end()) {
        return it->second;
    }
    std::shared_ptr<Snapshot> snap;
    std::ifstream f(tree / ".unpacked", std::ios::binary);
    std::string line;
    if (f && std::getline(f, line) && line == "imoq-unpacked 1") {
        snap = std::make_shared<Snapshot>();
        while (std::getline(f, line)) {
            size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
            if (b == std::string::npos) {
                continue;
            }
            try {
                (*snap)[line.substr(0, a)] = { std::stoull(line.substr(a + 1, b - a - 1)), std::stoll(line.substr(b + 1)) };
            }
            catch (const std::exception&) {
                // (a damaged line: that file reads as edited)
            }
        }
    }
    g_loaded[tree] = snap;
    return snap;
}

} // namespace

bool tree_snapshot_write(const fs::path& tree)
{
    ps2::HostAllocScope host_alloc;
    std::error_code ec;
    std::ostringstream out;
    out << "imoq-unpacked 1\n";
    for (auto it = fs::recursive_directory_iterator(tree, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (it->is_directory(ec) && it->path().filename() == ".cache") {
            it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec) || (it.depth() == 0 && it->path().filename() == ".unpacked")) {
            continue;
        }
        std::error_code fec;
        uint64_t size = it->file_size(fec);
        long long time = time_of(*it, fec);
        out << it->path().lexically_relative(tree).generic_u8string() << '\t' << size << '\t' << time << '\n';
    }
    if (ec) {
        return false;
    }
    fs::path tmp = tree / ".unpacked.tmp";
    {
        std::ofstream f(tmp, std::ios::binary);
        f << out.str();
        if (!f) {
            fs::remove(tmp, ec);
            return false;
        }
    }
    fs::rename(tmp, tree / ".unpacked", ec);
    std::lock_guard<std::mutex> lock(g_mutex);
    g_loaded.erase(tree);
    return !ec;
}

bool tree_edited(const fs::path& tree, const fs::path& path, fs::file_time_type unpacked_at)
{
    std::shared_ptr<const Snapshot> snap = load(tree);
    std::error_code ec;
    auto edited = [&](const fs::directory_entry& e) {
        if (!snap) {
            return e.last_write_time(ec) > unpacked_at;
        }
        auto it = snap->find(e.path().lexically_relative(tree).generic_u8string());
        std::error_code fec;
        return it == snap->end() || it->second.size != e.file_size(fec) || it->second.time != time_of(e, fec);
    };
    fs::directory_entry top(path, ec);
    if (top.is_directory(ec)) {
        for (auto it = fs::recursive_directory_iterator(path, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (it->is_regular_file(ec) && edited(*it)) {
                return true;
            }
        }
        return false;
    }
    return top.is_regular_file(ec) && edited(top);
}

} // namespace assets
