// See looks.h.
#include "net/looks.h"
#include "net/online.h"
#include "include/pc_loc.h"

#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#ifdef IMOQ_HAVE_ASSETS
#include "assets/elf.h"
#include "assets/looks.h"
#include "assets/mod_bodies.h"
#include "ps2/cdvd.h"
#endif

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <memory>
#include <mutex>
#include <thread>

namespace online::looks {

namespace {

using Sha = std::array<uint8_t, 20>;
using Bytes = std::vector<uint8_t>;

enum : uint8_t { kOffer = 1, kRequest = 2, kData = 3 };
constexpr size_t kChunk = 1000;          // a DATA message's bytes (net::kMaxMessage holds 1024)
constexpr uint8_t kNpcLook = 4;          // a server's script NPC's body look (key: its number; blob: the body, then a body look's)
constexpr size_t kNpcLooks = 24;         // a server's NPC looks, at most
constexpr uint8_t kPortrait = 5;         // assets::looks::kPortrait: a mod body's own portrait
constexpr size_t kMaxItems = 4 + kNpcLooks; // in an offer (2 + 28 * 26 bytes: within a message)
constexpr size_t kWindow = 32;           // chunks asked for and not yet come, per transfer
constexpr int kReaskMs = 1000;           // a chunk asked for this long ago is asked for again (chunks go unreliably)
constexpr size_t kServePerTick = 48;     // chunks we send each pump tick (50 ms), at most
constexpr size_t kServeQueueMax = 4096;  // requests waiting to be served, at most
constexpr size_t kPeerBytes = 64u << 20; // what one player's looks may take here (fetched blobs)
constexpr size_t kHeldBytes = 256u << 20; // the built files kept for this run, at most
constexpr size_t kFetchBytes = 128u << 20; // all players' looks on their way here, at most
constexpr size_t kServePerPeer = 4 * kWindow; // chunks one player may have waiting to be sent
constexpr int64_t kUnusedMs = 5 * 60 * 1000; // a built look no player uses is dropped after this

int64_t unused_ms() // (IMOQ_LOOKS_UNUSED_MS: testing)
{
    static const int64_t v = [] {
        const char* e = std::getenv("IMOQ_LOOKS_UNUSED_MS");
        return e && *e ? std::max<int64_t>(0, std::atoll(e)) : kUnusedMs;
    }();
    return v;
}

int64_t now_ms()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

#ifdef IMOQ_HAVE_ASSETS
using assets::looks::Kind;
using assets::looks::kMaxBlob;
#else
using Kind = uint8_t;
#endif

bool kind_ok(uint8_t k)
{
    return k >= 1 && k <= 5;
}

struct OfferItem {
    uint8_t kind = 0, key = 0;
    uint32_t size = 0;
    Sha sha {};
};

struct Fetch {
    enum State { Fetching, Building, Ready, Refused } state = Fetching;
    OfferItem item;
    Bytes data;
    std::vector<uint8_t> have;
    size_t have_n = 0;
    std::map<uint32_t, int64_t> asked; // chunk -> when
    uint32_t next = 0;                 // where to look for chunks not asked for
    std::string what, why;
    std::string use;                   // Ready: the stream name (a body) or the game's path (a voice)
    bool holds = false;                // Ready: counted among its built look's users (g_built)
};

struct Peer {
    bool has_offer = false;
    std::vector<OfferItem> offer;
    std::set<uint8_t> npc_want; // a server: its NPC looks this game's avatars wear (npc_look_name)
    int body = -1;
    std::map<int, Fetch> fetch; // by kind * 32 + key
};

struct Serve {
    uint8_t peer;
    Sha sha;
    uint32_t first, count;
};

std::mutex g_m;
bool g_send = true, g_receive = true;
uint32_t g_epoch = 1;           // a session's; a build finishing after its session ended is dropped
std::map<uint8_t, Peer> g_peers;
std::deque<Serve> g_serve;
int g_english = -1;            // the voices' language (1 English), -1 until a save says
std::atomic<int> g_serial { 0 }; // each built file's name is its own (a scene may still hold an older one)
size_t g_held = 0;

// Built looks, by what they were built from: shared by every player offering the same (a rejoin,
// two players with one mod), dropped once none has used one for kUnusedMs (a scene that loaded it
// is long over), or sooner, oldest first, when a new one needs the room.
struct BuiltKey {
    Sha sha;
    uint8_t kind, key;
    bool operator<(const BuiltKey& o) const
    {
        return sha != o.sha ? sha < o.sha : kind != o.kind ? kind < o.kind : key < o.key;
    }
};
struct Built {
    std::string path; // the session file (cdvd_session_put)
    std::string use, what;
    bool own_colours = false; // a mod's new body: not recoloured (assets::looks::keeps_colours)
    int portrait_id = 0;      // a portrait: its number here, never used again, and the picture
#ifdef IMOQ_HAVE_ASSETS
    std::shared_ptr<const assets::BodyPortrait> portrait;
#endif
    size_t bytes = 0;
    int users = 0;
    int64_t unused_since = 0;
};
std::map<BuiltKey, Built> g_built;

BuiltKey built_key(const OfferItem& it)
{
    return { it.sha, it.kind, it.key };
}

void hold(Fetch& f, Built& b)
{
    f.state = Fetch::Ready;
    f.use = b.use;
    f.what = b.what;
    f.holds = true;
    b.users++;
}

// Before a fetch is forgotten: its built look has one user fewer.
void release(Fetch& f)
{
    if (!f.holds) {
        return;
    }
    f.holds = false;
    auto b = g_built.find(built_key(f.item));
    if (b != g_built.end() && --b->second.users <= 0) {
        b->second.users = 0;
        b->second.unused_since = now_ms();
    }
}

void release_all(Peer& p)
{
    for (auto& [slot, f] : p.fetch) {
        release(f);
    }
}

void drop(std::map<BuiltKey, Built>::iterator b)
{
#ifdef IMOQ_HAVE_ASSETS
    if (b->second.portrait) {
        assets::portrait_drop(*b->second.portrait);
    }
    else {
        ps2::cdvd_session_drop(b->second.path);
    }
#endif
    g_held -= std::min(g_held, b->second.bytes);
    g_built.erase(b);
}

// Unused looks out, oldest first, until `need` more bytes fit (0: only those unused long enough).
void sweep(size_t need)
{
    int64_t t = now_ms();
    for (;;) {
        auto oldest = g_built.end();
        for (auto b = g_built.begin(); b != g_built.end(); ++b) {
            if (b->second.users == 0 && (oldest == g_built.end() || b->second.unused_since < oldest->second.unused_since)) {
                oldest = b;
            }
        }
        if (oldest == g_built.end()) {
            return;
        }
        bool stale = t - oldest->second.unused_since >= unused_ms();
        if (!stale && (need == 0 || g_held + need <= kHeldBytes)) {
            return;
        }
        ps2_log("[looks] dropped a look no player uses (%zu KB)", (oldest->second.bytes + 1023) / 1024);
        drop(oldest);
    }
}

// Ours.
int g_self_body = -1, g_offer_body = -1;
bool g_offer_ready = false, g_offer_dirty = false;
std::vector<OfferItem> g_own;
std::map<Sha, Bytes> g_own_blobs;
std::vector<std::string> g_own_what, g_notes;
// A server's: its script NPCs' looks (set_npc_look), offered beside ours.
std::vector<OfferItem> g_npc_own;
std::map<Sha, Bytes> g_npc_blobs;

const Bytes* own_blob(const Sha& sha)
{
    auto b = g_own_blobs.find(sha);
    if (b != g_own_blobs.end()) {
        return &b->second;
    }
    auto n = g_npc_blobs.find(sha);
    return n != g_npc_blobs.end() ? &n->second : nullptr;
}

// One worker: our offer worked out, fetched looks built (each takes a moment: never on the pump).
std::mutex g_jobs_m;
std::condition_variable g_jobs_cv;
std::deque<std::function<void()>> g_jobs;
bool g_worker = false;

void post(std::function<void()> job)
{
    std::lock_guard<std::mutex> lock(g_jobs_m);
    g_jobs.push_back(std::move(job));
    if (!g_worker) {
        g_worker = true;
        std::thread([] {
            ps2::HostAllocScope host;
            for (;;) {
                std::function<void()> j;
                {
                    std::unique_lock<std::mutex> lock(g_jobs_m);
                    g_jobs_cv.wait(lock, [] { return !g_jobs.empty(); });
                    j = std::move(g_jobs.front());
                    g_jobs.pop_front();
                }
                j();
            }
        }).detach(); // (lives as long as the game: jobs are short)
    }
    g_jobs_cv.notify_one();
}

Sha sha_of(const Bytes& b)
{
    Sha s {};
#ifdef IMOQ_HAVE_ASSETS
    std::string h = assets::sha1_hex(b.data(), b.size());
    for (size_t i = 0; i < 20 && i * 2 + 1 < h.size(); i++) {
        s[i] = static_cast<uint8_t>(std::stoi(h.substr(i * 2, 2), nullptr, 16));
    }
#else
    (void)b;
#endif
    return s;
}

void put32(Bytes& o, uint32_t v)
{
    for (int k = 0; k < 4; k++) {
        o.push_back(static_cast<uint8_t>(v >> (8 * k)));
    }
}
uint32_t get32(const Bytes& d, size_t at)
{
    return d[at] | d[at + 1] << 8 | d[at + 2] << 16 | static_cast<uint32_t>(d[at + 3]) << 24;
}

Bytes offer_message()
{
    std::vector<OfferItem> all = g_own;
    all.insert(all.end(), g_npc_own.begin(), g_npc_own.end());
    Bytes m = { kOffer, static_cast<uint8_t>(g_send ? all.size() : 0) };
    if (g_send) {
        for (const OfferItem& it : all) {
            m.push_back(it.kind);
            m.push_back(it.key);
            put32(m, it.size);
            m.insert(m.end(), it.sha.begin(), it.sha.end());
        }
    }
    return m;
}

PC_LocText kind_word(uint8_t k) // (.text in the log; PC_LocUiText where it's shown)
{
    switch (k) {
    case 1:
        return TRN("looks.body", "body");
    case 2:
        return TRN("looks.japanese_voice", "Japanese voice");
    case 3:
        return TRN("looks.english_voice", "English voice");
    case kPortrait:
        return TRN("looks.portrait", "portrait");
    default:
        return TRN("looks.npc", "NPC");
    }
}

size_t peer_bytes(const Peer& p)
{
    size_t n = 0;
    for (const auto& [k, f] : p.fetch) {
        n += f.item.size;
    }
    return n;
}

// The offered item a player's game should use from p now, or null.
const OfferItem* wanted(const Peer& p, uint8_t kind)
{
    if (p.body < 0) {
        return nullptr;
    }
    for (const OfferItem& it : p.offer) {
        if (it.kind == kind && it.key == p.body) {
            return &it;
        }
    }
    return nullptr;
}

// p's finished look of this kind for this body, while they still offer it, or null. (A mod's body
// and the game's own that it stands in for are the same body here: only the offer tells them apart.)
const Fetch* in_use(const Peer& p, uint8_t kind, int key)
{
    auto f = p.fetch.find(kind * 32 + key);
    if (f == p.fetch.end() || f->second.state != Fetch::Ready) {
        return nullptr;
    }
    for (const OfferItem& it : p.offer) {
        if (it.kind == kind && it.key == key && it.sha == f->second.item.sha) {
            return &f->second;
        }
    }
    return nullptr;
}

void ask(net::Session* s, uint8_t peer, Fetch& f, int64_t t)
{
    size_t chunks = (f.item.size + kChunk - 1) / kChunk;
    for (auto it = f.asked.begin(); it != f.asked.end();) {
        it = t - it->second >= kReaskMs ? f.asked.erase(it) : std::next(it); // (lost on the way, or the sender's queue was full)
    }
    if (f.asked.empty() && f.next >= chunks) {
        f.next = 0; // (another pass for what's still missing)
    }
    while (f.asked.size() < kWindow && f.next < chunks) {
        while (f.next < chunks && (f.have[f.next] || f.asked.count(f.next))) {
            f.next++;
        }
        if (f.next >= chunks) {
            break;
        }
        uint32_t first = f.next, count = 0;
        while (f.next < chunks && !f.have[f.next] && !f.asked.count(f.next) && f.asked.size() < kWindow) {
            f.asked[f.next++] = t;
            count++;
        }
        Bytes m = { kRequest };
        m.insert(m.end(), f.item.sha.begin(), f.item.sha.end());
        put32(m, first);
        m.push_back(static_cast<uint8_t>(count));
        m.push_back(static_cast<uint8_t>(count >> 8));
        s->send(peer, kChannel, m.data(), m.size(), true);
    }
}

void build_later(uint8_t peer, int slot, Fetch& f)
{
    f.state = Fetch::Building;
    uint32_t epoch = g_epoch;
    OfferItem item = f.item;
    auto blob = std::make_shared<Bytes>(std::move(f.data));
    f.data.clear();
    f.data.shrink_to_fit();
    f.have.clear();
    f.have.shrink_to_fit();
    post([=] {
#ifdef IMOQ_HAVE_ASSETS
        std::string why;
        Bytes built;
        std::string use, what;
        bool own_colours = false;
        bool ok = sha_of(*blob) == item.sha;
        if (!ok) {
            why = TR("looks.it_didnt_arrive_whole", "it didn't arrive whole");
        }
        int serial = ++g_serial;
        Kind kind = static_cast<Kind>(item.kind);
        int key = item.key;
        Bytes body_blob;
        const Bytes* use_blob = blob.get();
        if (ok && item.kind == kNpcLook) { // (an NPC's: a body look on the body its first byte names)
            ok = blob->size() > 1 && (*blob)[0] < assets::looks::kBodies;
            why = ok ? "" : TR("looks.not_a_bodys_look", "not a body's look");
            if (ok) {
                kind = assets::looks::kBody;
                key = (*blob)[0];
                body_blob.assign(blob->begin() + 1, blob->end());
                use_blob = &body_blob;
            }
        }
        // A portrait: a picture, not a file the game loads (dropped again below when it isn't kept).
        std::shared_ptr<const assets::BodyPortrait> portrait;
        struct Unkept {
            std::shared_ptr<const assets::BodyPortrait>& p;
            ~Unkept()
            {
                if (p) {
                    assets::portrait_drop(*p);
                }
            }
        } unkept { portrait };
        size_t size = 0;
        if (ok && item.kind == kPortrait) {
            portrait = assets::looks::build_portrait(key, *use_blob, &why);
            ok = portrait != nullptr;
            size = ok ? portrait->large->size() * 4 + portrait->indices.size() : 0;
        }
        else if (ok) {
            built = assets::looks::build(kind, key, serial, *use_blob, &why);
            ok = !built.empty();
            what = assets::looks::describe(kind, *use_blob);
            own_colours = assets::looks::keeps_colours(kind, *use_blob);
            size = built.size();
        }
        std::lock_guard<std::mutex> lock(g_m);
        if (epoch != g_epoch) {
            return;
        }
        auto p = g_peers.find(peer);
        if (p == g_peers.end()) {
            return;
        }
        auto fit = p->second.fetch.find(slot);
        if (fit == p->second.fetch.end() || fit->second.item.sha != item.sha || fit->second.state != Fetch::Building) {
            return;
        }
        Fetch& g = fit->second;
        auto same = g_built.find(built_key(item));
        if (same != g_built.end()) { // (built meanwhile for another player: that one is used)
            hold(g, same->second);
            return;
        }
        if (ok && g_held + size > kHeldBytes) {
            sweep(size);
        }
        if (ok && g_held + size > kHeldBytes) {
            ok = false;
            why = TR("looks.this_game_holds_as_many_looks", "this game holds as many looks as it keeps for now");
        }
        if (!ok) {
            g.state = Fetch::Refused;
            g.why = why;
            ps2_log("[looks] player %d's %s look refused: %s", peer, kind_word(item.kind).text, why.c_str());
            return;
        }
        // Kept while a player uses it and a while after (g_built): a scene may hold (and later load
        // again) the file by its name.
        Built b;
        b.bytes = size;
        if (portrait) {
            b.portrait_id = serial;
            b.portrait = std::move(portrait);
            g_held += size;
            hold(g, g_built.emplace(built_key(item), b).first->second);
            ps2_log("[looks] player %d's portrait in use (%d)", peer, serial);
            return;
        }
        b.path = assets::looks::session_path(serial, kind, key);
        b.use = kind == assets::looks::kBody ? assets::looks::body_stream_name(serial, key) : assets::looks::voice_disc_path(serial, kind, key);
        b.what = what;
        b.own_colours = own_colours;
        g_held += built.size();
        ps2::cdvd_session_put(b.path, std::make_shared<Bytes>(std::move(built)));
        hold(g, g_built.emplace(built_key(item), b).first->second);
        ps2_log("[looks] player %d's %s look in use (%s): %s", peer, kind_word(item.kind).text, what.c_str(), g.use.c_str());
#else
        (void)peer;
        (void)slot;
        (void)epoch;
#endif
    });
}

void compute_offer(int body)
{
    post([body] {
#ifdef IMOQ_HAVE_ASSETS
        std::vector<std::string> notes;
        std::vector<assets::looks::Item> items = assets::looks::offer(body, &notes);
        std::lock_guard<std::mutex> lock(g_m);
        if (body != g_self_body) {
            return; // (changed again meanwhile: its own job follows)
        }
        g_own.clear();
        g_own_blobs.clear();
        g_own_what.clear();
        for (const assets::looks::Item& it : items) {
            OfferItem o;
            o.kind = it.kind;
            o.key = it.key;
            o.size = static_cast<uint32_t>(it.blob.size());
            o.sha = sha_of(it.blob);
            g_own.push_back(o);
            g_own_blobs[o.sha] = it.blob;
            g_own_what.push_back(PC_LocFormat(TR("looks.kb", "{0}: {1} ({2} KB)"), { PC_LocUiText(kind_word(it.kind)), it.what, std::to_string((it.blob.size() + 1023) / 1024) }));
            ps2_log("[looks] we offer our %s look: %s, %zu KB", kind_word(it.kind).text, it.what.c_str(), (it.blob.size() + 1023) / 1024);
        }
        g_notes = notes;
        for (const std::string& n : notes) {
            ps2_log("[looks] %s", n.c_str());
        }
        g_offer_body = body;
        g_offer_ready = true;
        g_offer_dirty = true;
#else
        (void)body;
#endif
    });
}

} // namespace

void set_mode(bool send, bool receive)
{
    std::lock_guard<std::mutex> lock(g_m);
    g_send = send;
    g_receive = receive;
}

void on_joined(net::Session* s, uint8_t peer)
{
    std::lock_guard<std::mutex> lock(g_m);
    g_peers[peer];
    if (g_offer_ready || !g_npc_own.empty()) { // (a server's NPC looks, with or without a look of its own)
        Bytes m = offer_message();
        s->send(peer, kChannel, m.data(), m.size(), true);
    }
}

void on_left(uint8_t peer)
{
    std::lock_guard<std::mutex> lock(g_m);
    auto p = g_peers.find(peer);
    if (p != g_peers.end()) {
        release_all(p->second);
        g_peers.erase(p);
    }
    for (auto it = g_serve.begin(); it != g_serve.end();) {
        it = it->peer == peer ? g_serve.erase(it) : std::next(it);
    }
}

void set_body(uint8_t peer, int body)
{
    std::lock_guard<std::mutex> lock(g_m);
    g_peers[peer].body = body >= 0 && body < 18 ? body : -1;
}

void on_message(net::Session* s, const net::Event& e)
{
    (void)s;
    const Bytes& d = e.data;
    if (d.empty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_m);
    if (d[0] == kOffer && d.size() >= 2) {
        size_t n = d[1];
        if (n > kMaxItems || d.size() != 2 + n * 26) {
            return;
        }
        Peer& p = g_peers[e.peer];
        p.has_offer = true;
        p.offer.clear();
        for (size_t i = 0; i < n; i++) {
            size_t at = 2 + i * 26;
            OfferItem it;
            it.kind = d[at];
            it.key = d[at + 1];
            it.size = get32(d, at + 2);
            std::memcpy(it.sha.data(), &d[at + 6], 20);
#ifdef IMOQ_HAVE_ASSETS
            if (!kind_ok(it.kind) || it.size == 0
                || (it.kind == kNpcLook ? it.key >= kNpcLooks || it.size > kMaxBlob[1] + 1 : it.key >= 18 || it.size > kMaxBlob[it.kind])) {
                continue; // (not something this game takes)
            }
#endif
            p.offer.push_back(it);
        }
        ps2_log("[looks] player %d offers %zu look%s", e.peer, p.offer.size(), p.offer.size() == 1 ? "" : "s");
        return;
    }
    if (d[0] == kRequest && d.size() == 1 + 20 + 4 + 2) {
        if (!g_send || g_serve.size() >= kServeQueueMax) {
            return; // (they ask again)
        }
        Serve r;
        r.peer = e.peer;
        std::memcpy(r.sha.data(), &d[1], 20);
        r.first = get32(d, 21);
        r.count = d[25] | d[26] << 8;
        const Bytes* blob = own_blob(r.sha);
        if (!blob || r.count == 0 || r.count > kWindow) {
            return;
        }
        size_t waiting = 0;
        for (const Serve& q : g_serve) {
            waiting += q.peer == e.peer ? q.count : 0;
        }
        if (waiting + r.count > kServePerPeer) {
            return; // (asking faster than a receiver's window: they ask again for what's missing)
        }
        size_t chunks = (blob->size() + kChunk - 1) / kChunk;
        if (r.first >= chunks || r.count > chunks - r.first) {
            return;
        }
        g_serve.push_back(r);
        return;
    }
    if (d[0] == kData && d.size() > 1 + 8 + 4) {
        auto p = g_peers.find(e.peer);
        if (p == g_peers.end()) {
            return;
        }
        uint32_t index = get32(d, 9);
        for (auto& [slot, f] : p->second.fetch) {
            if (f.state != Fetch::Fetching || std::memcmp(f.item.sha.data(), &d[1], 8) != 0) {
                continue;
            }
            size_t chunks = (f.item.size + kChunk - 1) / kChunk;
            size_t from = static_cast<size_t>(index) * kChunk;
            size_t len = d.size() - 13;
            if (index >= chunks || len != std::min(kChunk, f.item.size - from) || f.have[index]) {
                return;
            }
            std::memcpy(&f.data[from], &d[13], len);
            f.have[index] = 1;
            f.have_n++;
            f.asked.erase(index);
            if (f.have_n == chunks) {
                build_later(e.peer, slot, f);
            }
            return;
        }
    }
}

void tick(net::Session* s)
{
    std::lock_guard<std::mutex> lock(g_m);
    if (g_offer_dirty) {
        g_offer_dirty = false;
        Bytes m = offer_message();
        s->send(net::kBroadcast, kChannel, m.data(), m.size(), true);
    }
    // Serve what was asked for, a few chunks a tick.
    for (size_t sent = 0; sent < kServePerTick && !g_serve.empty();) {
        Serve& r = g_serve.front();
        const Bytes* blob = own_blob(r.sha);
        if (!blob || !r.count) {
            g_serve.pop_front();
            continue;
        }
        size_t from = static_cast<size_t>(r.first) * kChunk;
        size_t len = std::min(kChunk, blob->size() - from);
        Bytes m = { kData };
        m.insert(m.end(), r.sha.begin(), r.sha.begin() + 8);
        put32(m, r.first);
        m.insert(m.end(), blob->begin() + static_cast<long>(from), blob->begin() + static_cast<long>(from + len));
        // (unreliably: a lost chunk is asked for again, and the game's ordered messages never
        // wait behind a transfer)
        s->send(r.peer, kChannel, m.data(), m.size(), false);
        sent++;
        r.first++;
        if (!--r.count) {
            g_serve.pop_front();
        }
    }
    static int64_t swept;
    if (now_ms() - swept > std::min<int64_t>(10000, unused_ms())) {
        swept = now_ms();
        sweep(0);
    }
    if (!g_receive) {
        return;
    }
    // Fetch what each player's game should look and sound like here now.
    int64_t t = now_ms();
    for (auto& [peer, p] : g_peers) {
        // What this game wants of theirs: their body's look and its voice (a player), the looks
        // our avatars of their script NPCs wear (a server).
        std::vector<std::pair<int, const OfferItem*>> wants;
        for (uint8_t kind : { uint8_t(1), uint8_t(kPortrait), uint8_t(g_english == 1 ? 3 : 2) }) {
            if (kind != 1 && kind != kPortrait && (p.body <= 0 || g_english < 0)) {
                continue; // (Kite's own body has no party voice; nor is there one before a save says which)
            }
            if (const OfferItem* it = wanted(p, kind)) {
                wants.emplace_back(kind * 32 + (p.body >= 0 ? p.body : 0), it);
            }
        }
        for (uint8_t key : p.npc_want) {
            for (const OfferItem& it : p.offer) {
                if (it.kind == kNpcLook && it.key == key) {
                    wants.emplace_back(kNpcLook * 32 + key, &it);
                }
            }
        }
        for (const auto& [slot, it] : wants) {
            uint8_t kind = it->kind;
            auto f = p.fetch.find(slot);
            if (f != p.fetch.end() && f->second.item.sha != it->sha) {
                if (f->second.state == Fetch::Fetching) {
                    p.fetch.erase(f); // (their look changed while it came)
                    f = p.fetch.end();
                }
                else if (f->second.state != Fetch::Building) {
                    release(f->second); // (a new look: the old file stays a while for scenes that hold it)
                    p.fetch.erase(f);
                    f = p.fetch.end();
                }
            }
            auto built = g_built.find(built_key(*it));
            if (f == p.fetch.end() && built != g_built.end()) { // (built before: this player's again, or another's the same)
                Fetch& g = p.fetch[slot];
                g.item = *it;
                hold(g, built->second);
                ps2_log("[looks] player %d's %s look in use (built before): %s", peer, kind_word(kind).text, g.use.c_str());
                continue;
            }
            if (f == p.fetch.end()) {
                size_t coming = 0;
                for (const auto& [q, other] : g_peers) {
                    for (const auto& [k, g] : other.fetch) {
                        coming += g.state == Fetch::Fetching ? g.item.size : 0;
                    }
                }
                if (coming + it->size > kFetchBytes) {
                    continue; // (later, once others' have come)
                }
                if (peer_bytes(p) + it->size > kPeerBytes) {
                    Fetch& g = p.fetch[slot];
                    g.item = *it;
                    g.item.size = 0;
                    g.state = Fetch::Refused;
                    g.why = TR("looks.this_players_looks_are_larger_than", "this player's looks are larger than a player's may be here");
                    continue;
                }
                Fetch& g = p.fetch[slot];
                g.item = *it;
                g.data.assign(it->size, 0);
                g.have.assign((it->size + kChunk - 1) / kChunk, 0);
                ps2_log("[looks] fetching player %d's %s look (%u KB)", peer, kind_word(kind).text, (it->size + 1023) / 1024);
                f = p.fetch.find(slot);
            }
            if (f->second.state == Fetch::Fetching) {
                ask(s, peer, f->second, t);
            }
        }
        // Transfers of looks no longer wanted (another body now) stop; finished ones stay.
        for (auto f = p.fetch.begin(); f != p.fetch.end();) {
            bool current = false;
            for (const auto& [slot, it] : wants) {
                current = current || (slot == f->first && it->sha == f->second.item.sha);
            }
            f = f->second.state == Fetch::Fetching && !current ? p.fetch.erase(f) : std::next(f);
        }
    }
}

void reset()
{
    std::lock_guard<std::mutex> lock(g_m);
    g_epoch++;
    for (auto& [peer, p] : g_peers) {
        release_all(p);
    }
    g_peers.clear();
    g_serve.clear();
    // (our offer stays: the next session gets it; built files stay in memory, see build_later)
}

void set_self(int body)
{
    std::lock_guard<std::mutex> lock(g_m);
    if (body == g_self_body) {
        return;
    }
    g_self_body = body;
    if (g_send) { // (--looks receive or off: nothing to work out)
        compute_offer(body);
    }
}

void set_language(int english)
{
    std::lock_guard<std::mutex> lock(g_m);
    g_english = english < 0 ? -1 : english ? 1 : 0;
}

std::string body_name(int peer, int body)
{
    std::lock_guard<std::mutex> lock(g_m);
    auto p = g_peers.find(static_cast<uint8_t>(peer));
    if (!g_receive || p == g_peers.end() || body < 0 || body >= 18) {
        return "";
    }
    const Fetch* f = in_use(p->second, 1, body);
    return f ? f->use : "";
}

bool own_colours(const std::string& stream)
{
    std::lock_guard<std::mutex> lock(g_m);
    for (const auto& [key, b] : g_built) {
        if (b.use == stream) {
            return b.own_colours;
        }
    }
    return false;
}

int portrait_id(int peer, int body)
{
    std::lock_guard<std::mutex> lock(g_m);
    auto p = g_peers.find(static_cast<uint8_t>(peer));
    if (!g_receive || p == g_peers.end() || peer < 0 || p->second.body != body) {
        return 0;
    }
    const Fetch* f = in_use(p->second, kPortrait, body);
    auto b = f ? g_built.find(built_key(f->item)) : g_built.end();
    return b != g_built.end() ? b->second.portrait_id : 0;
}

std::shared_ptr<const assets::BodyPortrait> portrait(int id)
{
#ifdef IMOQ_HAVE_ASSETS
    std::lock_guard<std::mutex> lock(g_m);
    for (const auto& [key, b] : g_built) {
        if (b.portrait && b.portrait_id == id) {
            return b.portrait;
        }
    }
#else
    (void)id;
#endif
    return nullptr;
}

std::string voice_file(int peer, int bank)
{
    std::lock_guard<std::mutex> lock(g_m);
    auto p = g_peers.find(static_cast<uint8_t>(peer));
    if (!g_receive || p == g_peers.end() || bank <= 0 || bank >= 18) {
        return "";
    }
    const Fetch* f = in_use(p->second, g_english == 1 ? 3 : 2, bank);
    return f ? f->use : "";
}

std::string npc_look_name(int peer, int key)
{
    std::lock_guard<std::mutex> lock(g_m);
    auto p = g_peers.find(static_cast<uint8_t>(peer));
    if (!g_receive || p == g_peers.end() || key < 0 || key >= static_cast<int>(kNpcLooks)) {
        return "";
    }
    p->second.npc_want.insert(static_cast<uint8_t>(key)); // (fetched by tick, if they offer it)
    auto f = p->second.fetch.find(kNpcLook * 32 + key);
    return f != p->second.fetch.end() && f->second.state == Fetch::Ready ? f->second.use : "";
}

bool set_npc_look(int key, int body, const std::vector<uint8_t>& blob)
{
    std::lock_guard<std::mutex> lock(g_m);
    if (key < 0 || key >= static_cast<int>(kNpcLooks) || body < 0 || body >= 18) {
        return false;
    }
    Bytes b;
    b.push_back(static_cast<uint8_t>(body));
    b.insert(b.end(), blob.begin(), blob.end());
    OfferItem o;
    o.kind = kNpcLook;
    o.key = static_cast<uint8_t>(key);
    o.size = static_cast<uint32_t>(b.size());
    o.sha = sha_of(b);
    for (auto it = g_npc_own.begin(); it != g_npc_own.end();) {
        it = it->key == o.key ? g_npc_own.erase(it) : std::next(it);
    }
    g_npc_own.push_back(o);
    g_npc_blobs[o.sha] = std::move(b);
    g_offer_dirty = true;
    return true;
}

void clear_npc_looks()
{
    std::lock_guard<std::mutex> lock(g_m);
    if (!g_npc_own.empty()) {
        g_npc_own.clear();
        g_npc_blobs.clear();
        g_offer_dirty = true;
    }
}

View view()
{
    std::lock_guard<std::mutex> lock(g_m);
    View v;
    v.send = g_send;
    v.receive = g_receive;
    for (const std::string& w : g_own_what) {
        v.self += (v.self.empty() ? "" : "; ") + w;
    }
    v.notes = g_notes;
    for (const auto& [peer, p] : g_peers) {
        PeerView pv;
        pv.peer = peer;
        for (const auto& [slot, f] : p.fetch) {
            if (f.state == Fetch::Ready && !in_use(p, static_cast<uint8_t>(slot / 32), slot % 32)) {
                continue; // (they've changed since)
            }
            std::string s;
            switch (f.state) {
            case Fetch::Fetching:
                s = PC_LocFormat(TR("looks.fetching", "fetching {0}"), { std::to_string(f.have.empty() ? 0 : f.have_n * 100 / f.have.size()) + "%" });
                break;
            case Fetch::Building:
                s = TR("looks.checking", "checking");
                break;
            case Fetch::Ready:
                s = f.what.empty() ? std::string(TR("looks.in_use", "in use")) : PC_LocFormat(TR("looks.in_use_what", "{0}: in use"), { f.what });
                break;
            case Fetch::Refused:
                s = PC_LocFormat(TR("looks.not_used", "not used: {0}"), { f.why });
                break;
            }
            if (slot / 32 == 1 && slot % 32 == p.body) {
                pv.body = s;
            }
            else if (slot / 32 == kPortrait && slot % 32 == p.body) {
                pv.portrait = s;
            }
            else if (slot / 32 != 1 && slot % 32 == p.body) {
                pv.voice = s;
            }
        }
        if (!pv.body.empty() || !pv.portrait.empty() || !pv.voice.empty()) {
            v.peers.push_back(pv);
        }
    }
    return v;
}

} // namespace online::looks

// ---- For the game's code (C) ----

extern "C" int imoq_look_body(int peer, int body, char* out, int size)
{
    ps2::HostAllocScope host;
    std::string n;
    if (peer >= online::kNpcPeerBase) { // a server's script NPC: the look its server gave it, if any
        int server = (peer - online::kNpcPeerBase) >> 16, id = (peer - online::kNpcPeerBase) & 0xffff;
        int look = online::npc_look(server, id);
        n = look > 0 ? online::looks::npc_look_name(server, look - 1) : std::string();
    }
    else {
        n = online::looks::body_name(peer, body);
    }
    if (n.empty() || size <= 0 || static_cast<int>(n.size()) >= size) {
        return 0;
    }
    std::memcpy(out, n.c_str(), n.size() + 1);
    return 1;
}

// Whether the body look loaded as stream (imoq_look_body's name) keeps its own colours (a mod's
// new body): the game leaves its avatar and party member unrecoloured.
extern "C" int imoq_look_own_colours(const char* stream)
{
    ps2::HostAllocScope host;
    return stream && *stream && online::looks::own_colours(stream) ? 1 : 0;
}

// The number of the portrait player `peer` (name) gives body, theirs now, or 0: none, or they're
// blocked. And a portrait as the game's textures hold theirs, copied out; 0 if it's gone.
extern "C" int imoq_look_portrait(int peer, int body, const char* name)
{
    ps2::HostAllocScope host;
    const int id = online::looks::portrait_id(peer, body);
    return id && !online::blocked_name(name) ? id : 0;
}

extern "C" int imoq_look_portrait_copy(int id, unsigned char* indices, unsigned int* palette)
{
#ifdef IMOQ_HAVE_ASSETS
    ps2::HostAllocScope host;
    if (const auto p = online::looks::portrait(id)) {
        std::memcpy(indices, p->indices.data(), p->indices.size());
        std::memcpy(palette, p->palette.data(), p->palette.size() * 4);
        return 1;
    }
#else
    (void)id;
    (void)indices;
    (void)palette;
#endif
    return 0;
}

extern "C" int imoq_look_voice(int peer, int bank, char* out, int size)
{
    ps2::HostAllocScope host;
    std::string n = online::looks::voice_file(peer, bank);
    if (n.empty() || size <= 0 || static_cast<int>(n.size()) >= size) {
        return 0;
    }
    std::memcpy(out, n.c_str(), n.size() + 1);
    return 1;
}

extern "C" void imoq_looks_self(int body, int english)
{
    ps2::HostAllocScope host;
    online::looks::set_self(body);
    online::looks::set_language(english);
}
