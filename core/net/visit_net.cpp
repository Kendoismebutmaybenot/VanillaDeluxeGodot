// See visit_net.h
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "visit_net.h"
#include <windows.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <vector>
#include "coop.h"
#include "deluxe.h"
#include "platform.h"
#include "state.h"
#include "card.h"
#include "openlist.h"
#include "upnp.h"

using namespace net;

extern "C" void net_status_now(const char *const *notes, int count);      // net_api.cpp: the status is written now, with these lines for the log

namespace {
enum { SEATS = 4, HOST_BACK = 10, GUEST_BACK = 20, SUMS = 256, PEERS = HUB_PEERS - 1, WAY_BACK_LONGEST = 18000 };     // steps
enum : uint32_t { BITS = VISIT_HERE | VISIT_RIVAL };
enum : uint8_t { FROM_HOST = 1, FROM_GUEST = 2, GOODBYE = 3 };
enum : uint8_t { H_START = 1, H_STANDS = 2, H_TOO_LONG = 4, H_IN = 8, H_NAMES = 16 };
enum class Bye : uint8_t { Left = 0, Removed, Closed, Lost, Lost_fight, Won_fight };
enum : uint8_t { NEEDS_START = 0, CATCHES_UP = 1, IS_READY = 2 };
const Micros PERIOD = 16667, LOST = 3000000, COMING = 25000000, TRY = 14000000, NEXT_TRY = 3500000;

struct Stamp { uint32_t number = 0, step = 0, pad = 0, held = 0; int16_t x = -1, y = -1; uint8_t pen = 0; };
struct Rec { uint32_t pad[SEATS] = {}; int16_t x[SEATS] = {-1, -1, -1, -1}, y[SEATS] = {-1, -1, -1, -1}; bool operator==(const Rec &o) const { return !memcmp(this, &o, sizeof o); } };

// ---------------------------------------------------------------- packets
void put_touch(Writer &w, int x, int y) { w.u8((uint32_t) x), w.u8((uint32_t) y); }
void put_stamp(Writer &w, const Stamp &s, uint32_t base) {
    w.var(s.step - base);
    w.var(s.pad << 2 | (s.x >= 0 ? 2u : 0u) | s.pen);
    w.var(s.held);
    if (s.x >= 0) put_touch(w, s.x, s.y);
}
Stamp get_stamp(Reader &r, uint32_t base, uint32_t allowed) {
    Stamp s;
    s.step = base + r.var();
    const uint32_t v = r.var();
    s.pad = v >> 2 & allowed, s.pen = v & 1, s.held = r.var() & allowed;
    if (v & 2) s.x = (int16_t) r.u8(), s.y = (int16_t) std::min(r.u8(), 191u);
    return s;
}
void put_rec(Writer &w, const Rec &a) {
    for (int p = 0; p < SEATS; p++) {
        w.var(a.pad[p] << 1 | (a.x[p] >= 0));
        if (a.x[p] >= 0) put_touch(w, a.x[p], a.y[p]);
    }
}
Rec get_rec(Reader &r) {
    Rec a;
    for (int p = 0; p < SEATS; p++) {
        const uint32_t v = r.var();
        a.pad[p] = v >> 1 & (p ? 0x7fffu | BITS : 0x3fffffu | VISIT_OPEN);
        if (v & 1) a.x[p] = (int16_t) r.u8(), a.y[p] = (int16_t) std::min(r.u8(), 191u);
    }
    return a;
}

// ---------------------------------------------------------------- everything that both threads know
std::recursive_mutex sLock;
struct Hold { std::lock_guard<std::recursive_mutex> h{sLock}; };
Hub sHub;
Upnp sRouter;
UdpMail sMail;
Book sBook(sMail);
OpenList sList(sBook);
HANDLE sThread, sWake;
std::atomic<bool> sStop;
enum class Role { Off, Host, Seek, Guest } sRole = Role::Off;
std::string sName = "Player", sSpace, sError, sCode, sMessage;
uint8_t sWho[16];
uint32_t sRom;                                // the first bytes of the SHA-1 of the game file
Micros sCloseAt;                              // the network stays for a moment after the game was closed for others, to say so
bool sLocal;                                  // a visitor: the scheduler knows the own place
std::vector<std::string> sBlocked, sStun;
bool sUpnp = true, sOpened = false, sOwnBook = false;
BadNetSettings sBad;
int64_t sRate = 1;
AheadConfig sConfig;
std::atomic<int> sShown;                      // counts what the display should hear about at once

struct Link {                                 // the clock of the packets with one other PC
    uint32_t out = 0, in = 0, stamp = 0;
    Micros stamp_at = 0, heard = 0, sent = 0;
    double rtt = 0, all[16] = {};
    int count = 0, got = 0, missed = 0;
};
struct Guest {                                // host: one visitor, sGuest[peer]
    bool on = false;
    uint8_t shared[32] = {};
    Letter letter;
    Micros since = 0;                         // of his letter
    Link link;
    bool here = false;                        // connected
    uint8_t phase = NEEDS_START;
    uint32_t start = 0, have = 0;             // the start he has, and the newest step of the record
    uint32_t next = 0;                        // the next step of the record to send. Again from `have` when he does not say that they arrived
    Micros next_since = 0;
    int seat = -1;
    bool leaves = false;
    std::vector<Stamp> stamps;                // arrived, not yet given to the scheduler
    std::deque<Stamp> live;                   // given to it, not yet final: for the others
    uint32_t stamp_in = 0, closed = 0;
    bool names = false;
} sGuest[HUB_PEERS];
struct {                                      // the host's game, written by the game thread
    int open = 0;
    bool rivals = false;
    bool runs = false;                        // the game is open (visit_on)
    int own = 1;
    int starts = -1;
    std::vector<uint8_t> start;
    uint32_t start_step = 0;
    std::deque<Rec> rec;                      // of the steps from rec_first on
    uint32_t rec_first = 1, final = 0;
    std::deque<Stamp> own_live;
    uint32_t taken = 0;                       // of the scheduler's stamps
    uint32_t clock_step = 0;                  // this step was due at clock_at
    Micros clock_at = 0;
    bool stands = false;
    uint32_t remote = 0;
    Micros sent = 0;
    int fight = 0, fight_was = 0;             // how the fight of this level ended, visit_fight()
} sHost;
struct {                                      // the visit
    int peer = 0;
    Link link;
    std::string names[SEATS];
    uint8_t phase = NEEDS_START;
    std::vector<uint8_t> start;
    uint32_t start_step = 0;
    std::deque<Rec> rec;
    uint32_t rec_first = 1, have = 0;         // have: newest step of the record, without a gap from rec_first on
    int seat = -1;
    bool in = false, stands = false, too_long = false, rival = false, display = true;
    std::vector<Stamp> live[SEATS];           // of the others, newer than the record
    std::deque<Stamp> mine;                   // not yet confirmed by the host
    std::deque<Stamp> past;                   // for what is held after a step
    uint32_t number = 0, closed = 0;
    struct { uint32_t step = 0, sum = 0; } sums[8];
    double clock[48] = {};                    // host's clock minus ours, in steps, without the way
    int clocks = 0;
    // game thread
    bool begun = false, follows = false;
    uint32_t at = 0, fed = 0, taken = 0;      // at: the game stands after this step
    uint32_t applied[SEATS] = {};
    int again = 0;
    Micros last_send = 0;
    bool ended = false;
} sVisit;
struct Try { uint8_t key[32], shared[32]; int peer = 0; Micros since = 0; bool answered = false; };
struct {                                      // the search
    int wish = 0;
    bool by_code = false;
    Micros since = 0, last = 0, router = 0;
    std::vector<Try> tries;
    std::vector<std::string> over;            // keys of games that did not work
    int seen = 0;
} sSeek;
uint32_t sSum[SUMS], sSumStep[SUMS];          // checksums of the newest runs, game thread

int64_t counts(Micros us) { return us / 1000000 * sRate + us % 1000000 * sRate / 1000000; }
Micros micros(int64_t c) { return c / sRate * 1000000 + c % sRate * 1000000 / sRate; }
int64_t counts_now() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
void note(const char *format, ...) {
    char t[240];
    va_list v;
    va_start(v, format);
    vsnprintf(t, sizeof t, format, v);
    va_end(v);
    if (sHub.notes.size() < 400) sHub.notes.push_back(t);
}

// ---------------------------------------------------------------- the clock of the packets
void head(Writer &w, uint8_t kind, Link &l, Micros now) {
    w.u8(kind);
    w.u32(++l.out);
    w.u32((uint32_t) now | 1);
    w.u32(l.stamp);
    w.u32((uint32_t) (now - l.stamp_at));
}
bool take_head(Reader &r, Link &l, Micros at, bool *newest) {
    const uint32_t seq = r.u32(), stamp = r.u32(), echo = r.u32(), held = r.u32();
    if (r.bad) return false;
    l.heard = at;
    *newest = (int32_t) (seq - l.in) > 0;
    if (*newest) l.in = seq, l.stamp = stamp, l.stamp_at = at;
    if (echo) {
        const double rtt = (double) (int32_t) ((uint32_t) at - echo - held);
        if (rtt > -1000 && rtt < 5e6) {
            l.all[l.count++ & 15] = std::max(rtt, 0.0);
            double v[16];
            const int n = std::min(l.count, 16);
            memcpy(v, l.all, sizeof v);
            std::nth_element(v, v + n / 2, v + n);
            l.rtt = v[n / 2];
        }
    }
    return true;
}

void goodbye(int peer, Bye why, Micros now) {
    uint8_t d[2] = {GOODBYE, (uint8_t) why};
    for (int i = 0; i < 4; i++) sHub.send(peer, d, 2, now);
}

// ---------------------------------------------------------------- host: the network's side
int free_seats() {
    int n = SEATS - sHost.own;
    for (auto &g : sGuest) n -= g.on;
    return std::max(n, 0);
}
bool has_rival() { for (auto &g : sGuest) if (g.on && g.letter.rival) return true; return false; }

void drop_guest(int peer, Micros now, bool say = false, Bye why = Bye::Closed) {
    Guest &g = sGuest[peer];
    if (!g.on) return;
    if (say && g.here) goodbye(peer, why, now);
    sList.done(g.shared);
    if (g.seat >= 0 && sHost.remote >> g.seat & 1) { g.leaves = true, g.here = false; return; }      // the game thread takes him out of the game first
    sHub.remove_player(peer);
    g = Guest();
    sShown++;
}

Rec record(uint32_t step) { return sHost.rec[step - sHost.rec_first]; }

void send_to_guest(int peer, Micros now) {
    Guest &g = sGuest[peer];
    if (!g.on || !g.here) return;
    uint8_t d[MAX_PACKET];
    Writer w(d, sizeof d);
    head(w, FROM_HOST, g.link, now);
    const uint32_t since = sHost.final - sHost.start_step;
    const bool too_long = g.phase == NEEDS_START && since > WAY_BACK_LONGEST;
    const bool start = g.phase == NEEDS_START && g.start != sHost.start_step && !too_long && !sHost.start.empty() && sHost.runs;
    const bool names = g.link.out % 20 == 1;
    w.u8((start ? H_START : 0u) | (sHost.stands ? H_STANDS : 0u) | (too_long ? H_TOO_LONG : 0u) | (g.seat >= 0 ? H_IN : 0u) | (names ? H_NAMES : 0u));
    w.u8((uint32_t) (g.seat < 0 ? 0 : g.seat) | (g.letter.rival ? 8u : 0u));
    w.u32(g.stamp_in);
    const double clock = sHost.clock_step + (sHost.stands ? 0.0 : (double) (now - sHost.clock_at) / PERIOD);
    w.u32((uint32_t) clock);
    w.u8((uint32_t) ((clock - floor(clock)) * 256));
    if (names) {
        for (int p = 0; p < SEATS; p++) {
            std::string n = p < sHost.own ? (p ? "" : clean_name(sName)) : "";
            for (auto &o : sGuest) if (o.on && o.seat == p) n = o.letter.name;
            w.u8((uint32_t) n.size()), w.raw(n.data(), (int) n.size());
        }
    }
    if (start) {
        w.u16((uint32_t) sHost.start.size());
        w.raw(sHost.start.data(), (int) sHost.start.size());
    }
    // The record from where he is
    w.u32(sHost.final);
    const uint32_t wanted = g.have + 1;
    if ((int32_t) (g.next - wanted) < 0 || now - g.next_since > (Micros) (g.link.rtt * 1.5) + 60000) g.next = wanted, g.next_since = now;
    uint32_t first = g.phase == NEEDS_START || g.next < sHost.rec_first ? 0 : g.next;
    const int count_at = w.at + 4;
    w.u32(first);
    w.u16(0);
    int runs = 0;
    while (first && first <= sHost.final && w.size - w.at > 60 && runs < 400) {
        const Rec a = record(first);
        uint32_t n = 1;
        while (first + n <= sHost.final && n < 16000 && record(first + n) == a) n++;
        w.var(n), put_rec(w, a);
        first += n, runs++;
    }
    if (runs) g.next = first;
    d[count_at] = (uint8_t) runs, d[count_at + 1] = (uint8_t) (runs >> 8);
    // Checksums of some final steps: with them he sees whether his game is the same
    const uint32_t at = sHost.final & ~7u;
    const bool known = at && sSumStep[at % SUMS] == at;
    w.u8(known);
    if (known) w.u32(at), w.u32(sSum[at % SUMS]);
    // What the others press right now, not final yet
    const int live_at = w.at;
    int live = 0;
    w.u8(0);
    auto add = [&](int seat, const std::deque<Stamp> &l) {
        for (auto &s : l) if ((int32_t) (s.step - sHost.final) > 0 && w.size - w.at > 40 && live < 60) w.u8((uint32_t) seat), w.var(s.number), put_stamp(w, s, sHost.final), live++;
    };
    add(0, sHost.own_live);
    for (auto &o : sGuest) if (o.on && o.seat >= 0 && &o != &g) add(o.seat, o.live);
    d[live_at] = (uint8_t) live;
    if (w.bad) return;
    g.link.sent = now;
    sHub.send(peer, d, w.at, now);
}

void take_from_guest(int peer, Reader &r, Micros at) {
    Guest &g = sGuest[peer];
    bool newest;
    if (!take_head(r, g.link, at, &newest)) return;
    const uint8_t phase = (uint8_t) r.u8();
    const uint32_t start = r.u32(), have = r.u32(), closed = r.u32(), first = r.u32();
    const int count = (int) r.u8();
    if (r.bad || phase > IS_READY || count > 60) return;
    std::vector<Stamp> in;
    const uint32_t bits = g.letter.rival ? BITS : (uint32_t) VISIT_HERE;
    for (int i = 0; i < count; i++) {
        Stamp s = get_stamp(r, closed > 4096 ? closed - 4096 : 0, 0x7ff3);      // no Start and no Select: the menus are the host's
        s.number = first + (uint32_t) i;
        s.pad |= bits, s.held |= bits;       // that he is there is decided here
        in.push_back(s);
    }
    if (r.bad) return;
    for (auto &s : in) if (s.number == g.stamp_in + 1) g.stamp_in++, g.stamps.push_back(s);
    if (g.stamps.size() > 4000) return drop_guest(peer, at, true, Bye::Removed);
    if ((int32_t) (closed - g.closed) > 0) g.closed = closed;
    if (!newest) return;
    if (start != g.start || (int32_t) (have - g.have) > 0 || phase != g.phase) {
        if (have != g.have) g.next_since = at;
        g.start = start, g.have = have, g.phase = phase;
    }
    if (sWake) SetEvent(sWake);
}

std::string who_text(const uint8_t *who) {
    std::string o;
    char t[4];
    for (int i = 0; i < 16; i++) snprintf(t, sizeof t, "%02x", who[i]), o += t;
    return o;
}

std::string own_card(bool answer) {
    Card c;
    c.answer = answer;
    c.router = sHub.router();
    c.port = sHub.port();
    const Address outside = sRouter.outside();
    c.open = outside.port && !sRouter.behind_another();
    if (c.open) c.outside.push_back(outside);
    for (auto &a : sHub.seen()) if (a.v4() && !(a.ip[12] == 100 && (a.ip[13] & 0xc0) == 64)) c.outside.push_back(a);
    for (size_t k = 1; k < c.outside.size();) {
        if (!memcmp(c.outside[k].ip, c.outside[0].ip, 16)) c.outside.erase(c.outside.begin() + (long) k);
        else k++;
    }
    static std::vector<Address> home;        // Windows takes some time for it
    static Micros home_at;
    if (!home_at || now_us() - home_at > 5000000) home = Udp::own(sHub.port()), home_at = now_us();
    for (auto &a : home) {
        if (!a.v4()) c.six.push_back(a);
        else if (std::find(c.outside.begin(), c.outside.end(), a) == c.outside.end()) c.home.push_back(a);
    }
    return write_card(c);
}
bool is_hard(RouterKind k) { return k == RouterKind::Hard || k == RouterKind::Steps; }
bool is_open() { return sRouter.outside().port && !sRouter.behind_another(); }

void hear_letter(const OpenList::Ask &a, Micros now) {
    Card c;
    const bool good = read_card(a.letter.card, &c) == CardError::None;
    Verdict v = Verdict::Come;
    const std::string who = who_text(a.letter.who);
    if (!good) return;
    if (a.letter.build != state_program_id() || a.letter.rom != sRom) v = Verdict::OtherVersion;
    else if (std::find(sBlocked.begin(), sBlocked.end(), who) != sBlocked.end() || free_seats() == 0 || sHost.open == 0) v = Verdict::Full;      // whoever is blocked does not learn it
    else if (a.letter.rival && (!sHost.rivals || has_rival())) v = Verdict::Full;
    else if (is_hard(sHub.router().kind) && is_hard(c.router.kind) && !is_open() && !c.open) v = Verdict::NoWay;
    int peer = 0;
    for (int k = HUB_PEERS - 1; k > 0 && v == Verdict::Come; k--) if (!sGuest[k].on) peer = k;
    if (v == Verdict::Come && !peer) v = Verdict::Full;
    note("a letter: %s", v == Verdict::Come ? "he may come" : v == Verdict::Full ? "no place" : v == Verdict::NoWay ? "no way between two difficult routers" : "another version");
    sList.answer(a, v, v == Verdict::Come ? own_card(true) : "");
    if (v != Verdict::Come) return;
    Guest &g = sGuest[peer];
    g = Guest();
    g.on = true;
    memcpy(g.shared, a.shared, 32);
    g.letter = a.letter;
    if (g.letter.name.empty()) g.letter.name = "Player";
    g.since = now;
    uint8_t key[32];
    hash_key(key, a.shared, "play", nullptr, 0);
    sHub.add_pair(peer, key, true);
    for (auto &x : c.all()) sHub.add_address(peer, x);
    sHub.peer_router(peer, c.router);
    sShown++;
}

void host_tick(Micros now) {
    OpenList::Ask a;
    while (sList.ask(&a)) hear_letter(a, now);
    for (int k = 1; k < HUB_PEERS; k++) {
        Guest &g = sGuest[k];
        if (!g.on || g.leaves) continue;
        if (!g.here && sHub.up(k)) g.here = true, g.link.heard = now, sList.done(g.shared), sShown++;
        if (!g.here && now - g.since > COMING) { drop_guest(k, now); continue; }
        if (g.here && now - g.link.heard > LOST) { note("a visitor is gone"); drop_guest(k, now, true, Bye::Lost); continue; }
        if (g.here && now - g.link.sent > 50000) send_to_guest(k, now);
    }
    OpenGame o;
    o.free = std::min(free_seats(), 3);
    o.guests = true, o.rivals = sHost.rivals && !has_rival(), o.hard = is_hard(sHub.router().kind) && !is_open();
    o.deluxe = !sHost.start.empty() && deluxe_on;
    sList.set(o);
    sList.listed(sHost.open == 2 && sHost.runs);
}

// ---------------------------------------------------------------- the visitor's side
void end_visit(const std::string &why) {
    if (sVisit.ended) return;
    sVisit.ended = true;
    sMessage = why;
    note("the visit ends: %s", why.c_str());
    sShown++;
}
void take_from_host(Reader &r, Micros at) {
    auto &v = sVisit;
    bool newest;
    if (!take_head(r, v.link, at, &newest)) return;
    const uint32_t flags = r.u8(), seat = r.u8(), ack = r.u32(), whole = r.u32(), part = r.u8();
    if (r.bad) return;
    std::string names[SEATS];
    if (flags & H_NAMES)
        for (auto &n : names) {
            char t[256] = {};
            const int size = (int) r.u8();
            r.raw(t, size);
            n = clean_name(std::string(t, (size_t) size));
        }
    std::vector<uint8_t> start;
    if (flags & H_START) {
        const int size = (int) r.u16();
        if (r.bad || size > r.left() || size > VISIT_START_MOST) return;
        start.resize((size_t) size);
        r.raw(start.data(), size);
    }
    const uint32_t final = r.u32();
    uint32_t first = r.u32();
    const int runs = (int) r.u16();
    if (r.bad || runs > 400) return;
    if (flags & H_NAMES) for (int p = 0; p < SEATS; p++) if (v.names[p] != names[p]) v.names[p] = names[p], sShown++;
    if (!start.empty() && v.phase == NEEDS_START && v.start.empty()) {
        note("the start of the game is here, check %d", visit_check(start.data(), (int) start.size()));
        if (visit_check(start.data(), (int) start.size()) == 0) {
            v.start = start;
            v.start_step = 0;                                        // the game thread reads it
        } else return end_visit("The game of the other player could not be joined.");
    }
    for (int i = 0; i < runs; i++) {
        const uint32_t n = r.var();
        const Rec a = get_rec(r);
        if (r.bad || n > 20000 || first + n - 1 > final) return;
        for (uint32_t k = 0; k < n; k++, first++)
            if (v.start_step && first == v.have + 1 && v.rec.size() < 400000) v.rec.push_back(a), v.have++;
    }
    if (r.u8() == 1) {
        const uint32_t step = r.u32(), sum = r.u32();
        if (r.bad) return;
        auto &o = v.sums[step / 8 % 8];
        if (step > o.step) o.step = step, o.sum = sum;
    }
    const int live = (int) r.u8();
    for (int i = 0; i < live; i++) {
        const int p = (int) r.u8();
        const uint32_t number = r.var();
        Stamp s = get_stamp(r, final, p ? 0x7fffu | BITS : 0x3fffffu | VISIT_OPEN);
        if (r.bad || p >= SEATS) return;
        s.number = number;
        if (p == v.seat && v.in) continue;
        auto &l = v.live[p];
        if (l.empty() || number > l.back().number) l.push_back(s);
        if (l.size() > 200) l.erase(l.begin(), l.begin() + 100);
    }
    while (!v.mine.empty() && (int32_t) (v.mine.front().number - ack) <= 0) v.mine.pop_front();
    if (newest) {
        v.stands = flags & H_STANDS;
        v.too_long = flags & H_TOO_LONG;
        if ((flags & H_IN) && !v.in) v.in = true, v.seat = (int) (seat & 3), v.rival = seat & 8, sShown++;
        v.clock[v.clocks++ % 48] = whole + part / 256.0 - (double) at / PERIOD;
    }
    if (sWake) SetEvent(sWake);
}
void send_to_host(Micros now) {
    auto &v = sVisit;
    if (!v.peer || v.ended) return;
    uint8_t d[MAX_PACKET];
    Writer w(d, sizeof d);
    head(w, FROM_GUEST, v.link, now);
    w.u8(v.phase);
    w.u32(v.phase == NEEDS_START ? 0 : v.start_step);
    w.u32(v.start_step ? v.have : 0);
    w.u32(v.closed);
    w.u32(v.mine.empty() ? 0 : v.mine.front().number);
    const int n = (int) std::min(v.mine.size(), (size_t) 60);
    w.u8((uint32_t) n);
    const uint32_t base = v.closed > 4096 ? v.closed - 4096 : 0;
    for (int i = 0; i < n; i++) put_stamp(w, v.mine[(size_t) i], base);
    if (w.bad) return;
    v.link.sent = now;
    sHub.send(v.peer, d, w.at, now);
}
void guest_tick(Micros now) {
    auto &v = sVisit;
    if (v.ended) return;
    if (now - v.link.heard > (v.in ? 8000000 : 15000000)) return end_visit("The connection to " + (v.names[0].empty() ? std::string("the other player") : v.names[0]) + " is lost.");
    if (now - v.link.sent > 20000) send_to_host(now);
}

// ---------------------------------------------------------------- the search
void begin_visit(int peer, Micros now) {
    for (auto &t : sSeek.tries) {
        sList.forget(t.key);
        if (t.peer != peer) { if (sHub.up(t.peer)) goodbye(t.peer, Bye::Left, now); sHub.remove_player(t.peer); }
    }
    sSeek.tries.clear();
    sList.look(false);
    sVisit = decltype(sVisit)();
    sVisit.peer = peer;
    sVisit.link.heard = now;
    sRole = Role::Guest;
    sLocal = false;
    note("connected to an open game");
    sShown++;
}
void ask_game(const uint8_t key[32], bool rival, Micros now) {
    int peer = 0;
    for (int k = HUB_PEERS - 1; k > 0; k--) { bool used = false; for (auto &t : sSeek.tries) used |= t.peer == k; if (!used) peer = k; }
    if (!peer) return;
    Letter l;
    memcpy(l.who, sWho, 16);
    l.name = sName, l.rival = rival, l.build = state_program_id(), l.rom = sRom, l.card = own_card(false);
    Try t;
    memcpy(t.key, key, 32);
    t.peer = peer, t.since = now;
    sList.write(key, l, t.shared);
    uint8_t k[32];
    hash_key(k, t.shared, "play", nullptr, 0);
    sHub.add_pair(peer, k, false);           // he knocks as soon as he has read the letter. Some routers let him in at once
    sSeek.tries.push_back(t);
    sSeek.last = now;
    sShown++;
}
void give_up(size_t i) {
    const Try t = sSeek.tries[i];
    sSeek.over.push_back(std::string((const char *) t.key, 32));
    sList.forget(t.key);
    sHub.remove_player(t.peer);
    sSeek.tries.erase(sSeek.tries.begin() + (long) i);
    sShown++;
}
void seek_tick(Micros now) {
    for (auto &t : sSeek.tries) if (sHub.up(t.peer)) return begin_visit(t.peer, now);
    OpenList::Answer b;
    while (sList.answered(&b))
        for (size_t i = 0; i < sSeek.tries.size(); i++) {
            Try &t = sSeek.tries[i];
            if (memcmp(t.shared, b.shared, 32) || t.answered) continue;
            Card c;
            if (b.verdict == Verdict::Come && read_card(b.card, &c) == CardError::None) {
                t.answered = true;
                t.since = now;
                for (auto &a : c.all()) sHub.add_address(t.peer, a);
                sHub.peer_router(t.peer, c.router);
            } else {
                if (sSeek.by_code) sError = b.verdict == Verdict::OtherVersion ? "version" : b.verdict == Verdict::NoWay ? "no_way" : "full";
                give_up(i--);
            }
            break;
        }
    for (size_t i = 0; i < sSeek.tries.size(); i++) if (now - sSeek.tries[i].since > (sSeek.by_code ? COMING : TRY)) { if (sSeek.by_code) sError = "no_way"; give_up(i--); }
    if (!sHub.router_known(now) && now - sSeek.since < 3000000) return;       // the letter says where we are
    if (sSeek.by_code) {
        uint8_t key[32];
        if (sSeek.tries.empty() && sSeek.over.empty() && sList.code_game(key)) ask_game(key, sSeek.wish == 1, now);
        return;
    }
    std::vector<std::pair<OpenGame, bool>> good;
    int seen = 0;
    for (auto &g : sList.games(now)) {
        const bool rival = sSeek.wish == 1 || (sSeek.wish == 2 && !g.guests);
        if (rival ? !g.rivals : !g.guests) continue;
        seen++;
        if (std::find(sSeek.over.begin(), sSeek.over.end(), std::string((const char *) g.key, 32)) != sSeek.over.end()) continue;
        if (g.hard && is_hard(sHub.router().kind) && !is_open()) continue;
        bool asked = false;
        for (auto &t : sSeek.tries) asked |= !memcmp(t.key, g.key, 32);
        if (!asked) good.push_back({g, rival});
    }
    if (seen != sSeek.seen) sSeek.seen = seen, sShown++;
    if (good.empty() || sSeek.tries.size() >= 3 || (!sSeek.tries.empty() && now - sSeek.last < NEXT_TRY)) return;
    uint32_t pick;
    random_bytes(&pick, 4);
    const auto &g = good[pick % std::min(good.size(), (size_t) 5)];           // not everybody the newest one
    ask_game(g.first.key, g.second, now);
}

// ---------------------------------------------------------------- the network thread
void close_network(bool wait = false);
void receive(Micros now) {
    sHub.tick(now);
    uint8_t d[MAX_PACKET + 64];
    int peer;
    Micros at;
    for (int i = 0; i < 400; i++) {
        const int n = sHub.receive(&peer, d, sizeof d, &at);
        if (!n) break;
        Reader r(d, n);
        const uint8_t kind = (uint8_t) r.u8();
        if (sRole == Role::Host && sGuest[peer].on && !sGuest[peer].leaves) {
            if (kind == FROM_GUEST) take_from_guest(peer, r, at);
            else if (kind == GOODBYE) drop_guest(peer, at);
        } else if (sRole == Role::Guest && peer == sVisit.peer) {
            if (kind == FROM_HOST) take_from_host(r, at);
            else if (kind == GOODBYE) {
                static const char *const why[] = {"The other player has closed the game.", "You were sent home.", "The game is closed now.", "The connection was lost.", "You are out: the host has won.", "You have won!"};
                const uint32_t k = r.u8();
                end_visit(why[k < 6 ? k : 0]);
            }
        }
    }
}
DWORD WINAPI pump(void *) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 2 /* high resolution */, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    int shown = 0;
    Micros said = 0;
    while (!sStop) {
        LARGE_INTEGER t;
        t.QuadPart = -10000;                  // one millisecond
        SetWaitableTimer(timer, &t, 0, nullptr, nullptr, FALSE);
        WaitForSingleObject(timer, 20);
        const Micros now = now_us();
        std::vector<std::string> notes;
        {
            Hold hold;
            if (!sOpened) continue;
            if (sRole == Role::Off && now > sCloseAt) close_network();
            receive(now);
            sBook.tick(now);
            sList.tick(now);
            if (sRole == Role::Host) host_tick(now);
            else if (sRole == Role::Seek) seek_tick(now);
            else if (sRole == Role::Guest) guest_tick(now);
            notes.swap(sHub.notes);
        }
        if (now - said > 100000 || sShown != shown || !notes.empty()) {           // not inside the lock: it asks for it itself
            said = now, shown = sShown;
            std::vector<const char *> lines;
            for (auto &n : notes) lines.push_back(n.c_str());
            net_status_now(lines.data(), (int) lines.size());
        }
    }
    CloseHandle(timer);
    return 0;
}
DWORD WINAPI lookup(void *p) {                // names of the STUN servers and of the first places of the address book: may take seconds
    const std::string text = *(const std::string *) p;
    delete (const std::string *) p;
    const size_t colon = text.rfind(':');
    Address a;
    if (colon == std::string::npos || !Address::find(text.substr(5, colon - 5).c_str(), (uint16_t) atoi(text.c_str() + colon + 1), false, &a)) return 0;
    Hold hold;
    if (text[0] == 's') sHub.ask_outside(a);
    else sBook.know(a);
    return 0;
}
void find_name(const char *kind, const std::string &name) {
    if (HANDLE t = CreateThread(nullptr, 0, lookup, new std::string(kind + name), 0, nullptr)) CloseHandle(t);
}
bool open_network() {                         // with the lock
    if (sOpened) return true;
    if (sSpace.empty()) sSpace = "vd1";
    if ((!sHub.open(GAME_PORT) && !sHub.open(0)) || !sMail.udp.open(0, true)) { sError = "network"; return false; }
    sHub.bad.set = sBad;
    static const char *const first[] = {"router.bittorrent.com:6881", "dht.transmissionbt.com:6881", "router.utorrent.com:6881", "dht.libtorrent.org:25401"};
    if (!sOwnBook) for (auto *f : first) find_name("book ", f);
    for (auto &s : sStun) {
        Address a;
        if (Address::parse(s.c_str(), &a)) sHub.ask_outside(a);
        else find_name("stun ", s);
    }
    if (sUpnp && !Udp::lab.port) sRouter.open(sHub.port());
    char build[12];
    snprintf(build, sizeof build, "%08x", state_program_id());
    sList.begin(sSpace + " " + build);
    sOpened = true;
    if (!sThread) sStop = false, sThread = CreateThread(nullptr, 0, pump, nullptr, 0, nullptr);
    return true;
}
void close_network(bool wait) {               // with the lock. wait: this program ends now, and the others should hear of it
    if (!sOpened) return;
    const Micros now = now_us();
    if (sRole == Role::Host) for (int k = 1; k < HUB_PEERS; k++) if (sGuest[k].on && sGuest[k].here) goodbye(k, Bye::Closed, now);
    if (sRole == Role::Guest && !sVisit.ended) goodbye(sVisit.peer, Bye::Left, now);
    sList.goodbye();
    for (const Micros end = now_us() + 250000; wait && sRole == Role::Host && now_us() < end; sHub.wait(2)) sBook.tick(now_us()), sList.tick(now_us());
    sList.end();
    sBook.close_all();
    sRouter.close();
    sHub.close();
    for (int k = 0; k < HUB_PEERS; k++) sHub.remove_player(k);
    sMail.udp.close();
    sOpened = false;
    sCode.clear();
}

// ---------------------------------------------------------------- the game thread
AheadInput input_of(const Rec &a) {
    AheadInput in = {};
    for (int p = 0; p < SEATS; p++) in.pad[p] = a.pad[p];
    in.touch_x = a.x[0], in.touch_y = a.y[0];
    for (int p = 1; p < SEATS; p++) in.more[p - 1].x = a.x[p], in.more[p - 1].y = a.y[p];
    return in;
}
void tell(int player, uint32_t step, uint32_t pad, uint32_t held, int x, int y, bool pen) {
    AheadStamp s = {};
    s.step = step, s.player = (uint32_t) player, s.pad = pad, s.held = held, s.touch_x = (int16_t) x, s.touch_y = (int16_t) y, s.pen = pen;
    ahead_partner(&s);
}
int64_t clamp64(int64_t v, int64_t a, int64_t b) { return v < a ? a : v > b ? b : v; }

void take_start(Micros now) {                 // host: the game has started anew. What was before is only for those who are still catching up
    uint8_t d[VISIT_START_MOST];
    uint32_t step = 0;
    sHost.starts = visit_starts();
    const int size = visit_started(d, sizeof d, &step);
    sHost.runs = size > 0 && visit_on;
    sHost.own = visit_own;
    if (!size) { sHost.start.clear(); return; }
    sHost.start.assign(d, d + size);
    sHost.start_step = step;
    if (sHost.rec.empty()) sHost.rec_first = step + 1, sHost.final = step;
    (void) now;
}
void host_work(int64_t now) {                 // with the lock, before the scheduler works
    const Micros us = now_us();
    if (visit_starts() != sHost.starts || sHost.runs != (visit_on != 0)) take_start(us);
    if (!visit_on) return;
    uint32_t remote = sHost.remote, gone = 0;
    // A long stop of this PC, for example while Windows moves its window: the game goes on from here, the visitors follow
    const uint32_t due = ahead_due_step(now);
    const int32_t late = (int32_t) (due - ahead_live_step());
    if (late > 12) ahead_shift_clock((int64_t) ((late - 1) * (double) sRate / 60.0));
    for (int k = 1; k < HUB_PEERS; k++) {
        Guest &g = sGuest[k];
        if (!g.on) continue;
        if (g.leaves) { gone |= g.seat >= 0 ? 1u << g.seat : 0; continue; }
        if (g.seat < 0 && g.here && g.phase == IS_READY && !sHost.stands && sHost.final - g.have < 40) {
            uint32_t used = gone;
            for (auto &o : sGuest) if (o.on && o.seat >= 0) used |= 1u << o.seat;
            int seat = -1;
            // The rival is the last player, friends come from the front: so everybody keeps his figure
            for (int p = sHost.own; p < SEATS; p++) if (!(used >> p & 1) && (seat < 0 || g.letter.rival)) seat = p;
            if (seat < 0) continue;
            if (ahead_set_players((1u << sHost.own) - 1, remote | 1u << seat, HOST_BACK + 2)) continue;      // at the next moment
            remote |= 1u << seat;
            g.seat = seat;
            g.live.clear();
            const uint32_t bits = VISIT_HERE | (g.letter.rival ? (uint32_t) VISIT_RIVAL : 0u);
            tell(seat, ahead_live_step() + 1, bits, bits, -1, -1, false);
            g.closed = 0;
            note("a visitor plays, place %d", seat + 1);
            sShown++;
        }
    }
    sHost.remote = remote;
    if (gone & remote) {
        // From the first step on that is not final he has never been there any more
        for (int p = 0; p < SEATS; p++) if (gone >> p & 1) ahead_partner_done((uint32_t) p, ahead_due_step(now));
        if (ahead_set_players((1u << sHost.own) - 1, remote & ~gone, HOST_BACK + 2) == 0) sHost.remote = remote &= ~gone;
    }
    for (int k = 1; k < HUB_PEERS; k++)
        if (sGuest[k].on && sGuest[k].leaves && (sGuest[k].seat < 0 || !(remote >> sGuest[k].seat & 1))) sHub.remove_player(k), sGuest[k] = Guest(), sShown++;
    if (sHost.open == 0 && !sHost.remote) { sRole = Role::Off, sCloseAt = us + 3000000, sShown++; return; }
    // What the visitors have pressed
    const uint32_t final = ahead_final_step(), oldest = ahead_due_step(now) - HOST_BACK;
    for (int k = 1; k < HUB_PEERS; k++) {
        Guest &g = sGuest[k];
        if (!g.on || g.leaves || g.seat < 0) continue;
        size_t used = 0;
        for (auto &s : g.stamps) {
            if ((int32_t) (s.step - final) >= 50) break;              // his clock is far ahead: later
            used++;
            if ((int32_t) (s.step - final) <= 0) s.step = final + 1, s.pad = s.held, s.x = s.pen ? s.x : (int16_t) -1;       // too late for its step. What he holds still counts
            tell(g.seat, s.step, s.pad, s.held, s.x, s.y, s.pen != 0);
            g.live.push_back(s);
        }
        g.stamps.erase(g.stamps.begin(), g.stamps.begin() + (long) used);
        while (!g.live.empty() && (int32_t) (g.live.front().step - final) <= 0) g.live.pop_front();
        const uint32_t closed = g.stamps.empty() ? g.closed : std::min(g.closed, g.stamps[0].step - 1);
        ahead_partner_done((uint32_t) g.seat, (int32_t) (closed - oldest) > 0 ? closed : oldest);
    }
}
void host_after(int64_t now, int did) {       // with the lock, after the scheduler has worked
    if (!visit_on) return;
    const Micros us = now_us();
    bool send = false;
    AheadStamp s;
    while (ahead_next_stamp(sHost.taken, &s)) {
        sHost.taken = s.number;
        if (s.player != 0) continue;          // more players at this PC: their buttons are in the record
        Stamp o;
        o.number = s.number, o.step = s.step, o.pad = s.pad, o.held = s.held, o.x = s.touch_x, o.y = s.touch_y, o.pen = s.pen != 0;
        sHost.own_live.push_back(o);
        send = true;
    }
    const uint32_t final = ahead_final_step(), due = ahead_due_step(now);
    if (did & AHEAD_NEW_FINAL || sHost.final != final) {
        for (uint32_t k = sHost.final + 1; (int32_t) (final - k) >= 0; k++) {
            AheadInput in;
            Rec a;
            if (ahead_used_input(k, &in) == 0) {
                for (int p = 0; p < SEATS; p++) a.pad[p] = in.pad[p] & (p ? 0x7fffu | BITS : 0x3fffffu | VISIT_OPEN);
                a.x[0] = in.touch_x, a.y[0] = in.touch_y;
                for (int p = 1; p < SEATS; p++) a.x[p] = in.more[p - 1].x, a.y[p] = in.more[p - 1].y;
                for (int p = 0; p < SEATS; p++) if (a.x[p] < 0) a.x[p] = a.y[p] = -1;
            }
            if (sHost.rec.empty()) sHost.rec_first = k;
            sHost.rec.push_back(a);
        }
        sHost.final = final;
        while (!sHost.own_live.empty() && (int32_t) (sHost.own_live.front().step - final) <= 0) sHost.own_live.pop_front();
        uint32_t keep = sHost.start_step + 1;
        for (auto &g : sGuest) if (g.on && g.phase != NEEDS_START && g.have) keep = std::min(keep, g.have + 1);
        while (!sHost.rec.empty() && sHost.rec_first < keep) sHost.rec.pop_front(), sHost.rec_first++;
    }
    if (!sHost.stands) sHost.clock_at = us - micros(now - ahead_step_time(due));
    if (due != sHost.clock_step) sHost.clock_step = due, send = true;
    if (send) for (int k = 1; k < HUB_PEERS; k++) send_to_guest(k, us);
    // A fight with a rival ends with the level
    int tries, ended;
    visit_fight(&tries, &ended);
    if (ended != sHost.fight_was) {
        sHost.fight_was = ended;
        if (ended) sHost.fight = ended;
    }
    if (sHost.fight && (state_scene() != 3 || (sHost.fight == 1 && tries == 0))) {
        for (int k = 1; k < HUB_PEERS; k++)
            if (sGuest[k].on && sGuest[k].letter.rival && sGuest[k].seat >= 0 && !sGuest[k].leaves) drop_guest(k, us, true, sHost.fight == 1 ? Bye::Lost_fight : Bye::Won_fight);
        sHost.fight = 0;
    }
}

// ---- the visitor
uint32_t held_after(uint32_t step) {          // his own buttons after this step
    uint32_t held = VISIT_HERE | (sVisit.rival ? (uint32_t) VISIT_RIVAL : 0u);
    for (auto &s : sVisit.past) if ((int32_t) (s.step - step) <= 0) held = s.held;
    return held;
}
double transit() { return sVisit.link.rtt / 2 / PERIOD; }
double host_clock(Micros at) {                // the step that the host plays at this moment
    double best = -1e18;
    for (int i = 0; i < std::min(sVisit.clocks, 48); i++) best = std::max(best, sVisit.clock[i]);         // the fastest packet tells the truth
    return best + transit() + (double) at / PERIOD;
}
int catch_up(int64_t now) {                   // plays the record, unseen and as fast as it goes
    auto &v = sVisit;
    if (!v.begun) {
        std::vector<uint8_t> start;
        { Hold hold; start = v.start; }
        if (start.empty()) return 0;
        if (v.follows) ahead_stop(), v.follows = false;
        if (state_is_open()) state_close();
        if (visit_begin(start.data(), (int) start.size())) { Hold hold; end_visit("The game of the other player could not be joined."); return 0; }
        Hold hold;
        v.begun = true;
        v.at = v.have = hw_frame;
        v.start_step = hw_frame;
        v.rec.clear();
        v.rec_first = v.at + 1;
        v.phase = CATCHES_UP;
        for (auto &l : v.live) l.clear();
        for (auto &x : v.sums) x = {};
        send_to_host(now_us());
        return AHEAD_DID_RUN;
    }
    const int draw = hw_no_draw;
    hw_no_draw = 1;
    int did = 0;
    while (counts_now() - now < sRate / 80) {
        Rec a;
        uint32_t left;
        {
            Hold hold;
            left = v.have - v.at;
            if (!left) break;
            a = v.rec[v.at + 1 - v.rec_first];
        }
        hw_hidden = left > 6;
        if (core_wants_restart()) core_restart();
        const AheadInput in = input_of(a);
        sConfig.run(v.at + 1, &in);
        v.at++;
        static int16_t sound[1024][2];        // nobody hears it
        for (int n = snd_ready(); n > 0; n -= 1024) snd_mix(sound[0], n < 1024 ? n : 1024);
        visit_net_after(v.at);
        did = AHEAD_DID_RUN;
    }
    hw_hidden = 0;
    hw_no_draw = draw;
    Hold hold;
    if (v.have != v.at || !v.display || v.clocks < 5 || host_clock(now_us()) - v.at > 45) return did;
    if (core_wants_restart()) core_restart();
    AheadConfig c = sConfig;
    c.local = 0, c.remote = 15, c.back = GUEST_BACK, c.delay = 0, c.final = nullptr;
    if (ahead_start(&c, now)) { end_visit("The game of the other player could not be joined."); return did; }
    v.follows = true;
    v.fed = v.at;
    v.phase = IS_READY;
    memset(v.applied, 0, sizeof v.applied);
    if (!v.rec.empty()) for (int p = 0; p < SEATS; p++) tell(p, v.at + 1, v.rec.back().pad[p], v.rec.back().pad[p], -1, -1, false);
    AheadStamp s;
    while (ahead_next_stamp(v.taken, &s)) v.taken = s.number;      // from before: they belong to nothing
    v.in = v.in && v.seat >= 0;
    send_to_host(now_us());
    sShown++;
    return AHEAD_DID_RUN;
}
int follow(int64_t now) {
    auto &v = sVisit;
    const Micros us = now_us();
    {
        Hold hold;
        if (v.in && !sLocal) sLocal = ahead_set_players(1u << v.seat, 15, GUEST_BACK) == 0;
        // The record
        const uint32_t final = ahead_final_step();
        for (; v.fed != v.have && (int32_t) (v.fed + 1 - final) < 50; v.fed++) {
            const uint32_t k = v.fed + 1;
            const Rec &a = v.rec[k - v.rec_first];
            for (int p = 0; p < SEATS; p++) {
                uint32_t held = a.pad[p];
                bool pen = a.x[p] >= 0;
                if (v.in && p == v.seat) held = held_after(k);
                else for (auto &s : v.live[p]) if (s.step == k) held = s.held, pen = s.pen;
                tell(p, k, a.pad[p], held, a.x[p], a.y[p], pen);
                ahead_partner_done((uint32_t) p, k);
            }
        }
        for (int p = 0; p < SEATS; p++) {
            for (auto &s : v.live[p])
                if (s.number > v.applied[p] && (int32_t) (s.step - v.fed) > 0 && (int32_t) (s.step - final) < 55) tell(p, s.step, s.pad, s.held, s.x, s.y, s.pen != 0), v.applied[p] = s.number;
            auto &l = v.live[p];
            while (!l.empty() && (int32_t) (l.front().step - v.fed) < 0) l.erase(l.begin());
        }
        // The clock of the host, and so far ahead of it that what is pressed here arrives in time
        const double lead = std::min(std::max(transit() + 2.0 - HOST_BACK, 0.0), 6.0);
        const uint32_t next = ahead_due_step(now) + 1;
        const double due_us = ((double) next - lead - (host_clock(us) - (double) us / PERIOD)) * PERIOD;
        const int64_t off = counts((Micros) due_us) - ahead_step_time(next);
        if (v.stands) { }                     // he has stopped his game: so does ours, it runs into its limit
        else if (llabs(off) > sRate / 20) ahead_shift_clock(off);
        else if (next != v.closed + 1) ahead_shift_clock(clamp64(off / 16, -sRate / 6000, sRate / 6000));
        v.closed = next - 1;
    }
    const int did = ahead_work(now);
    Hold hold;
    AheadStamp s;
    bool send = false;
    while (ahead_next_stamp(v.taken, &s)) {
        v.taken = s.number;
        if (!v.in || (int) s.player != v.seat) continue;
        Stamp o;
        o.number = ++v.number, o.step = s.step, o.pad = s.pad, o.held = s.held, o.x = s.touch_x, o.y = s.touch_y, o.pen = s.pen != 0;
        v.mine.push_back(o);
        v.past.push_back(o);
        if (v.past.size() > 200) v.past.pop_front();
        send = true;
    }
    const uint32_t closed = ahead_due_step(now);
    if (closed != v.closed || us - v.last_send > PERIOD) send = true;
    v.closed = closed;
    if (send) v.last_send = us, send_to_host(us);
    if (did & AHEAD_NEW_FINAL) {
        const uint32_t final = ahead_final_step();
        v.at = final;
        while (v.rec_first + 600 < final && v.rec.size() > 1) v.rec.pop_front(), v.rec_first++;
        for (auto &x : v.sums) {
            if (!x.step || (int32_t) (final - x.step) < 0) continue;
            if (sSumStep[x.step % SUMS] == x.step && sSum[x.step % SUMS] != x.sum) {
                note("the game is different after step %u (%08x here, %08x there)", x.step, sSum[x.step % SUMS], x.sum);
                if (++v.again > 3) { end_visit("The games on the two PCs became different."); return did; }
                v.phase = NEEDS_START, v.start.clear(), v.start_step = 0, v.begun = false, sLocal = false;      // from the last start again. The host does not notice
                return did;
            }
            x.step = 0;
        }
    }
    return did;
}
}  // namespace

namespace net {
std::string visit_status() {
    Hold hold;
    static const char *const roles[] = {"off", "host", "seek", "guest"};
    std::string o = "{\"role\":\"" + std::string(roles[(int) sRole]) + "\"";
    auto add = [&](const char *format, ...) {
        char t[300];
        va_list v;
        va_start(v, format);
        vsnprintf(t, sizeof t, format, v);
        va_end(v);
        o += t;
    };
    auto text = [&](const std::string &s) {
        std::string t = "\"";
        for (const char c : s) { if (c == '"' || c == '\\') t += '\\', t += c; else if ((uint8_t) c < 32) t += ' '; else t += c; }
        return t + "\"";
    };
    o += ",\"error\":" + text(sError) + ",\"message\":" + text(sMessage);
    add(",\"blocked\":%s", sBook.blocked(now_us()) ? "true" : "false");
    if (sRole == Role::Host) {
        int coming = 0;
        for (auto &g : sGuest) coming += g.on && g.seat < 0;
        add(",\"open\":%d,\"rivals\":%s,\"runs\":%s,\"listed\":%s,\"code\":\"%s\",\"code_known\":%s,\"coming\":%d,\"free\":%d,\"visitors\":[", sHost.open, sHost.rivals ? "true" : "false", sHost.runs ? "true" : "false",
            sList.on_list() ? "true" : "false", sCode.c_str(), sList.code_known() ? "true" : "false", coming, free_seats());
        bool first = true;
        for (auto &g : sGuest) {
            if (!g.on || g.seat < 0 || g.leaves) continue;
            add("%s{\"seat\":%d,\"rival\":%s,\"ping\":%.0f,\"who\":\"%s\",\"name\":", first ? "" : ",", g.seat, g.letter.rival ? "true" : "false", g.link.rtt / 1000, who_text(g.letter.who).c_str());
            o += text(g.letter.name) + "}";
            first = false;
        }
        o += "]";
    }
    if (sRole == Role::Seek) add(",\"found\":%d,\"asked\":%d,\"failed\":%d,\"looked\":%s,\"code_found\":%s", sSeek.seen, (int) sSeek.tries.size(), (int) sSeek.over.size(), sList.looked() ? "true" : "false", [] { uint8_t k[32]; return sList.code_game(k); }() ? "true" : "false");
    if (sRole == Role::Guest) {
        const auto &v = sVisit;
        const char *state = v.ended ? "ended" : v.follows && v.in ? "playing" : v.follows ? "waiting" : v.too_long ? "too_long" : "catching_up";
        add(",\"state\":\"%s\",\"seat\":%d,\"rival\":%s,\"stands\":%s,\"ping\":%.0f,\"behind\":%d,\"again\":%d,\"deluxe\":%s,\"names\":[", state, v.in ? v.seat : -1, v.rival ? "true" : "false", v.stands ? "true" : "false", v.link.rtt / 1000,
            (int) (v.start_step ? v.have - v.at : 0), v.again, v.start_step && deluxe_on ? "true" : "false");
        for (int p = 0; p < SEATS; p++) o += (p ? "," : "") + text(v.names[p]);
        o += "]";
    }
    static const bool talks = getenv("VISIT_LOG") != nullptr;
    if (talks) {
        o += ",\"book\":" + text(sBook.report()) + ",\"talk\":\"";
        add("start %u final %u rec %u+%u", sHost.start_step, sHost.final, sHost.rec_first, (unsigned) sHost.rec.size());
        for (auto &g : sGuest) if (g.on) add(" | guest phase %d start %u have %u next %u stamps %u closed %u seat %d", g.phase, g.start, g.have, g.next, g.stamp_in, g.closed, g.seat);
        add(" | visit phase %d start %u at %u have %u rec %u+%u begun %d follows %d clocks %d host clock %.1f", sVisit.phase, sVisit.start_step, sVisit.at, sVisit.have, sVisit.rec_first, (unsigned) sVisit.rec.size(), sVisit.begun, sVisit.follows, sVisit.clocks, sVisit.clocks ? host_clock(now_us()) : 0.0);
        o += "\"";
    }
    if (sRole != Role::Off) {                 // for the next start
        o += ",\"known\":\"";
        const auto k = sBook.known();
        for (size_t i = k.size() > 30 ? k.size() - 30 : 0; i < k.size(); i++) o += k[i].text() + " ";
        o += "\"";
    }
    return o + "}";
}
}  // namespace net

extern "C" {
int visit_net_command(const char *line) {
    const std::string all(line), word = all.substr(0, all.find(' ')), rest = all.size() > word.size() ? all.substr(word.size() + 1) : "";
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    Hold hold;
    sRate = f.QuadPart;
    const Micros now = now_us();
    auto hex = [](const std::string &t, uint8_t *out, size_t n) { for (size_t i = 0; i < n; i++) out[i] = i * 2 + 1 < t.size() ? (uint8_t) strtoul(t.substr(i * 2, 2).c_str(), nullptr, 16) : 0; };
    if (word == "name") sName = clean_name(rest).empty() ? "Player" : clean_name(rest);
    else if (word == "who") hex(rest, sWho, 16);
    else if (word == "rom") sRom = (uint32_t) strtoul(rest.substr(0, 8).c_str(), nullptr, 16);
    else if (word == "space") sSpace = rest.substr(0, 60);
    else if (word == "stun") sStun.push_back(rest);
    else if (word == "book") {               // tests: another address book than the real one
        Address a;
        if (Address::parse(rest.c_str(), &a)) sBook.any_address = true, sBook.know(a), sOwnBook = true;
    }
    else if (word == "upnp") sUpnp = rest == "1";
    else if (word == "simulate") {
        sscanf(rest.c_str(), "%lf %lf %lf", &sBad.delay_ms, &sBad.jitter_ms, &sBad.loss);
        sHub.bad.set = sBad;
    } else if (word == "know") {
        for (size_t at = 0; at < rest.size();) {
            const size_t end = std::min(rest.find(' ', at), rest.size());
            Address a;
            if (Address::parse(rest.substr(at, end - at).c_str(), &a)) sBook.know(a);
            at = end + 1;
        }
    } else if (word == "blocked") {
        sBlocked.clear();
        for (size_t at = 0; at + 32 <= rest.size(); at += 33) sBlocked.push_back(rest.substr(at, 32));
    } else if (word == "open") {
        int who = 0, rivals = 0;
        sscanf(rest.c_str(), "%d %d", &who, &rivals);
        sError.clear();
        if (who <= 0 && sRole != Role::Host) return 0;
        if (sRole == Role::Seek || sRole == Role::Guest) return 1;
        if (who > 0 && sRole == Role::Off) {
            close_network();
            if (!open_network()) return 1;
            sRole = Role::Host;
            const auto fresh = decltype(sHost)();
            sHost = fresh;
            for (auto &g : sGuest) g = Guest();
            sList.host();
        }
        sHost.open = who, sHost.rivals = rivals != 0;
        if (who > 0 && sCode.empty()) sCode = game_code(), sList.under_code(sCode);
        if (!sHost.rivals) for (int k = 1; k < HUB_PEERS; k++) if (sGuest[k].on && sGuest[k].letter.rival) drop_guest(k, now, true, Bye::Removed);
        if (who <= 0) {
            for (int k = 1; k < HUB_PEERS; k++) drop_guest(k, now, true, Bye::Closed);
            sCode.clear(), sList.under_code(""), sList.listed(false);
            if (!sHost.remote) sRole = Role::Off, sCloseAt = now + 3000000;
        }
    } else if (word == "remove" || word == "block") {
        const int seat = atoi(rest.c_str());
        for (int k = 1; k < HUB_PEERS; k++)
            if (sGuest[k].on && sGuest[k].seat == seat && seat > 0) {
                if (word == "block") sBlocked.push_back(who_text(sGuest[k].letter.who));
                drop_guest(k, now, true, Bye::Removed);
            }
    } else if (word == "seek" || word == "code") {
        if (sRole == Role::Host || !hw_rom) return 1;
        close_network();
        sError.clear(), sMessage.clear();
        if (!open_network()) return 1;
        sSeek = decltype(sSeek)();
        sSeek.since = now;
        sRole = Role::Seek;
        if (word == "code") {
            if (!is_code(rest.substr(0, 6))) { sError = "code"; return 1; }
            sSeek.by_code = true;
            sList.find_code(rest.substr(0, 6));
        } else sSeek.wish = atoi(rest.c_str()), sList.look(true);
    } else if (word == "display") sVisit.display = rest != "0";
    else if (word == "leave") {
        close_network(true);
        sRole = Role::Off;
    } else return 2;
    return 0;
}
void visit_net_close(void) {
    visit_net_command("leave");
    if (HANDLE t = sThread) {
        sStop = true;
        sThread = nullptr;
        WaitForSingleObject(t, 1000);
        CloseHandle(t);
    }
}

bool visit_net_on(void) { return sRole == Role::Guest || sRole == Role::Host || visit_on; }
bool visit_net_guest(void) { return sRole == Role::Guest; }
bool visit_net_remote(void) { return sRole == Role::Guest || (sRole == Role::Host && sHost.remote != 0); }
bool visit_net_listens(void) { return sRole != Role::Guest || (sVisit.begun && sVisit.follows && !sVisit.ended); }
uint32_t visit_net_bits(int player) {
    if (sRole == Role::Host) return player == 0 && sHost.open > 0 ? (uint32_t) VISIT_OPEN : 0u;
    return sRole == Role::Guest && sVisit.in && player == sVisit.seat ? VISIT_HERE | (sVisit.rival ? (uint32_t) VISIT_RIVAL : 0u) : 0u;
}
int visit_net_seat(void) { return sRole == Role::Guest ? sVisit.in ? sVisit.seat : 1 : 0; }
int visit_net_seats(void) { return sRole == Role::Guest ? 1 : visit_own; }
uint32_t visit_net_confirmed(int player) {
    Hold hold;
    if (sRole == Role::Guest) return sVisit.in && player == sVisit.seat ? ahead_due_step(counts_now()) : sVisit.fed;
    for (auto &g : sGuest) if (g.on && g.seat == player) return g.closed;
    return ahead_due_step(counts_now());
}
void visit_net_config(const AheadConfig *config) { sConfig = *config; }
void visit_net_event(void *event) { sWake = event; }
void visit_net_stands(int on) {
    Hold hold;
    if (sHost.stands == (on != 0)) return;
    sHost.stands = on != 0;
    sHost.clock_at = now_us();
}
void visit_net_after(uint32_t step) {
    bool any = sRole == Role::Guest;
    for (auto &g : sGuest) any |= g.on;
    if (!any) return;
    sSum[step % SUMS] = state_checksum(), sSumStep[step % SUMS] = step;
}

int visit_net_work(int64_t now) {
    if (sRole == Role::Guest) {
        if (sVisit.ended) return 0;
        if (sVisit.begun && sVisit.follows) return follow(now);
        return catch_up(now);
    }
    if (sRole == Role::Host) { Hold hold; host_work(now); }
    const int did = ahead_work(now);
    if (sRole == Role::Host) { Hold hold; host_after(now, did); }
    return did;
}
}
