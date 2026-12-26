// For core_test --achievements FILE COUNT: the same achievements twice, once over the running game and once over the memory of the
// original as it was recorded in the same turns (see ds_memory.h). Both use the real library rcheevos with an own made set.
// Every one has to be earned in the same turn on both sides.
//
// The set: a few written by hand, then COUNT random ones. Each of those picks a byte that the original changed in the recording
// and one of its values: "becomes this value". Some reach it by the pointer to the player's object.
#pragma once
#include <random>
#include <set>
#include "ds_memory.h"
#include "../achievements/achievements.h"
#include "rc_client.h"

struct CheevoTest {
    DsMemoryTest original;
    rc_client_t *client[2] = {};            // 0 = our game, 1 = the original
    struct One {
        std::string what, area;
        int turn[2] = {-1, -1};
        bool broken = false;
    };
    std::map<uint32_t, One> all;
    std::string set;
    int turns = 0;

    static CheevoTest *&self() { static CheevoTest *t; return t; }
    static uint32_t RC_CCONV read_here(uint32_t address, uint8_t *out, uint32_t size, rc_client_t *) { return ds_read_ra(address, out, size); }
    static uint32_t RC_CCONV read_original(uint32_t address, uint8_t *out, uint32_t size, rc_client_t *) {
        if (address >= 0x01000000) address = address - 0x01000000 + DsMemoryTest::MAIN;
        if (address + size > self()->original.want.size()) return 0;
        memcpy(out, &self()->original.want[address], size);
        return size;
    }
    static void RC_CCONV answer(const rc_api_request_t *q, rc_client_server_callback_t callback, void *data, rc_client_t *) {
        const std::string post = q->post_data ? q->post_data : "";
        std::string text = "{\"Success\":true}";
        if (post.find("r=login") != std::string::npos) text = "{\"Success\":true,\"User\":\"Test\",\"Token\":\"none\",\"Score\":0,\"SoftcoreScore\":0,\"Messages\":0}";
        if (post.find("r=achievementsets") != std::string::npos) text = self()->set;
        if (post.find("r=startsession") != std::string::npos) text = "{\"Success\":true,\"HardcoreUnlocks\":[],\"Unlocks\":[],\"ServerNow\":1700000000}";
        if (post.find("&h=1") != std::string::npos) printf("WRONG: hardcore was asked for: %s\n", post.c_str());
        rc_api_server_response_t r = {text.c_str(), text.size(), 200};
        callback(&r, data);
    }
    static void RC_CCONV nothing(int result, const char *error, rc_client_t *, void *) {
        if (result) printf("WRONG: %s\n", error ? error : "?");
    }
    static void RC_CCONV event(const rc_client_event_t *e, rc_client_t *c) {
        if (e->type != RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED) return;
        self()->all[e->achievement->id].turn[c == self()->client[1]] = self()->now;
    }
    int now = 0;

    void add(const std::string &conditions, const std::string &what, const std::string &area) {
        const uint32_t id = 1000 + (uint32_t) all.size();
        all[id] = {what.empty() ? conditions : what + "  " + conditions, area};
        set += (all.size() > 1 ? "," : "") + std::string("{\"ID\":") + std::to_string(id) + ",\"Title\":\"T\",\"Description\":\"D\",\"Flags\":3,\"Points\":1,\"MemAddr\":\"" + conditions +
               "\",\"Author\":\"A\",\"BadgeName\":\"0\",\"Created\":1,\"Modified\":1}";
    }

    bool open(const char *path, int count, unsigned seed) {
        self() = this;
        if (!original.open(path)) return false;
        // First pass: which bytes change, and to what
        struct Change { uint32_t at; uint8_t value; int turn; };
        std::vector<Change> changes[5];
        const char *const areas[5] = {"variables", "overlays", "objects", "fast memory", "system library"};
        std::vector<uint8_t> old;
        uint32_t player = 0;
        while (original.next >= 0) {
            const int turn = original.next;
            if (!original.take(turn)) break;
            const std::vector<uint8_t> &m = original.want;
            const uint32_t heap = original.word(0x0208b720) & 0x3fffff, end = heap + 0x30 + original.word(0x02000000 + heap + 8);
            if (!old.empty())
                for (uint32_t i = 0; i < m.size(); i++) {
                    if (i % 256 == 0 && !memcmp(&m[i], &old[i], 256)) { i += 255; continue; }
                    if (m[i] == old[i]) continue;
                    const int area = i >= 0x92bbc && i < 0x986e0 ? 4 : i >= 0x391e0 && i < 0x986e0 ? 0 : i >= 0x986e0 && i < 0x1901e0 ? 1 : i >= heap && i < end ? 2 : i >= 0x400000 ? 3 : -1;
                    if (area >= 0) changes[area].push_back({i, m[i], turn});
                }
            old = m;
            if (!player) player = original.word(0x0208b35c);
        }
        fclose(original.file);
        original = DsMemoryTest();
        if (!original.open(path)) return false;

        set = "";
        // By hand. Numbers: 0xX 32 bits, 0x 16 bits, 0xH 8 bits, 0xW 24 bits, d = the turn before, I: = a pointer
        add("0xX08b37c=1_d0xX08b37c=0", "first coin", "by hand");
        add("0xX08b37c=5_d0xX08b37c=4", "fifth coin", "by hand");
        add("0xX08b37c=10_d0xX08b37c<10", "ten coins", "by hand");
        add("0xX08b384>=1000", "1000 points", "by hand");
        add("0xX08b384>=5000", "5000 points", "by hand");
        add("0xX08b364>d0xX08b364", "one more life", "by hand");
        add("0xX08b364<d0xX08b364", "a life lost", "by hand");
        add("0x 03bd34=3_N:0x 03bd34!=3.1._0xH000000=0", "never", "by hand");
        add("0xX088bd8=600", "600 turns in the level", "by hand");
        add("0x 03bd34=9_d0x 03bd34=3", "from the level to the map", "by hand");
        add("I:0xW08b35c_0xX000060>1228800", "x more than 300, by the pointer", "by hand");
        add("I:0xW08b35c_0xX000060>8192000", "x more than 2000, by the pointer", "by hand");
        add("I:0xW08b35c_0xX000064>-655360", "high up, by the pointer", "by hand");
        add("I:0xW08b35c_0xH0007ac=1_I:0xW08b35c_d0xH0007ac=0", "Super Mushroom, by the pointer", "by hand");
        add("I:0xW08b35c_0xH0007ac=2_I:0xW08b35c_d0xH0007ac!=2", "fire suit, by the pointer", "by hand");
        add("0x 000800!=0", "program code", "by hand");
        add("0xH08b500=1_0xH085ae4=77", "a variable without a name", "by hand");
        add("C:0xX08b37c>d0xX08b37c_M:0=1.12.", "twelve times a coin, counted", "by hand");
        add("0xX1b6a3c>1228800", "x more than 300, fixed place", "by hand");
        std::mt19937 random(seed);
        for (int i = 0; i < count; i++) {
            const int area = i % 10 < 4 ? 2 : i % 10 < 6 ? 0 : i % 10 < 8 ? 1 : i % 10 - 5;
            if (changes[area].empty()) continue;
            const Change &c = changes[area][random() % changes[area].size()];
            char text[200];
            snprintf(text, sizeof text, "0xH%07x=%u_d0xH%07x!=%u", c.at < 0x400000 ? c.at : c.at - 0x400000 + 0x1000000, c.value, c.at < 0x400000 ? c.at : c.at - 0x400000 + 0x1000000, c.value);
            add(text, "", areas[area]);
        }
        set = "{\"Success\":true,\"GameId\":1,\"Title\":\"Test\",\"ConsoleId\":18,\"ImageIconUrl\":\"\",\"RichPresenceGameId\":1,\"RichPresencePatch\":\"\",\"Sets\":[{\"AchievementSetId\":1,\"GameId\":1,\"Title\":null,"
              "\"Type\":\"core\",\"ImageIconUrl\":\"\",\"Achievements\":[" + set + "],\"Leaderboards\":[]}]}";
        for (int i = 0; i < 2; i++) {
            client[i] = rc_client_create(i ? read_original : read_here, answer);
            rc_client_set_hardcore_enabled(client[i], 0);
            rc_client_set_event_handler(client[i], event);
            rc_client_begin_login_with_token(client[i], "Test", "none", nothing, nullptr);
        }
        return true;
    }

    void turn(int turn) {
        const int next = original.next;
        if (next != turn && !(next >= 0 && next < turn)) return;
        if (!original.take(turn)) return;
        now = turn;
        ds_begin(hw_frame);
        if (!turns++) {
            for (rc_client_t *c : client) rc_client_begin_load_game(c, "0123456789abcdef0123456789abcdef", nothing, nullptr);
            for (auto &a : all) a.second.broken = rc_client_get_achievement_info(client[0], a.first)->state == RC_CLIENT_ACHIEVEMENT_STATE_DISABLED;
        }
        for (rc_client_t *c : client) rc_client_do_frame(c);
        ds_end();
    }

    void report(const char *out) {
        struct Sum { int all, broken, neither, same, near_, other, only[2]; };
        std::map<std::string, Sum> sums;
        FILE *f = out ? fopen(out, "w") : nullptr;
        for (auto &a : all) {
            const One &o = a.second;
            Sum &s = sums[o.area];
            const rc_client_achievement_t *info = rc_client_get_achievement_info(client[0], a.first);
            const bool broken = info && info->state == RC_CLIENT_ACHIEVEMENT_STATE_DISABLED;
            s.all++;
            const char *is = "same";
            if (broken) s.broken++, is = "cannot be translated";
            else if (o.turn[0] < 0 && o.turn[1] < 0) s.neither++, is = "never on both";
            else if (o.turn[0] == o.turn[1]) s.same++;
            else if (o.turn[0] < 0) s.only[1]++, is = "ONLY ORIGINAL";
            else if (o.turn[1] < 0) s.only[0]++, is = "ONLY HERE";
            else if (abs(o.turn[0] - o.turn[1]) <= 1) s.near_++, is = "ONE TURN OFF";
            else s.other++, is = "OTHER TURN";
            char name[600] = "";
            unsigned at = 0;
            if (o.area != "by hand" && sscanf(o.what.c_str(), "0xH%x", &at) == 1) ds_name_of(at < 0x1000000 ? at + 0x02000000 : at - 0x1000000 + 0x027e0000, name, sizeof name);
            if (f) fprintf(f, "%s | %s | here %d, original %d | %s | %s\n", is, o.area.c_str(), o.turn[0], o.turn[1], o.what.c_str(), name);
            if (o.area == "by hand") printf("  %-34s here %d, original %d   %s\n", is, o.turn[0], o.turn[1], o.what.c_str());
        }
        printf("achievements over %d turns:\n", turns);
        for (auto &s : sums)
            printf("  %-12s %5d: earned in the same turn %d, on neither side %d, cannot be translated %d | one turn off %d, another turn %d, only here %d, only in the original %d\n", s.first.c_str(), s.second.all, s.second.same,
                   s.second.neither, s.second.broken, s.second.near_, s.second.other, s.second.only[0], s.second.only[1]);
        if (f) fclose(f);
    }
};
