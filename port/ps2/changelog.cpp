// The online changelog as board posts: see changelog.h.
#include "ps2/changelog.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

extern const char* const imoq_changelog_text; // generated from docs/changelog.md (CMakeLists.txt)

namespace {

const char* kReadFile = "imoq_changelog.txt"; // next to the game, as imoq_bbs.txt
const char* kVersionFile = "version.txt";     // the package's (tools/package.py; the updater rewrites it)

struct Post {
    std::string title, body;
    int section = 0; // the "## " section it is (part of), 0 the newest
    bool read = false;
};

// A post's read mark: its text (FNV-1a), so a section renamed ("Latest" dated) keeps it.
std::string text_key(const std::string& body)
{
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : body) {
        h = (h ^ c) * 1099511628211ull;
    }
    char buf[24];
    std::snprintf(buf, sizeof buf, "%016llx", (unsigned long long)h);
    return buf;
}

std::mutex g_mutex;
bool g_loaded;
std::vector<Post> g_posts;
std::string g_stamp;

// How many board lines text takes: net_bbs.cpp's lay_out, wrapping at a space past half a line.
int board_lines(const std::string& line)
{
    const int w = IMOQ_CHANGELOG_WIDTH;
    int lines = 0;
    size_t p = 0, len = line.size();
    do {
        size_t take = len - p;
        if (take > (size_t)w) {
            take = w;
            for (int k = w; k > w / 2; k--) {
                if (line[p + k] == ' ') {
                    take = k;
                    break;
                }
            }
        }
        lines++;
        p += take;
        if (p < len && line[p] == ' ') {
            p++;
        }
    } while (p < len);
    return lines;
}

std::string trim(std::string s)
{
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ')) {
        s.pop_back();
    }
    size_t i = s.find_first_not_of(' ');
    return i == std::string::npos ? std::string() : s.substr(i);
}

// The posts: each "## " section, its lines (blank ones kept between paragraphs), split into posts
// of the board's lines at line boundaries. The text before the first section is the file's notes.
void parse()
{
    std::istringstream in(imoq_changelog_text);
    std::string line, title;
    std::vector<std::string> lines;
    int section = -1;
    auto flush = [&]() {
        while (!lines.empty() && lines.back().empty()) {
            lines.pop_back();
        }
        if (title.empty() || lines.empty()) {
            lines.clear();
            return;
        }
        int part = 0, used = 0;
        section++;
        Post post;
        post.section = section;
        for (const std::string& l : lines) {
            int n = board_lines(l);
            if (used && used + n > IMOQ_CHANGELOG_LINES) {
                g_posts.push_back(post);
                post = Post();
                post.section = section;
                used = 0;
            }
            if (!used && l.empty()) {
                continue; // a post doesn't start with a blank line
            }
            if (!used) {
                part++;
                post.title = part == 1 ? title : title + " (" + std::to_string(part) + ")";
            }
            post.body += (post.body.empty() ? "" : "\n") + l;
            used += n;
        }
        if (used) {
            g_posts.push_back(post);
        }
        lines.clear();
    };
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.rfind("## ", 0) == 0) {
            flush();
            title = trim(line.substr(3)).substr(0, 31);
            continue;
        }
        if (!title.empty()) {
            lines.push_back(line);
        }
    }
    flush();
}

// This changelog and the installed package: an update changes one or both.
std::string stamp()
{
    uint64_t h = 1469598103934665603ull; // FNV-1a
    for (const char* p = imoq_changelog_text; *p; p++) {
        h = (h ^ (unsigned char)*p) * 1099511628211ull;
    }
    std::ifstream v(kVersionFile);
    std::string version;
    std::getline(v, version);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%016llx", (unsigned long long)h);
    return trim(std::string(buf) + " " + trim(version)); // trimmed as it is read back
}

void save()
{
    std::FILE* f = std::fopen(kReadFile, "w");
    if (!f) {
        return;
    }
    std::fprintf(f, "# The changelog posts read on the board, by their text (a new build shows the newest section as new again)\nstamp %s\n",
        g_stamp.c_str());
    for (size_t i = 0; i < g_posts.size(); i++) {
        if (g_posts[i].read) {
            std::fprintf(f, "read %s\n", text_key(g_posts[i].body).c_str());
        }
    }
    std::fclose(f);
}

void load()
{
    if (g_loaded) {
        return;
    }
    g_loaded = true;
    parse();
    g_stamp = stamp();
    std::ifstream in(kReadFile);
    std::string line;
    bool same = false;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.rfind("stamp ", 0) == 0) {
            same = line.substr(6) == g_stamp;
        }
        else if (line.rfind("read ", 0) == 0) {
            std::string key = line.substr(5);
            for (Post& p : g_posts) {
                if (key == text_key(p.body) || key == p.title) { // a title: marks from before the text keys
                    p.read = true;
                }
            }
        }
    }
    // A new build or changelog: its newest section is new again (a section whose text changed has
    // no mark already).
    if (!same) {
        for (Post& p : g_posts) {
            if (p.section == 0) {
                p.read = false;
            }
        }
    }
}

} // namespace

extern "C" int imoq_changelog_count(void)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    load();
    return (int)g_posts.size();
}

extern "C" int imoq_changelog_get(int i, char* title, int tsize, char* body, int bsize, int* read)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    load();
    if (i < 0 || i >= (int)g_posts.size()) {
        return 0;
    }
    std::snprintf(title, tsize, "%s", g_posts[i].title.c_str());
    std::snprintf(body, bsize, "%s", g_posts[i].body.c_str());
    *read = g_posts[i].read ? 1 : 0;
    return 1;
}

extern "C" void imoq_changelog_read(int i)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    load();
    if (i >= 0 && i < (int)g_posts.size() && !g_posts[i].read) {
        g_posts[i].read = true;
        save();
    }
}
