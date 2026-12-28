// The connection to rcheevos (achievements.cpp) with the scheduler of the real program: steps are run ahead, with wrong buttons
// now and then, taken back and run again. Every achievement has to be earned in the same step as in a game that runs plainly,
// and the memory that conditions see has to be the same in every real step.
//
//   ra_ahead_test ROM KEYS STEPS [SHOW]     KEYS: lines "from to BUTTONS" in turns, as for core_test
//
// The server is made up and in this file: nothing goes to a network.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>
#include "../../platform/ahead.h"
#include "../../platform/ds_heap.h"
#include "../../platform/platform.h"
#include "../../platform/state.h"
#include "../achievements.h"
#include "../ds_map.h"
#include "../european.h"

static const int64_t RATE = 10000000;
static int failed;
static void check(bool yes, const char *what) {
    printf("%s  %s\n", yes ? "ok   " : "WRONG", what);
    failed += !yes;
}

static const struct { const char *title, *conditions; } SET[] = {
    {"scene 9", "0x 03bd34=9"}, {"scene 13", "0x 03bd34=13"}, {"scene 3", "0x 03bd34=3"}, {"first coin", "0xX08b37c=1_d0xX08b37c=0"}, {"ten coins", "0xX08b37c=10_d0xX08b37c<10"},
    {"5000 points", "0xX08b384>=5000"}, {"a life lost", "0xX08b364<d0xX08b364"}, {"600 turns", "0xX088bd8=600"}, {"x over 300, by the pointer", "I:0xW08b35c_0xX000060>1228800"},
    {"x over 2000, by the pointer", "I:0xW08b35c_0xX000060>8192000"}, {"x over 300, fixed place", "0xX1b6a3c>1228800"}, {"twelve coins, counted", "C:0xX08b37c>d0xX08b37c_M:0=1.12."},
    {"jumps", "I:0xW08b35c_0xX0000d4>0.5._R:0x 03bd34!=3"}, {"cannot work here", "0xH085ae4=1"},
    // The same with the addresses of the European version, as the site sends them. They are translated first, see european.h
    {"EU first coin", "0xX09dc18=1_d0xX09dc18=0"}, {"EU ten coins", "0xX09dc18=10_d0xX09dc18<10"}, {"EU 5000 points", "0xX09dc20>=5000"}, {"EU a life lost", "0xX09dc00<d0xX09dc00"},
    {"EU x over 300, by the pointer", "I:0xW09dbf8_0xX00005c>1228800"}, {"EU x over 2000, by the pointer", "I:0xW09dbf8_0xX00005c>8192000"},
    {"EU the level runs", "I:0xW139474_0xX001534=1_I:0xX139474&33554431_d0xX001534=0"}, {"EU the level is finished", "I:0xW139474_0xX001534=3_I:0xW139474_d0xX001534=1"},
    {"EU ten seconds are gone", "0xX0dc968<1597440_0xX0dc968>0_0xH098054=0"}, {"EU health of Bowser", "0xH1bf16d=1"},
};
static const int FIRST_EU = 15, PAIRS[][2] = {{4, 15}, {5, 16}, {6, 17}, {7, 18}, {9, 19}, {10, 20}};
static std::string conditions_of(int id) {
    std::string t = SET[id - 1].conditions;
    if (id >= FIRST_EU) european_condition(t, nullptr);
    return t;
}

struct Server {
    std::map<int, uint32_t> earned;      // achievement, step
    int logins, hardcore, broken, list;
    std::string game;
};
static Server server;
static uint32_t now_step;

static std::string value(const std::string &text, const char *key) {
    const size_t at = text.find(std::string("\"") + key + "\":");
    if (at == std::string::npos) return "";
    size_t from = at + strlen(key) + 3;
    if (text[from] == '"') return text.substr(from + 1, text.find('"', from + 1) - from - 1);
    return text.substr(from, text.find_first_of(",}", from) - from);
}

static void serve(void) {
    while (const char *m = ra_message()) {
        if (getenv("RA_TALK")) printf("%.300s\n", m);
        const std::string text = m, what = value(text, "do"), post = value(text, "post");
        if (what == "unlocked") server.earned[atoi(value(text, "id").c_str())] = now_step;
        if (what == "game") server.game = value(text, "title"), server.broken = atoi(value(text, "broken").c_str());
        if (what == "list") server.list = (int) std::count(text.begin(), text.end(), '[') - 1;
        if (what != "request") continue;
        std::string answer = "{\"Success\":true}";
        if (post.find("&h=1") != std::string::npos) server.hardcore++;
        if (post.find("r=login2") == 0) server.logins++, answer = "{\"Success\":true,\"User\":\"Test\",\"Token\":\"token\",\"Score\":0,\"SoftcoreScore\":7}";
        if (post.find("r=achievementsets") == 0) {
            answer = "{\"Success\":true,\"GameId\":1,\"Title\":\"Made up\",\"ConsoleId\":18,\"ImageIconUrl\":\"\",\"RichPresenceGameId\":1,\"RichPresencePatch\":\"Display:\\nTest\",\"Sets\":[{\"AchievementSetId\":1,\"GameId\":1,"
                     "\"Title\":null,\"Type\":\"core\",\"ImageIconUrl\":\"\",\"Achievements\":[";
            int id = 0;
            for (auto &a : SET)
                id++, answer += std::string(id > 1 ? "," : "") + "{\"ID\":" + std::to_string(id) + ",\"Title\":\"" + a.title + "\",\"Description\":\"D\",\"Flags\":3,\"Points\":1,\"MemAddr\":\"" + conditions_of(id) +
                          "\",\"Author\":\"A\",\"BadgeName\":\"0\",\"Created\":1,\"Modified\":1}";
            answer += "],\"Leaderboards\":[]}]}";
        }
        if (post.find("r=startsession") == 0) answer = "{\"Success\":true,\"HardcoreUnlocks\":[],\"Unlocks\":[],\"ServerNow\":1700000000}";
        ra_command(RA_ANSWER, atoi(value(text, "id").c_str()), 200, (uint8_t *) &answer[0], (uint32_t) answer.size());
    }
}

// What conditions can see: all variables, the objects and the fast memory
static std::map<uint32_t, uint32_t> *pieces;          // to find what differs: number of every 64 bytes
static uint32_t seen_memory(uint32_t step) {
    static uint8_t bytes[0x60000];
    if (ds_begin(step) != 0) return 0;
    uint32_t h = 0;
    for (const auto &r : {std::pair<uint32_t, uint32_t>{0x391e0, 0xa1a0}, {0x80304, 0x183dc}, {0xc4ec0, 0x7420}, {0x123c00, 0x7560}, {0x1903fc, 0x380a0}, {0x3ff000, 0x1000}, {0x1000000, 0x840}}) {
        for (uint32_t at = 0; at < r.second; at += 4) {
            uint8_t four[4] = {};
            ds_read_ra(r.first + at, four, 4);
            memcpy(bytes + at, four, 4);
        }
        for (uint32_t i = 0; i < r.second; i += 4) {
            h = (h ^ *(uint32_t *) (bytes + i)) * 0x9e3779b1, h ^= h >> 15;
            uint32_t &p = (*pieces)[r.first + (i & ~63u)];
            p = p * 31 + *(uint32_t *) (bytes + i);
        }
    }
    ds_end();
    return h;
}

static std::vector<uint32_t> hashes;
static std::map<uint32_t, std::map<uint32_t, uint32_t>> plain_pieces;
static std::map<std::string, int> differs;
static bool plainly = true;
static int64_t spent;
static void real_step(uint32_t step) {
    now_step = step;
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    ra_step(step);
    QueryPerformanceCounter(&t1);
    spent += t1.QuadPart - t0.QuadPart;
    serve();
    if (step % 8) return;
    std::map<uint32_t, uint32_t> now;
    pieces = &now;
    hashes.push_back(seen_memory(step));
    if (plainly) plain_pieces[step] = now;
    else
        for (auto &p : now)
            if (plain_pieces.count(step) && plain_pieces[step][p.first] != p.second) {
                char name[300];
                ds_begin(step);
                ds_name_of(p.first < 0x1000000 ? p.first + 0x02000000 : p.first - 0x1000000 + 0x027e0000, name, sizeof name);
                ds_end();
                differs[name]++;
            }
}

static uint32_t luck = 4711;
static uint32_t any(uint32_t n) { return luck = luck * 1664525 + 1013904223, (luck >> 8) % n; }

static std::vector<uint8_t> read_file(const char *path) {
    std::vector<uint8_t> d;
    if (FILE *f = fopen(path, "rb")) {
        fseek(f, 0, SEEK_END);
        d.resize((size_t) ftell(f));
        fseek(f, 0, SEEK_SET);
        d.resize(fread(d.data(), 1, d.size(), f));
        fclose(f);
    }
    return d;
}

static void start(const std::vector<uint8_t> &rom) {
    server = {};
    hashes.clear();
    hw_boot(rom.data(), (uint32_t) rom.size());
    char none[1] = "", login[] = "Test\ntoken";
    ra_command(RA_ON, 0, 0, (uint8_t *) none, 0);
    ra_game_starts(1);
    ra_command(RA_LOGIN_TOKEN, 0, 0, (uint8_t *) login, (uint32_t) strlen(login));
    serve();
}

int main(int argc, char **argv) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    host_install_crash_reports();
    if (argc < 4) return 1;
    const std::vector<uint8_t> rom = read_file(argv[1]);
    const uint32_t steps = (uint32_t) atoi(argv[3]);
    const int show = argc > 4 ? atoi(argv[4]) : 2;
    struct Keys { int from, to; uint32_t pad; };
    std::vector<Keys> keys;
    if (FILE *f = fopen(argv[2], "r")) {
        char line[256], names[128];
        static const struct { const char *name; uint32_t bit; } K[] = {{"A", PADB_A}, {"B", PADB_B}, {"SELECT", PADB_SELECT}, {"START", PADB_START}, {"RIGHT", PADB_RIGHT}, {"LEFT", PADB_LEFT}, {"UP", PADB_UP}, {"DOWN", PADB_DOWN}, {"X", PADB_X}, {"Y", PADB_Y}};
        while (fgets(line, sizeof line, f)) {
            Keys k = {};
            if (line[0] == '#' || sscanf(line, "%d %d %127s", &k.from, &k.to, names) != 3) continue;
            for (char *n = strtok(names, "+"); n; n = strtok(nullptr, "+"))
                for (auto &b : K) if (!strcmp(b.name, n)) k.pad |= b.bit;
            keys.push_back(k);
        }
        fclose(f);
    }
    hw_no_draw = 1, hw_fixed_clock = 1, snd_muted = 1;
    char hash[33] = "";
    check(ra_hash(rom.data(), (uint32_t) rom.size(), hash) == 0 && strlen(hash) == 32, "the number of the file can be calculated");
    if (getenv("RA_SHOW_HASH")) printf("%s\n", hash);

    // The first start of a process leaves other addresses in the request block of the DS library than every later one, with or
    // without the scheduler. So a short first start comes before both games.
    start(rom);
    while (hw_frame < 400) hw_step(0, -1, -1);
    hw_shutdown();

    // Plainly, step by step
    start(rom);
    const int before = ra_steps();
    std::vector<uint32_t> pads = {0};
    while (hw_frame < steps) {
        const int turn = state_turn();
        uint32_t pad = 0;
        for (auto &k : keys) if (turn >= k.from && turn <= k.to) pad |= k.pad;
        pads.push_back(pad);
        hw_step(pad, -1, -1);
        real_step(hw_frame);
    }
    const Server plain = server;
    LARGE_INTEGER rate;
    QueryPerformanceFrequency(&rate);
    printf("       %.1f microseconds for each step\n", (double) spent * 1e6 / (double) rate.QuadPart / steps);
    const std::vector<uint32_t> plain_hashes = hashes;
    check(ra_steps() - before == (int) steps, "every step was looked at once");
    for (auto &e : plain.earned) printf("       step %5u  %s\n", e.second, SET[e.first - 1].title);
    check(plain.earned.size() >= 9, "at least nine of the made up ones are earned");
    check(plain.game == "Made up" && plain.logins == 1, "signed in, and the game has its list");
    check(plain.broken == 2 && !plain.earned.count(14) && !plain.earned.count(24), "those that need a variable without a name are marked as not possible");
    for (auto &p : PAIRS) {
        const auto a = plain.earned.find(p[0]), b = plain.earned.find(p[1]);
        const bool both = (a == plain.earned.end()) == (b == plain.earned.end()) && (a == plain.earned.end() || a->second == b->second);
        check(both, (std::string("the European condition says the same: ") + SET[p[0] - 1].title).c_str());
    }
    check(plain.hardcore == 0, "hardcore was never asked for");
    ra_command(RA_LIST, 0, 0, nullptr, 0);
    serve();
    check(server.list == (int) (sizeof SET / sizeof *SET), "the list for the menu has all of them");

    plainly = false;
    // With the scheduler: the buttons of each step are known a moment after it ran as a preview
    hw_shutdown();
    start(rom);
    const int counted = ra_steps();
    AheadConfig a = {};
    a.rate = RATE, a.steps_per_second = 60, a.show = show, a.local = 1, a.final = real_step;
    int64_t t = 0;
    if (ahead_start(&a, t) != 0) return printf("the scheduler does not start\n"), 1;
    uint32_t held = 0;
    for (uint32_t k = 1; k <= steps; k++) {
        const int64_t due = ahead_step_time(k);
        // Wrong buttons for a moment, then the right ones, both before the step is due
        const uint32_t wrong = any(5) == 0 ? (uint32_t) PADB_LEFT | PADB_A : pads[k];
        if (wrong != held) ahead_input(k + 1, 0, wrong, 0);
        ahead_input(k, 0, pads[k], 0);
        held = pads[k];
        for (int part = 1; part <= 3; part++)
            while (ahead_work(due - RATE / 60 + RATE / 60 * part / 4)) {}
        ahead_input(k, 0, pads[k], 0);
        while (ahead_work(due)) {}
        if (core_left()) break;
    }
    while (ahead_final_step() < steps && ahead_work(ahead_step_time(steps))) {}
    AheadStats s;
    ahead_get_stats(&s);
    printf("       %u real steps, %u runs, %u corrections\n", ahead_final_step(), s.runs, s.corrections);
    const uint32_t real = ahead_final_step();
    ahead_stop();
    check(real == steps && ra_steps() - counted == (int) steps, "every real step was looked at once, previews never");
    check(s.corrections > 100, "steps were taken back");
    size_t other = 0;
    for (size_t i = 0; i < plain_hashes.size() && i < hashes.size(); i++) other += plain_hashes[i] != hashes[i];
    printf("       memory of %zu steps compared, %zu differ\n", std::min(hashes.size(), plain_hashes.size()), other);
    for (auto &d : differs) printf("       %d times: %s\n", d.second, d.first.c_str());
    check(other == 0 && hashes.size() == plain_hashes.size(), "conditions see the same memory");
    bool same = server.earned.size() == plain.earned.size();
    for (auto &e : plain.earned) same = same && server.earned.count(e.first) && server.earned[e.first] == e.second;
    check(same, "everything is earned in the same step as in the plain game");
    if (!same) for (auto &e : server.earned) printf("       step %5u  %s\n", e.second, SET[e.first - 1].title);

    // Not where it is not allowed
    state_close();
    hw_shutdown();
    start(rom);
    ra_game_starts(0);
    for (uint32_t k = 1; k < 1500; k++) hw_step(pads[k], -1, -1), real_step(hw_frame);
    check(server.earned.empty(), "nothing is earned in a game with several players, online or in Deluxe");
    ra_close();
    hw_shutdown();
    printf(failed ? "%d FAILED\n" : "all right\n", failed);
    fflush(stdout);
    ExitProcess(failed ? 1 : 0);
}
