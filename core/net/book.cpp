// See book.h
#include "book.h"
#include <stdio.h>
#include <time.h>
#include <algorithm>
#include "secure.h"
extern "C" {
#include "third_party/monocypher/monocypher.h"
}

namespace net {

static int64_t clock_of_pc() { return (int64_t) time(nullptr) * 1000; }
int64_t (*wall_clock)() = clock_of_pc;

// ---------------------------------------------------------------- the two hashes of the book
void sha1(uint8_t out[20], const uint8_t *d, size_t n) {
    uint32_t h[5] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
    std::vector<uint8_t> m(d, d + n);
    m.push_back(128);
    while (m.size() % 64 != 56) m.push_back(0);
    for (int i = 7; i >= 0; i--) m.push_back((uint8_t) ((uint64_t) n * 8 >> (8 * i)));
    auto turn = [](uint32_t v, int k) { return v << k | v >> (32 - k); };
    for (size_t at = 0; at < m.size(); at += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t) m[at + i * 4] << 24 | (uint32_t) m[at + i * 4 + 1] << 16 | (uint32_t) m[at + i * 4 + 2] << 8 | m[at + i * 4 + 3];
        for (int i = 16; i < 80; i++) w[i] = turn(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], e = h[3], f = h[4];
        for (int i = 0; i < 80; i++) {
            const uint32_t k = i < 20 ? ((b & c) | (~b & e)) + 0x5a827999 : i < 40 ? (b ^ c ^ e) + 0x6ed9eba1 : i < 60 ? ((b & c) | (b & e) | (c & e)) + 0x8f1bbcdc : (b ^ c ^ e) + 0xca62c1d6;
            const uint32_t t = turn(a, 5) + k + f + w[i];
            f = e, e = c, c = turn(b, 30), b = a, a = t;
        }
        h[0] += a, h[1] += b, h[2] += c, h[3] += e, h[4] += f;
    }
    for (int i = 0; i < 20; i++) out[i] = (uint8_t) (h[i / 4] >> (24 - i % 4 * 8));
}

static const uint64_t K512[80] = {
    0x428a2f98d728ae22ull, 0x7137449123ef65cdull, 0xb5c0fbcfec4d3b2full, 0xe9b5dba58189dbbcull, 0x3956c25bf348b538ull, 0x59f111f1b605d019ull, 0x923f82a4af194f9bull, 0xab1c5ed5da6d8118ull,
    0xd807aa98a3030242ull, 0x12835b0145706fbeull, 0x243185be4ee4b28cull, 0x550c7dc3d5ffb4e2ull, 0x72be5d74f27b896full, 0x80deb1fe3b1696b1ull, 0x9bdc06a725c71235ull, 0xc19bf174cf692694ull,
    0xe49b69c19ef14ad2ull, 0xefbe4786384f25e3ull, 0x0fc19dc68b8cd5b5ull, 0x240ca1cc77ac9c65ull, 0x2de92c6f592b0275ull, 0x4a7484aa6ea6e483ull, 0x5cb0a9dcbd41fbd4ull, 0x76f988da831153b5ull,
    0x983e5152ee66dfabull, 0xa831c66d2db43210ull, 0xb00327c898fb213full, 0xbf597fc7beef0ee4ull, 0xc6e00bf33da88fc2ull, 0xd5a79147930aa725ull, 0x06ca6351e003826full, 0x142929670a0e6e70ull,
    0x27b70a8546d22ffcull, 0x2e1b21385c26c926ull, 0x4d2c6dfc5ac42aedull, 0x53380d139d95b3dfull, 0x650a73548baf63deull, 0x766a0abb3c77b2a8ull, 0x81c2c92e47edaee6ull, 0x92722c851482353bull,
    0xa2bfe8a14cf10364ull, 0xa81a664bbc423001ull, 0xc24b8b70d0f89791ull, 0xc76c51a30654be30ull, 0xd192e819d6ef5218ull, 0xd69906245565a910ull, 0xf40e35855771202aull, 0x106aa07032bbd1b8ull,
    0x19a4c116b8d2d0c8ull, 0x1e376c085141ab53ull, 0x2748774cdf8eeb99ull, 0x34b0bcb5e19b48a8ull, 0x391c0cb3c5c95a63ull, 0x4ed8aa4ae3418acbull, 0x5b9cca4f7763e373ull, 0x682e6ff3d6b2b8a3ull,
    0x748f82ee5defb2fcull, 0x78a5636f43172f60ull, 0x84c87814a1f0ab72ull, 0x8cc702081a6439ecull, 0x90befffa23631e28ull, 0xa4506cebde82bde9ull, 0xbef9a3f7b2c67915ull, 0xc67178f2e372532bull,
    0xca273eceea26619cull, 0xd186b8c721c0c207ull, 0xeada7dd6cde0eb1eull, 0xf57d4f7fee6ed178ull, 0x06f067aa72176fbaull, 0x0a637dc5a2c898a6ull, 0x113f9804bef90daeull, 0x1b710b35131c471bull,
    0x28db77f523047d84ull, 0x32caab7b40c72493ull, 0x3c9ebe0a15c9bebcull, 0x431d67c49c100d4cull, 0x4cc5d4becb3e42b6ull, 0x597f299cfc657e2aull, 0x5fcb6fab3ad6faecull, 0x6c44198c4a475817ull};

void sha512(uint8_t out[64], const uint8_t *d, size_t n) {
    uint64_t h[8] = {0x6a09e667f3bcc908ull, 0xbb67ae8584caa73bull, 0x3c6ef372fe94f82bull, 0xa54ff53a5f1d36f1ull, 0x510e527fade682d1ull, 0x9b05688c2b3e6c1full, 0x1f83d9abfb41bd6bull, 0x5be0cd19137e2179ull};
    std::vector<uint8_t> m(d, d + n);
    m.push_back(128);
    while (m.size() % 128 != 112) m.push_back(0);
    m.insert(m.end(), 8, 0);                  // the length has 16 bytes
    for (int i = 7; i >= 0; i--) m.push_back((uint8_t) ((uint64_t) n * 8 >> (8 * i)));
    auto turn = [](uint64_t v, int k) { return v >> k | v << (64 - k); };
    for (size_t at = 0; at < m.size(); at += 128) {
        uint64_t w[80], s[8];
        for (int i = 0; i < 16; i++) {
            w[i] = 0;
            for (int k = 0; k < 8; k++) w[i] = w[i] << 8 | m[at + (size_t) (i * 8 + k)];
        }
        for (int i = 16; i < 80; i++) w[i] = w[i - 16] + (turn(w[i - 15], 1) ^ turn(w[i - 15], 8) ^ w[i - 15] >> 7) + w[i - 7] + (turn(w[i - 2], 19) ^ turn(w[i - 2], 61) ^ w[i - 2] >> 6);
        memcpy(s, h, sizeof s);
        for (int i = 0; i < 80; i++) {
            const uint64_t t = s[7] + (turn(s[4], 14) ^ turn(s[4], 18) ^ turn(s[4], 41)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + K512[i] + w[i];
            const uint64_t u = (turn(s[0], 28) ^ turn(s[0], 34) ^ turn(s[0], 39)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
            s[7] = s[6], s[6] = s[5], s[5] = s[4], s[4] = s[3] + t, s[3] = s[2], s[2] = s[1], s[1] = s[0], s[0] = t + u;
        }
        for (int i = 0; i < 8; i++) h[i] += s[i];
    }
    for (int i = 0; i < 64; i++) out[i] = (uint8_t) (h[i / 8] >> (56 - i % 8 * 8));
}

// ---------------------------------------------------------------- signatures: the parts of Monocypher with the hash of the standard
static void parts(uint8_t scalar[32], uint8_t rest[32], const uint8_t seed[32]) {
    uint8_t h[64];
    sha512(h, seed, 32);
    crypto_eddsa_trim_scalar(scalar, h);
    memcpy(rest, h + 32, 32);
    crypto_wipe(h, sizeof h);
}
void sign_key(uint8_t open_key[32], const uint8_t seed[32]) {
    uint8_t a[32], rest[32];
    parts(a, rest, seed);
    crypto_eddsa_scalarbase(open_key, a);
}
static void hash_of(uint8_t out[32], const uint8_t *a, const uint8_t *b, const uint8_t *d, size_t n) {
    std::vector<uint8_t> all;
    if (a) all.insert(all.end(), a, a + 32);
    if (b) all.insert(all.end(), b, b + 32);
    all.insert(all.end(), d, d + n);
    uint8_t h[64];
    sha512(h, all.data(), all.size());
    crypto_eddsa_reduce(out, h);
}
void sign(uint8_t signature[64], const uint8_t seed[32], const uint8_t *d, size_t n) {
    uint8_t a[32], rest[32], open_key[32], r[32], h[32];
    parts(a, rest, seed);
    crypto_eddsa_scalarbase(open_key, a);
    hash_of(r, rest, nullptr, d, n);
    crypto_eddsa_scalarbase(signature, r);
    hash_of(h, signature, open_key, d, n);
    crypto_eddsa_mul_add(signature + 32, h, a, r);
    crypto_wipe(a, sizeof a);
    crypto_wipe(r, sizeof r);
}
bool sign_check(const uint8_t signature[64], const uint8_t open_key[32], const uint8_t *d, size_t n) {
    uint8_t h[32];
    hash_of(h, signature, open_key, d, n);
    return crypto_eddsa_check_equation(signature, open_key, h) == 0;
}

// ---------------------------------------------------------------- how the book writes: bencode
namespace {
enum {
    SIDE = 8,            // a shelf is searched until the eight places nearest to it have answered
    COPIES = 10,         // and written to some more
    LOOK = 10,           // so many are asked again and again while a note is waited for
    AT_ONCE = 8,
    MOST_PLACES = 120,
    MOST_TOLD = 64,
};
const Micros PATIENCE = 1500000,       // for one answer
             SLOW = 350000,            // after that others are asked, too
             KEEP = 25000000,          // a note is written again after this time
             SILENT = 9000000;         // so long without any answer: blocked

struct Part { const uint8_t *p = nullptr; int size = 0; explicit operator bool() const { return p; } };      // one thing, as it was written

// Where the thing that begins at `at` ends, 0 = not readable
int end_of(const uint8_t *d, int size, int at, int deep = 0) {
    if (at >= size || deep > 6) return 0;
    if (d[at] == 'i') {
        int e = at + 1;
        while (e < size && e < at + 22 && d[e] != 'e') e++;
        return e < size && d[e] == 'e' && e > at + 1 ? e + 1 : 0;
    }
    if (d[at] == 'd' || d[at] == 'l') {
        const bool dict = d[at] == 'd';
        at++;
        for (int n = 0; at < size && d[at] != 'e'; n++) {
            if (n > 200 || (dict && n % 2 == 0 && (d[at] < '0' || d[at] > '9'))) return 0;
            at = end_of(d, size, at, deep + 1);
            if (!at) return 0;
        }
        return at < size ? at + 1 : 0;
    }
    int n = 0, digits = 0;
    while (at < size && d[at] >= '0' && d[at] <= '9' && digits < 5) n = n * 10 + d[at++] - '0', digits++;
    if (!digits || at >= size || d[at] != ':') return 0;
    return n <= size - at - 1 ? at + 1 + n : 0;
}
// The value of a name in a dictionary
Part value(const Part &dict, const char *name) {
    if (!dict || dict.size < 2 || dict.p[0] != 'd') return {};
    const int want = (int) strlen(name);
    for (int at = 1; at < dict.size && dict.p[at] != 'e';) {
        const int k = end_of(dict.p, dict.size, at), v = k ? end_of(dict.p, dict.size, k) : 0;
        if (!v) return {};
        if (k - at > want && !memcmp(dict.p + k - want, name, (size_t) want) && dict.p[k - want - 1] == ':') return {dict.p + k, v - k};
        at = v;
    }
    return {};
}
Part words(const Part &v) {                  // the bytes of a text
    if (!v || v.p[0] < '0' || v.p[0] > '9') return {};
    const uint8_t *c = (const uint8_t *) memchr(v.p, ':', (size_t) v.size);
    return c ? Part{c + 1, (int) (v.p + v.size - c - 1)} : Part{};
}
bool number(const Part &v, int64_t *out) {
    if (!v || v.p[0] != 'i') return false;
    const std::string t((const char *) v.p + 1, (size_t) v.size - 2);
    *out = strtoll(t.c_str(), nullptr, 10);
    return true;
}
std::string text(const void *d, size_t n) { return std::to_string(n) + ":" + std::string((const char *) d, n); }
std::string text(const char *s) { return text(s, strlen(s)); }
std::string whole(int64_t v) { return "i" + std::to_string(v) + "e"; }

uint64_t mark_of(const uint8_t *d, size_t n) {
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++) h = (h ^ d[i]) * 1099511628211ull;
    return h;
}
// What a note is signed as
std::string signed_as(const std::string &salt, int64_t count, const std::string &note) {
    return (salt.empty() ? "" : "4:salt" + text(salt.data(), salt.size())) + "3:seq" + whole(count) + "1:v" + note;
}
}  // namespace

// ---------------------------------------------------------------- shelves
bool Book::may_ask(const Address &a) const { return a.v4() && a.ok() && (any_address || !a.home()); }

void Book::know(const Address &a) {
    if (!may_ask(a)) return;
    good_.erase(std::remove(good_.begin(), good_.end(), a), good_.end());
    good_.push_back(a);
    while (good_.size() > 80) good_.pop_front();
}
std::vector<Address> Book::known() const { return std::vector<Address>(good_.end() - (long) std::min(good_.size(), (size_t) 60), good_.end()); }

Book::Shelf *Book::find(int number) {
    for (auto &s : shelf_) if (s.number == number) return &s;
    return nullptr;
}
int Book::open(const uint8_t seed[32], const std::string &salt) {
    if (!on_) random_bytes(me_, sizeof me_), on_ = true;
    Shelf s;
    s.number = next_shelf_++;
    memcpy(s.seed, seed, 32);
    s.salt = salt;
    sign_key(s.key, seed);
    std::vector<uint8_t> t(s.key, s.key + 32);
    t.insert(t.end(), salt.begin(), salt.end());
    sha1(s.target, t.data(), t.size());
    // Somebody near may be known already from another shelf: that saves the first questions
    shelf_.push_back(s);
    return s.number;
}
void Book::close(int shelf) {
    for (size_t i = 0; i < shelf_.size(); i++) if (shelf_[i].number == shelf) shelf_.erase(shelf_.begin() + (long) i--);
    for (size_t i = 0; i < asked_.size(); i++) if (asked_[i].shelf == shelf) asked_.erase(asked_.begin() + (long) i--);
    for (size_t i = 0; i < news_.size(); i++) if (news_[i].shelf == shelf) news_.erase(news_.begin() + (long) i--);
}
void Book::close_all() { shelf_.clear(), asked_.clear(), news_.clear(), began_ = 0, answers_ = 0; }
void Book::watch(int shelf, Micros pause) {
    if (Shelf *s = find(shelf)) {
        if (pause && !s->pause) s->next = 0;
        s->pause = pause;
    }
}
void Book::write(int shelf, const std::vector<uint8_t> &note) {
    Shelf *s = find(shelf);
    if (!s || note.size() > LARGEST || (s->writes && s->note == note)) return;
    s->note = note;
    s->writes = s->changed = true;
    s->stored = 0;
}
int Book::stored(int shelf) const { for (auto &s : shelf_) if (s.number == shelf) return s.stored; return 0; }
int Book::looks(int shelf) const { for (auto &s : shelf_) if (s.number == shelf) return s.ended; return 0; }
int64_t Book::newest(int shelf) const { for (auto &s : shelf_) if (s.number == shelf) return s.newest; return 0; }
int64_t Book::written(int shelf) const { for (auto &s : shelf_) if (s.number == shelf) return s.changed ? INT64_MAX : s.count; return 0; }
bool Book::news(News *out) {
    if (news_.empty()) return false;
    *out = news_.front();
    news_.pop_front();
    return true;
}
bool Book::blocked(Micros now) const { return began_ && !answers_ && now - began_ > SILENT; }

std::string Book::report() const {
    std::string o;
    for (auto &s : shelf_) {
        int yes = 0, no = 0, keeps = 0;
        for (auto &p : s.places) yes += p.state == Place::Answered, no += p.state == Place::Silent, keeps += !p.token.empty();
        o += "[" + std::to_string(s.number) + " " + s.salt.substr(0, 4) + ": " + std::to_string(s.ended) + " looks, " + std::to_string(s.places.size()) + " places, " + std::to_string(yes) + " answered, " + std::to_string(no) + " silent, " +
             std::to_string(keeps) + " keep notes" + (s.writes ? ", " + std::to_string(s.stored) + " took ours" : "") + ", " + std::to_string(s.told.size()) + " notes seen] ";
    }
    return o;
}
void Book::sign_note(Shelf &s) {
    const int64_t now = wall_clock();
    s.count = std::max(std::max(now, s.count + 1), s.newest < now + 86400000 ? s.newest + 1 : 0);
    const std::string t = signed_as(s.salt, s.count, text(s.note.data(), s.note.size()));
    sign(s.signature, s.seed, (const uint8_t *) t.data(), t.size());
    s.changed = false;
}

// ---------------------------------------------------------------- questions
void Book::ask(Shelf &s, const Address &to, Question::Kind kind, Place *p, Micros now) {
    if (!++next_) next_ = 1;
    const uint8_t two[2] = {(uint8_t) (next_ >> 8), (uint8_t) next_};
    std::string a = "d1:ad2:id" + text(me_, 20);
    if (kind == Question::Write) {
        a += "1:k" + text(s.key, 32);
        if (!s.salt.empty()) a += "4:salt" + text(s.salt.data(), s.salt.size());
        a += "3:seq" + whole(s.count) + "3:sig" + text(s.signature, 64) + "5:token" + text(p->token.data(), p->token.size()) + "1:v" + text(s.note.data(), s.note.size());
    } else a += "6:target" + text(s.target, 20);
    a += "e1:q" + text(kind == Question::Look ? "get" : kind == Question::Way ? "find_node" : "put") + "2:roi1e1:t" + text(two, 2) + "1:y1:qe";
    asked_.push_back({next_, s.number, to, now, kind});
    if (asked_.size() > 600) asked_.pop_front();
    mail_.send(to, (const uint8_t *) a.data(), (int) a.size());
    sent_++;
}

int Book::put(Shelf &s, Micros now) {
    if (s.changed) sign_note(s);
    int n = 0;
    for (auto &p : s.places)
        if (p.state == Place::Answered && !p.token.empty() && n < COPIES) ask(s, p.at, Question::Write, &p, now), n++;
    s.wrote = now;
    return n;
}

void Book::go_on(Shelf &s, Micros now) {
    if (!s.busy) {
        if (s.writes && s.changed && s.ended && now - s.wrote > 300000) {       // the way is known: at once
            s.stored = 0;
            if (put(s, now) >= SIDE / 2) s.next = std::min(s.next, now + 2000000);
            else s.next = now;
        }
        if (now < s.next || (!s.writes && !s.pause)) return;
        if (good_.empty()) return;
        s.busy = true;
        s.began = now;
        s.found = 0;
        // The nearest places of the last time are asked again, and some others in case they are gone
        std::vector<Place> near;
        for (auto &p : s.places) if (p.state == Place::Answered && near.size() < LOOK) near.push_back(p);
        s.quick = near.size() >= SIDE && ++s.turns % 8 != 0;
        s.places = near;
        s.seen.clear();
        for (auto &p : s.places) p.state = Place::New, s.seen.push_back(p.at);
        if (near.size() < SIDE)
            for (size_t i = good_.size(), n = 0; i > 0 && n < 12; i--, n++) ask(s, good_[i - 1], Question::Way, nullptr, now);
    }
    // From the nearest outwards. Who does not answer soon is not waited for: the next one takes his turn, and his answer still counts
    int asked = 0, best = 0, open = 0, waits = 0, answered = 0;
    for (auto &p : s.places) asked += p.state == Place::Asked && now - p.since <= SLOW, waits += p.state <= Place::Asked, answered += p.state == Place::Answered;
    for (auto &q : asked_) waits += q.shelf == s.number && q.kind == Question::Way;
    for (size_t i = 0; i < s.places.size(); i++) {
        Place &p = s.places[i];
        if (p.state == Place::Silent || (p.state == Place::Asked && now - p.since > SLOW)) continue;
        if (++best > (s.quick ? (int) LOOK : (int) SIDE)) break;
        open += p.state != Place::Answered;
        if (p.state == Place::New && (asked < AT_ONCE || s.quick)) {
            p.state = Place::Asked;
            p.since = now;
            asked++;
            ask(s, p.at, Question::Look, &p, now);
        }
    }
    const bool over = (best >= SIDE && !open) || (!waits && answered) || (s.quick && now - s.began > 700000) || now - s.began > 7000000 || (!s.writes && s.found && now - s.found > 400000);
    if (!over) {
        if (s.writes && now - s.wrote > 900000 && now - s.began > 900000 && !s.quick) put(s, now);      // where the way has led so far, so that it can be found early
        return;
    }
    s.busy = false;
    s.ended++;
    s.next = now + (s.pause ? s.pause : KEEP);
    if (s.writes && (s.changed || now - s.wrote > KEEP || s.stored < SIDE / 2)) {
        s.stored = 0;
        if (put(s, now) < SIDE / 2) s.next = std::min(s.next, now + 1500000);
    }
}

// ---------------------------------------------------------------- answers
void Book::more(Shelf &s, const uint8_t *list, int size) {
    for (int i = 0; i + 26 <= size && i < 26 * 32; i += 26) {
        Place p;
        memcpy(p.id, list + i, 20);
        p.at.ip[10] = p.at.ip[11] = 0xff;
        memcpy(p.at.ip + 12, list + i + 20, 4);
        p.at.port = (uint16_t) (list[i + 24] << 8 | list[i + 25]);
        if (s.seen.size() > 1500) return;           // of one search. Somebody makes them up
        if (!may_ask(p.at) || std::find(s.seen.begin(), s.seen.end(), p.at) != s.seen.end()) continue;
        s.seen.push_back(p.at);
        for (int k = 0; k < 20; k++) p.away[k] = p.id[k] ^ s.target[k];
        const auto at = std::lower_bound(s.places.begin(), s.places.end(), p, [](const Place &a, const Place &b) { return memcmp(a.away, b.away, 20) < 0; });
        s.places.insert(at, p);
    }
    if (s.places.size() > MOST_PLACES) s.places.resize(MOST_PLACES);
}

void Book::take(const Address &from, const uint8_t *d, int size, Micros now) {
    if (size < 8 || d[0] != 'd' || end_of(d, size, 0) == 0) return;
    const Part all{d, size}, t = words(value(all, "t"));
    if (!t || t.size != 2) return;
    const uint16_t n = (uint16_t) (t.p[0] << 8 | t.p[1]);
    size_t i = 0;
    while (i < asked_.size() && !(asked_[i].number == n && asked_[i].to == from)) i++;
    if (i == asked_.size()) return;
    const Question q = asked_[i];
    asked_.erase(asked_.begin() + (long) i);
    answers_++;
    last_answer_ = now;
    Shelf *s = find(q.shelf);
    if (!s) return;
    Place *p = nullptr;
    for (auto &o : s->places) if (o.at == from) p = &o;
    const Part r = value(all, "r");
    if (!r) {                                         // it does not keep notes, or did not take ours. It may still know others
        if (p && q.kind == Question::Look) p->state = Place::Answered, p->token.clear(), ask(*s, from, Question::Way, nullptr, now);
        return;
    }
    know(from);
    if (q.kind == Question::Write) { s->stored++; return; }
    if (p && q.kind == Question::Look) {
        p->state = Place::Answered;
        const Part token = words(value(r, "token"));
        p->token = token && token.size <= 64 ? std::string((const char *) token.p, (size_t) token.size) : "";
    }
    const Part v = value(r, "v"), k = words(value(r, "k")), sig = words(value(r, "sig")), note = words(v);
    int64_t count = 0;
    if (note && k && k.size == 32 && !memcmp(k.p, s->key, 32) && sig && sig.size == 64 && number(value(r, "seq"), &count) && count >= 0) {
        const uint64_t mark = mark_of(sig.p, 64);
        if (std::find(s->told.begin(), s->told.end(), mark) == s->told.end()) {
            const std::string m = signed_as(s->salt, count, std::string((const char *) v.p, (size_t) v.size));
            if (sign_check(sig.p, s->key, (const uint8_t *) m.data(), m.size())) {
                s->told.push_back(mark);
                if (s->told.size() > MOST_TOLD) s->told.erase(s->told.begin());
                const bool own = s->writes && note.size == (int) s->note.size() && !memcmp(note.p, s->note.data(), s->note.size());
                s->newest = std::max(s->newest, count);
                if (!own && s->pause && news_.size() < 200) news_.push_back({s->number, count, std::vector<uint8_t>(note.p, note.p + note.size)});
            }
        }
        if (!s->found) s->found = now;
    }
    const Part nodes = words(value(r, "nodes"));
    if (nodes) more(*s, nodes.p, nodes.size);
}

void Book::tick(Micros now) {
    if (!on_ || shelf_.empty()) return;
    if (!began_) began_ = now;
    uint8_t d[2048];
    Address from;
    for (int i = 0; i < 60; i++) {
        const int n = mail_.receive(&from, d, sizeof d);
        if (!n) break;
        take(from, d, n, now);
    }
    while (!asked_.empty() && now - asked_.front().at > PATIENCE) {
        const Question q = asked_.front();
        asked_.pop_front();
        if (q.kind != Question::Look) continue;
        if (Shelf *s = find(q.shelf))
            for (auto &p : s->places) if (p.at == q.to && p.state == Place::Asked) p.state = Place::Silent;
    }
    for (auto &s : shelf_) go_on(s, now);
}

}  // namespace net
