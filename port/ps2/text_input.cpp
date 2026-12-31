#include "ps2/text_input.h"

#include "ps2/ps2_log.h"

#include <atomic>
#include <cstdlib>
#include <chrono>
#include <deque>
#include <mutex>

namespace ps2::text {

namespace {
std::atomic<long long> g_asked { -1000000 }; // when it was last asked for (ms)
std::atomic<long long> g_page_asked { -1000000 }; // ... for a page of text
std::atomic<bool> g_covered { false };
std::atomic<int> g_pad { 0 };
std::atomic<int> g_keyboard { -1 };
std::atomic<bool> g_moved { false };
std::mutex g_mutex;
std::deque<int> g_queue;

long long now_ms()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
} // namespace

bool wanted()
{
    return now_ms() - g_asked.load(std::memory_order_relaxed) < 250;
}

bool page()
{
    return now_ms() - g_page_asked.load(std::memory_order_relaxed) < 250;
}

void push(int c)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_queue.size() < (page() ? 1024u : 64u)) {
        g_queue.push_back(c);
    }
}

void clear()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_queue.clear();
}

void set_covered(bool covered)
{
    g_covered.store(covered, std::memory_order_relaxed);
}

void set_pad(int kind)
{
    g_pad.store(kind, std::memory_order_relaxed);
}

int take_keyboard()
{
    return g_keyboard.exchange(-1);
}

bool take_moved()
{
    return g_moved.exchange(false);
}

} // namespace ps2::text

extern "C" void imoq_text_moved(void)
{
    ps2::text::g_moved.store(true);
}

extern "C" void imoq_text_keyboard(int show)
{
    ps2::text::g_keyboard.store(show);
}

extern "C" int imoq_text_pad(void)
{
    return ps2::text::g_pad.load(std::memory_order_relaxed);
}

extern "C" int imoq_text_covered(void)
{
    return ps2::text::g_covered.load(std::memory_order_relaxed);
}

extern "C" void imoq_text_want(void)
{
    ps2::text::g_asked.store(ps2::text::now_ms(), std::memory_order_relaxed);
    // Testing without a keyboard: IMOQ_TEST_TYPE=text is typed the first time the game asks (a
    // '<' in it is Backspace).
    static bool typed;
    if (!typed) {
        typed = true;
        ps2_log("[text] the game's name entry takes typed text");
        if (const char* t = std::getenv("IMOQ_TEST_TYPE")) { // IMOQ_TEST_TYPE=text: typed into the first name entry ('<': Backspace), testing
            for (; *t; t++) {
                ps2::text::push(*t == '<' ? 8 : *t);
            }
        }
    }
}

extern "C" void imoq_text_want_page(void)
{
    ps2::text::g_page_asked.store(ps2::text::now_ms(), std::memory_order_relaxed);
    imoq_text_want();
}

extern "C" int imoq_text_take(void)
{
    std::lock_guard<std::mutex> lock(ps2::text::g_mutex);
    if (ps2::text::g_queue.empty()) {
        return 0;
    }
    int c = ps2::text::g_queue.front();
    ps2::text::g_queue.pop_front();
    return c;
}
