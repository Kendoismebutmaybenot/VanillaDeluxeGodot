// Everything that reads what other PCs send, with wrong data on purpose: packets of hosts, guests and other guests, address cards, the lines and
// letters of the open list, the answers of the public address book. No network and no game: both are stand-ins below. Built with the address
// checker of the compiler, so every byte that is read or written outside of its place ends the program.
//
//   py -3.12 core/net/build.py read_test       core/build/net/read_test.exe [SEED] [ROUNDS]
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <atomic>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "../udp.h"
#include "../secure.h"
#define private public
#include "../openlist.h"
#undef private
#undef near
#undef far
#undef small
#include "../book.cpp"
#include "../openlist.cpp"
#include "../visit_net.cpp"

// ---------------------------------------------------------------- the game, which is not here
extern "C" {
int visit_on = 1;
int hw_rom_there = 1;
}
static const uint8_t sNoRom[16] = {};
extern "C" {
const uint8_t *hw_rom = sNoRom;
uint32_t hw_frame = 100;
int visit_starts(void) { return 1; }
int visit_started(void *out, int room, uint32_t *step) { if (room < 600) return 0; memset(out, 7, 600); *step = 100; return 600; }
int visit_check(const void *, int size) { return size != 600; }
int visit_begin(const void *, int) { return 0; }
int visit_here(int) { return 1; }
int visit_guest(int) { return 0; }
int visit_first(void) { return 0; }
int visit_rival(int) { return 0; }
int visit_leads(int) { return 1; }
int visit_alone(void) { return 0; }
int visit_fight(int *tries, int *ended) { *tries = 0, *ended = 0; return -1; }
int coop_players = 4;
int coop_campaign(void) { return 1; }
int deluxe_on = 0;
uint32_t state_checksum(void) { return 0; }
uint32_t state_program_id(void) { return 0x1234; }
int state_scene(void) { return 3; }
int state_is_open(void) { return 0; }
void state_close(void) {}
int core_wants_restart(void) { return 0; }
void core_restart(void) {}
int hw_hidden, snd_muted, hw_no_draw;
int snd_ready(void) { return 0; }
void snd_mix(int16_t *, int) {}
void hw_step(uint32_t, int, int) {}
int ahead_start(const AheadConfig *, int64_t) { return 0; }
void ahead_stop(void) {}
int ahead_set_players(uint32_t, uint32_t, int) { return 0; }
void ahead_partner(const AheadStamp *) {}
void ahead_partner_done(uint32_t, uint32_t) {}
uint32_t ahead_due_step(int64_t) { return 200; }
uint32_t ahead_live_step(void) { return 200; }
uint32_t ahead_final_step(void) { return 190; }
int64_t ahead_step_time(uint32_t) { return 0; }
int64_t ahead_next_time(void) { return 0; }
void ahead_shift_clock(int64_t) {}
int ahead_work(int64_t) { return 0; }
int ahead_next_stamp(uint32_t, AheadStamp *) { return 0; }
int ahead_used_input(uint32_t, AheadInput *) { return 1; }
uint32_t ahead_stamp(uint32_t, uint32_t, int, int, int64_t) { return 0; }
void ahead_pause(int, int64_t) {}
void net_status_now(const char *const *, int) {}
}

// ----------------------------------------------------------------
static uint32_t sSeed;
static Random sLuck(1);
static std::vector<std::vector<uint8_t>> sReal[3];               // packets of a host, a guest, another guest
static void collect(const uint8_t *d, int size) {
    const int k = d[0] == FROM_HOST ? 0 : d[0] == FROM_GUEST ? 1 : d[0] == FROM_MATE ? 2 : -1;
    if (k >= 0 && sReal[k].size() < 200) sReal[k].emplace_back(d, d + size);
}
static std::vector<uint8_t> spoil(std::vector<uint8_t> d) {
    const uint32_t how = sLuck.below(10);
    if (how == 0) { d.resize(sLuck.below(1300)); for (auto &b : d) b = (uint8_t) sLuck.next(); return d; }
    for (int i = 1 + (int) sLuck.below(12); i > 0 && !d.empty(); i--) {
        const size_t at = sLuck.below((uint32_t) d.size());
        switch (sLuck.below(6)) {
        case 0: d[at] = (uint8_t) sLuck.next(); break;
        case 1: d[at] = 0xff; break;
        case 2: d[at] = 0; break;
        case 3: d[at] ^= (uint8_t) (1u << sLuck.below(8)); break;
        case 4: if (d.size() < 1200) d.insert(d.begin() + (long) at, (uint8_t) sLuck.next()); break;
        case 5: d.erase(d.begin() + (long) at); break;
        }
    }
    if (how == 1) d.resize(sLuck.below((uint32_t) d.size() + 1));
    return d;
}
// Exactly as large as the packet, so that the address checker sees the first byte behind it
struct Exact {
    uint8_t *p;
    int size;
    explicit Exact(const std::vector<uint8_t> &d) : p(new uint8_t[d.size() ? d.size() : 1]), size((int) d.size()) { if (size) memcpy(p, d.data(), d.size()); }
    ~Exact() { delete[] p; }
};

static void a_guest() {
    sHub.close();
    for (int k = 0; k < HUB_PEERS; k++) sHub.remove_player(k);
    sVisit = Visit();
    sVisit.peer = 7, sVisit.code = "ABCDEF";
    sVisit.id = 3, sVisit.in = sVisit.was_in = true, sVisit.seat = 1, sVisit.count = 1, sVisit.start_step = 100, sVisit.rec_first = 101, sVisit.have = 100;
    for (int i = 0; i < 80; i++) { Rec a; for (int p = 0; p < SEATS; p++) a.pad[p] = (uint32_t) (i / 7 * p), a.x[p] = a.y[p] = -1; sVisit.rec.push_back(a), sVisit.have++; }
    for (int i = 0; i < 12; i++) { Stamp s; s.number = ++sVisit.number, s.step = 181 + (uint32_t) i, s.pad = s.held = (uint32_t) i, s.x = s.y = -1, s.pen = false, s.player = 0; sVisit.mine.push_back(s); }
    for (int i = 0; i < 2; i++) {
        Mate m;
        m.id = (uint8_t) (4 + i), m.peer = 1 + i, m.seat = 2 + i, m.name = "Cora", m.have = 120;
        uint8_t key[32] = {(uint8_t) i};
        sHub.add_pair(m.peer, key, true);
        sVisit.mates.push_back(m);
    }
    sRole = Role::Guest;
}
static void a_host() {
    for (int k = 0; k < HUB_PEERS; k++) sHub.remove_player(k);
    sHost = Host();
    sHost.open = 2, sHost.partners = true, sHost.runs = true, sHost.starts = 1, sHost.start_step = 100, sHost.rec_first = 101, sHost.final = 100;
    sHost.start.assign(600, 7);
    for (int i = 0; i < 90; i++) { Rec a; for (int p = 0; p < SEATS; p++) a.pad[p] = (uint32_t) (i / 5 * p), a.x[p] = a.y[p] = (int16_t) (p == 1 ? 40 : -1); sHost.rec.push_back(a), sHost.final++; }
    sCode = "ABCDEF";
    for (auto &g : sGuest) g = Guest();
    for (int k = 1; k < 4; k++) {
        Guest &g = sGuest[k];
        g.on = g.here = true, g.id = (uint8_t) k, g.name = k == 1 ? "Ben" : "J\xc3\xbcrgen", g.count = 1, g.seat = k < 3 ? k : -1, g.start = 100, g.have = 120, g.phase = (uint8_t) (k == 3 ? NEEDS_START : IS_READY);
        uint8_t key[32] = {(uint8_t) (9 + k)};
        sHub.add_pair(k, key, true);
        Address a;
        Address::parse("192.168.7.9:4000", &a);
        sHub.add_address(k, a);
    }
    sRole = Role::Host;
}

static void packets(int rounds) {
    // real ones first
    sTap = collect;
    Micros now = now_us();
    a_host();
    for (int i = 0; i < 40; i++) for (int k = 1; k < 4; k++) { sHost.members++; sGuest[k].phase = (uint8_t) (i % 3), sGuest[k].have = 100 + (uint32_t) i, sGuest[k].start = i % 5 ? 100 : 0; send_to_guest(k, now); }
    a_guest();
    for (int i = 0; i < 40; i++) sVisit.phase = (uint8_t) (i % 3), send_to_host(now);
    for (int i = 0; i < 10; i++) {                             // as send_to_mates() writes them, which wants a way that is up
        uint8_t d[MAX_PACKET];
        Writer w(d, sizeof d);
        w.u8(FROM_MATE), w.u8(0), w.u8(4 + (uint32_t) (i & 1)), w.u8((uint32_t) i >> 1 & 1), w.u32(sVisit.have);
        put_records(w, sVisit.rec, sVisit.rec_first, 101 + (uint32_t) i * 7, sVisit.have, w.size);
        collect(d, w.at);
    }
    sTap = nullptr;
    printf("real packets: %d of hosts, %d of guests, %d of others\n", (int) sReal[0].size(), (int) sReal[1].size(), (int) sReal[2].size());
    for (auto &r : sReal) if (r.empty()) { printf("FAILED: a kind of packet is missing\n"); exit(1); }
    int whole = 0;
    for (int i = 0; i < rounds; i++) {
        if (i % 400 == 0) a_guest();
        now += 1000 + sLuck.below(300000);
        const bool good = sLuck.below(8) == 0;
        const int kind = sLuck.below(4) ? 0 : 2;
        auto &from = sReal[kind][sLuck.below((uint32_t) sReal[kind].size())];
        const Exact d(good ? from : spoil(from));
        Reader r(d.p, d.size);
        r.u8();
        const uint8_t generation = (uint8_t) r.u8();
        const int peer = kind ? 1 + (int) sLuck.below(2) : sLuck.below(20) ? sVisit.peer : 1;
        sVisit.mates_at = 0;
        if (kind) take_from_mate(peer, r, now); else take_from_host(peer, generation, r, now);
        whole += !r.bad;
        if (sLuck.below(4) == 0) guest_tick(now);
        if (sVisit.mates.size() > 7 || sVisit.knocked.size() > KNOCKS) printf("FAILED: too many\n"), exit(1);
        if (sLuck.below(50) == 0) visit_status();
        sVisit.ended = false, sVisit.take_over = false, sHub.notes.clear();
        if (sVisit.rec.size() > 20000) a_guest();
    }
    printf("guest: %d packets, %d read to the end\n", rounds, whole);
    whole = 0;
    for (int i = 0; i < rounds; i++) {
        if (i % 400 == 0) a_host();
        now += 1000 + sLuck.below(30000);
        auto &from = sReal[1][sLuck.below((uint32_t) sReal[1].size())];
        const Exact d(sLuck.below(8) == 0 ? from : spoil(from));
        Reader r(d.p, d.size);
        r.u8(), r.u8();
        const int peer = 1 + (int) sLuck.below(3);
        if (sGuest[peer].on && !sGuest[peer].leaves) take_from_guest(peer, r, now);
        whole += !r.bad;
        if (sLuck.below(4) == 0) host_work(0), host_after(0, 0);
        if (sLuck.below(8) == 0) for (int k = 1; k < 4; k++) send_to_guest(k, now);
        if (sLuck.below(50) == 0) visit_status();
        sHub.notes.clear();
    }
    printf("host: %d packets, %d read to the end\n", rounds, whole);
}

static void letters(int rounds) {
    Card c;
    c.answer = true;
    Address a;
    Address::parse("80.1.2.3:47653", &a), c.outside.push_back(a);
    Address::parse("192.168.1.7:47653", &a), c.home.push_back(a);
    Address::parse("[2001:db8::1]:47653", &a), c.six.push_back(a);
    const std::string card = write_card(c);
    int good = 0, come = 0, asked = 0;
    for (int i = 0; i < rounds; i++) {
        std::vector<uint8_t> t(card.begin(), card.end());
        t = spoil(t);
        Card out;
        if (i % 4 == 0) t.assign(card.begin(), card.end());
        good += read_card(std::string(t.begin(), t.end()), &out) == CardError::None;
        out.all();
    }
    // Letters to a host: closed as they have to be, with anything in them
    UdpMail mail;
    Book book(mail);
    OpenList list(book);
    list.work_bits = 1;
    list.begin("vd-test-read");
    list.host();
    list.listed(true);
    OpenGame mine;
    mine.free = 3;
    list.set(mine);
    Micros now = now_us();
    a_host();
    for (int i = 0; i < rounds; i++) {
        now += 2000;
        if (i % 500 == 0) a_host(), sGone.clear(), sGuest[2] = Guest(), sGuest[3] = Guest();
        if (list.letters_[0] == 0) list.tick(now);
        uint8_t secret[32], own[32], shared[32], words[32], plain[LETTER_PLAIN] = {};
        random_bytes(secret, 32);
        crypto_x25519_public_key(own, secret);
        shared_key(shared, secret, list.key(), own, list.key());
        Writer w(plain, sizeof plain);
        const uint8_t who[32] = {(uint8_t) sLuck.below(3), (uint8_t) sLuck.below(5)};
        w.u8(1), w.u8(sLuck.below(2)), w.u32(0x1234), w.u32(0), w.raw(who, 32), w.u8(3), w.raw("Bob", 3), w.raw("ABCDEF", 6), w.u8(1 + sLuck.below(3));
        w.u8((uint32_t) card.size()), w.raw(card.data(), (int) card.size());
        if (sLuck.below(4)) for (int k = 1 + (int) sLuck.below(10); k > 0; k--) plain[sLuck.below(sizeof plain)] = (uint8_t) sLuck.next();
        if (sLuck.below(20) == 0) for (auto &b : plain) b = (uint8_t) sLuck.next();
        hash_key(words, shared, "letter", nullptr, 0);
        std::vector<uint8_t> note(own, own + 32);
        seal(note, words, plain, sizeof plain);
        if (sLuck.below(10) == 0) note = spoil(note);
        Book::News n;
        n.shelf = list.letters_[0], n.note = note;
        book.news_.push_back(n);
        list.tick(now);
        OpenList::Ask ask;
        while (list.ask(&ask)) {
            asked++;
            const size_t before = sHub.notes.size();
            hear_letter(ask, now);
            for (size_t k = before; k < sHub.notes.size(); k++) come += sHub.notes[k] == "a letter: he may come";
            for (const char ch : ask.letter.name) if ((uint8_t) ch < 32) printf("FAILED: a name with signs that cannot be shown\n"), exit(1);
        }
        for (int k = 4; k < HUB_PEERS; k++) if (sLuck.below(3) == 0) drop_guest(k, now);
        // The page of the list: any bytes, and lines that are nearly right
        if (!list.pages_.empty()) {
            std::vector<uint8_t> page((size_t) LINE * (1 + sLuck.below(26)));
            for (auto &b : page) b = (uint8_t) sLuck.next();
            for (size_t at = 0; at + LINE <= page.size(); at += LINE) { const uint32_t t = (uint32_t) (wall_clock() / 1000) - sLuck.below(300); memcpy(&page[at + 32], &t, 4); }
            if (sLuck.below(3) == 0) page.resize(sLuck.below((uint32_t) page.size()));
            Book::News p;
            p.shelf = list.pages_[0].shelf, p.note = page;
            list.take_page(list.pages_[0], p);
            list.games(now);
        }
        sHub.notes.clear();
    }
    printf("cards: %d, %d good. Letters: %d, %d read, %d let in\n", rounds, good, rounds, asked, come);
    if (come < rounds / 20) printf("FAILED: too few letters came through\n"), exit(1);
}

static void answers(int rounds) {                              // of the address book, in its own way of writing (bencode)
    UdpMail mail;
    Book book(mail);
    book.any_address = true;
    uint8_t seed[32] = {5};
    const int shelf = book.open(seed, "x");
    book.watch(shelf, 1000000);
    Address from;
    Address::parse("10.1.2.3:6881", &from);
    int taken = 0;
    for (int i = 0; i < rounds; i++) {
        Book::Question q;
        q.number = (uint16_t) (i & 0xffff), q.shelf = shelf, q.to = from, q.at = now_us(), q.kind = Book::Question::Look;
        book.asked_.clear(), book.asked_.push_back(q);
        std::string t = "d1:rd2:id20:";
        for (int k = 0; k < 20; k++) t += (char) sLuck.next();
        t += "1:k32:" + std::string((const char *) book.shelf_[0].key, 32) + "5:nodes52:";
        for (int k = 0; k < 52; k++) t += (char) sLuck.next();
        t += "3:seqi5e3:sig64:" + std::string(64, 's') + "5:token4:abcd1:v11:9:hello you5:extrali1ee";
        t += "e1:t2:";
        t += (char) (q.number >> 8), t += (char) (q.number & 0xff);
        t += "1:y1:re";
        const std::vector<uint8_t> good(t.begin(), t.end());
        const Exact d(sLuck.below(10) ? spoil(good) : good);
        const int before = book.answers_;
        book.take(from, d.p, d.size, now_us());
        taken += book.answers_ != before;
        // Lists in lists in lists
        if (i % 1000 == 0) { std::vector<uint8_t> deep(1 + sLuck.below(1400), sLuck.below(2) ? 'l' : 'd'); const Exact e(deep); book.take(from, e.p, e.size, now_us()); }
        if (book.shelf_[0].places.size() > 300) printf("FAILED: too many places\n"), exit(1);
        Book::News n;
        while (book.news(&n));
    }
    printf("answers of the address book: %d, %d read\n", rounds, taken);
    if (taken < rounds / 20) printf("FAILED: too few answers came through\n"), exit(1);
}

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    sRate = f.QuadPart;
    sSeed = argc > 1 ? (uint32_t) atoi(argv[1]) : 1;
    const int rounds = argc > 2 ? atoi(argv[2]) : 100000;
    sLuck = Random(sSeed);
    const Micros at = now_us();
    auto took = [&](const char *what) { printf("  %s: %.1f s\n", what, (double) (now_us() - at) / 1e6); };
    packets(rounds);
    took("packets");
    letters(rounds / 10);
    took("letters");
    answers(rounds);
    took("answers");
    printf("fine, seed %u\n", sSeed);
    fflush(nullptr);
    TerminateProcess(GetCurrentProcess(), 0);
}
