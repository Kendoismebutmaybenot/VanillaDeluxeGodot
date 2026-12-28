// The public address book that file sharing programs keep together (Mainline DHT, BEP 5, 43 and 44): small notes lie there for a while,
// without a server and without an account. A note lies on a shelf. Whoever has the key of a shelf can write there, and the last one
// who writes counts; whoever knows its place can read it. What the notes say is openlist.h. The same book is used by the room codes
// (scripts/net/notes/net_notes.gd), but this one works while a game runs and costs the display nothing.
//
// Nothing goes out before the first shelf is opened. Everything runs on the thread that calls tick().
#pragma once
#include <deque>
#include <string>
#include <vector>
#include "udp.h"

namespace net {

extern int64_t (*wall_clock)();                // milliseconds since 1970. Tests have a time of their own
void sha1(uint8_t out[20], const uint8_t *d, size_t n);
void sha512(uint8_t out[64], const uint8_t *d, size_t n);
// Ed25519 signatures (RFC 8032), as the book wants them. seed: 32 bytes that nobody else knows
void sign_key(uint8_t open_key[32], const uint8_t seed[32]);
void sign(uint8_t signature[64], const uint8_t seed[32], const uint8_t *d, size_t n);
bool sign_check(const uint8_t signature[64], const uint8_t open_key[32], const uint8_t *d, size_t n);

// Moves the packets: a socket of this PC, or a made-up book in tests (tests/fake_book.h)
struct Mail {
    virtual ~Mail() {}
    virtual void send(const Address &to, const uint8_t *data, int size) = 0;
    virtual int receive(Address *from, uint8_t *out, int room) = 0;         // 0 = nothing there
};
struct UdpMail : Mail {
    Udp udp;
    void send(const Address &to, const uint8_t *data, int size) override { udp.send(to, data, size); }
    int receive(Address *from, uint8_t *out, int room) override { return udp.receive(from, out, room); }
};

class Book {
public:
    enum { LARGEST = 960 };                      // bytes of a note, the book takes 1000 with their length
    explicit Book(Mail &mail) : mail_(mail) {}
    bool any_address = false;                    // tests: also addresses that are only valid at home

    void know(const Address &a);                 // somebody who may know the way
    std::vector<Address> known() const;          // those who answered, for the next start

    // seed: the key of the shelf. salt: many shelves with one key, up to 40 letters
    int open(const uint8_t seed[32], const std::string &salt);
    void close(int shelf);
    void close_all();
    void watch(int shelf, Micros pause);         // look again after so long. 0 = do not look
    void write(int shelf, const std::vector<uint8_t> &note);          // stays there until close(). Another text takes its place at once
    void erase(int shelf) { write(shelf, std::vector<uint8_t>()); }   // an empty note
    // Something that was found: every different note once, also when several lie there at the same time in different places
    struct News { int shelf = 0; int64_t number = 0; std::vector<uint8_t> note; };
    bool news(News *out);
    int stored(int shelf) const;                 // the note lies at so many places. 0 = not yet
    int looks(int shelf) const;                  // how often a search has come to its end
    bool blocked(Micros now) const;              // nobody in the book answers: some networks forbid it
    int64_t newest(int shelf) const;             // the highest number that was seen on a shelf
    int64_t written(int shelf) const;            // the number of the own note

    void tick(Micros now);
    std::string report() const;                  // numbers only, for logs
    int answers() const { return answers_; }
    int sent() const { return sent_; }

private:
    struct Place {
        uint8_t id[20], away[20];                // away: distance to the shelf
        Address at;
        enum { New, Asked, Answered, Silent } state = New;
        Micros since = 0;
        std::string token;
    };
    struct Shelf {
        int number = 0;
        uint8_t seed[32], key[32], target[20];
        std::string salt;
        std::vector<Place> places;               // the nearest first
        std::vector<Address> seen;
        bool busy = false, quick = false;
        Micros began = 0, next = 0, pause = 0, found = 0, wrote = 0;
        int turns = 0, ended = 0;
        bool writes = false, changed = false;
        std::vector<uint8_t> note;
        int64_t count = 0, newest = 0;           // number of the own note, highest number seen
        uint8_t signature[64];
        int stored = 0, storing = 0;
        std::vector<uint64_t> told;              // notes that were handed out
    };
    struct Question { uint16_t number; int shelf; Address to; Micros at; enum Kind { Look, Way, Write } kind; };
    Shelf *find(int number);
    void ask(Shelf &s, const Address &to, Question::Kind kind, Place *p, Micros now);
    int put(Shelf &s, Micros now);
    void go_on(Shelf &s, Micros now);
    void take(const Address &from, const uint8_t *d, int size, Micros now);
    void more(Shelf &s, const uint8_t *list, int size);
    void sign_note(Shelf &s);
    bool may_ask(const Address &a) const;

    Mail &mail_;
    uint8_t me_[20] = {};
    bool on_ = false;
    std::deque<Shelf> shelf_;
    std::deque<Question> asked_;
    std::deque<Address> good_;                   // the newest at the end
    std::deque<News> news_;
    int next_shelf_ = 1, answers_ = 0, sent_ = 0;
    uint16_t next_ = 1;
    Micros began_ = 0, last_answer_ = 0;
};

}  // namespace net
