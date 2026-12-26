// For core_test --ds-memory: compares what core/achievements/ds_map.cpp reads with the main memory of the original at the same turns.
// The file comes from the reference program (README-ORACLE.md): turn, number of pages, then page number and 256 bytes each.
// The first record has all 0x4040 pages (4 MB main memory, 16 KB fast memory), later ones those that changed.
#pragma once
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>
#include "../achievements/ds_map.h"
#include "platform.h"

struct DsMemoryTest {
    enum { PAGES = 0x4040, MAIN = 0x400000 };
    FILE *file = nullptr, *list = nullptr;
    std::vector<uint8_t> want = std::vector<uint8_t>(PAGES * 256), before;
    std::vector<bool> moved = std::vector<bool>(PAGES * 256);     // bytes of the original that were not the same all the time
    std::vector<uint32_t> loads = std::vector<uint32_t>(PAGES);
    int next = -1, turns = 0, every = 1;
    struct Area {
        const char *name;
        uint32_t first, end;
        uint64_t bytes, known, same, live, liveKnown, liveSame, pointers, pointersSame, notPointers, moving, movingKnown, movingSame;
    } areas[8] = {{"variables that are always loaded", 0x020391e0, 0x02043380}, {"variables that are always loaded, 2", 0x02080304, 0x020986e0}, {"overlays", 0x020986e0, 0x021901e0}, {"objects (their heap)", 1, 1}, {"files (the other heap)", 0x021901e0, 0x023e0000},
                  {"other processor", 0x023e0000, 0x023ff000}, {"shared memory", 0x023ff000, 0x02400000}, {"fast memory", 0x027e0000, 0x027e4000}};
    std::map<std::string, int> wrong, unknown;                  // names: how many words, all turns together
    std::map<std::string, std::string> example;
    std::vector<uint8_t> used;                                    // for each word: the original's own lists of blocks say it is given out
    uint32_t word(uint32_t at) const { return at >= 0x02000000 && at < 0x02400000 ? *(const uint32_t *) &want[at - 0x02000000] : 0; }
    void mark(uint32_t heap, uint8_t as) {                        // the blocks of a heap object of the game
        const uint32_t handle = word(heap + 0x14);
        for (uint32_t b = word(handle + 0x2c), n = 0; b && n < 4000; b = word(b + 12), n++)
            for (uint32_t at = b + 16; at < b + 16 + word(b + 4) && at < 0x02400000; at += 4) used[(at - 0x02000000) / 4] = as;
    }

    bool open(const char *path) { return (file = fopen(path, "rb")) != nullptr && head(); }
    uint32_t pages = 0;
    bool head() {
        uint32_t h[2];
        if (fread(h, 4, 2, file) != 2) return next = -1, false;
        next = (int) h[0], pages = h[1];
        return true;
    }
    bool take(int turn) {
        while (next >= 0 && next <= turn) {
            const int now = next;
            for (uint32_t i = 0; i < pages; i++) {
                uint32_t p;
                if (fread(&p, 4, 1, file) != 1 || p >= PAGES || fread(&want[p * 256], 1, 256, file) != 256) return next = -1, false;
            }
            head();
            if (now == turn) return true;
        }
        return false;
    }
    void compare(int turn, bool verbose) {
        if (!take(turn) || (every > 1 && turn % every)) return;
        turns++;
        ds_begin(hw_frame);
        if (!before.empty())
            for (size_t i = 0; i < want.size(); i++)
                if (want[i] != before[i]) {
                    const bool overlay = i >= 0x986e0 && i < 0x1901e0;   // loading something new there is no change of a variable
                    const uint32_t load = overlay ? ds_loaded_at(0x02000000 + (uint32_t) i) : 0;
                    if (load == loads[i / 256] || !overlay) moved[i] = true;
                }
        for (uint32_t i = 0x986; i < 0x1902; i++) loads[i] = ds_loaded_at(0x02000000 + i * 256 + 0xe0);
        before = want;
        used.assign(0x100000, 0);
        mark(word(0x0208b730), 1);                                // gMainHeap
        areas[3].first = word(0x0208b720), areas[3].end = areas[3].first + 0x30 + word(areas[3].first + 8);
        mark(areas[3].first, 2);                                  // gProcessHeap
        for (Area &a : areas) {
            Area now = a;
            now.moving = now.movingKnown = now.movingSame = now.pointers = now.pointersSame = now.notPointers = now.bytes = now.known = now.same = now.live = now.liveKnown = now.liveSame = 0;
            for (uint32_t at = a.first; at < a.end; at += 4) {
                if (ds_is_code(at)) continue;
                if (&a == &areas[3] && used[(at - 0x02000000) / 4] != 2) continue;
                if (&a == &areas[4] && (used[(at - 0x02000000) / 4] != 1 || at - areas[3].first < areas[3].end - areas[3].first)) continue;
                const uint32_t place = at >= 0x027e0000 ? at - 0x027e0000 + MAIN : at - 0x02000000;
                uint8_t got[4];
                uint32_t room = 0, raw = 0;
                const uint8_t *p = ds_find(at, &room);
                if (p && room >= 4) memcpy(&raw, p, 4);
                const uint32_t n = ds_read(at, got, 4), wanted = *(const uint32_t *) &want[place];
                bool bad = false, change = false;
                for (uint32_t i = 0; i < 4; i++) {
                    const bool same = i < n && got[i] == want[place + i], live = want[place + i] != 0 || moved[place + i];
                    now.bytes++, now.known += i < n, now.same += same;
                    if (live) now.live++, now.liveKnown += i < n, now.liveSame += same;
                    if (i < n && !same) bad = true;
                    if (moved[place + i]) now.moving++, now.movingKnown += i < n, now.movingSame += same, change = true;
                }
                if (n == 4 && raw != *(const uint32_t *) got) now.pointers++, now.pointersSame += !bad, now.notPointers += raw == wanted;
                if (n < 4 || bad) {
                    char name[600];
                    if (&a == &areas[3]) object_name(at, name, sizeof name);
                    else if (&a == &areas[4]) snprintf(name, sizeof name, "file %08x", at & ~0xfff);
                    else ds_name_of(at, name, sizeof name);
                    auto &all = bad ? wrong : unknown;
                    if (bad && !all.count(name)) {
                        char text[80];
                        snprintf(text, sizeof text, "turn %d %08x: %08x, original %08x", turn, at, *(uint32_t *) got, wanted);
                        example[name] = text;
                    }
                    if (change) strcat(name, " MOVES");
                    if (bad || wanted) all[name]++;
                }
            }
            if (verbose) printf("turn %d scene %d %s: %llu of %llu bytes, live %llu of %llu\n", turn, state_scene(), a.name, now.same, now.bytes, now.liveSame, now.live);
            a.bytes += now.bytes, a.known += now.known, a.same += now.same, a.live += now.live, a.liveKnown += now.liveKnown, a.liveSame += now.liveSame;
            a.moving += now.moving, a.movingKnown += now.movingKnown, a.movingSame += now.movingSame;
            a.pointers += now.pointers, a.pointersSame += now.pointersSame, a.notPointers += now.notPointers;
        }
        ds_end();
    }
    // Block of the original and the class of what is in it
    void object_name(uint32_t at, char *out, int size) {
        uint32_t b = word(word(areas[3].first + 0x14) + 0x2c);
        for (int n = 0; b && n < 4000 && !(at >= b + 16 && at < b + 16 + word(b + 4)); n++) b = word(b + 12);
        char name[300];
        ds_name_of(word(b + 16) - 8, name, sizeof name);
        const bool cls = !strncmp(name, "_ZTV", 4);
        snprintf(out, size, "object %.60s +%x", cls ? name : "?", at - b - 16);
    }
    void report(const char *out) {
        printf("DS memory: %d turns compared\n", turns);
        for (const Area &a : areas)
            printf("  %-36s %6.2f %% translated, %6.2f %% the same; bytes in use: %6.2f %% translated, %6.2f %% the same\n", a.name, a.known * 100.0 / a.bytes, a.same * 100.0 / a.bytes,
                   a.live ? a.liveKnown * 100.0 / a.live : 0, a.live ? a.liveSame * 100.0 / a.live : 0);
        printf("only bytes that the original changed since the first turn of the recording:\n");
        for (const Area &a : areas)
            if (a.moving) printf("  %-36s %9llu, %6.2f %% translated, %6.2f %% the same\n", a.name, a.moving, a.movingKnown * 100.0 / a.moving, a.movingSame * 100.0 / a.moving);
        for (const Area &a : areas)
            if (a.pointers) printf("  %-36s numbers taken for pointers: %llu, right %llu, wrong because they were none %llu\n", a.name, a.pointers, a.pointersSame, a.notPointers);
        FILE *f = out ? fopen(out, "w") : nullptr;
        if (!f) return;
        for (int pass = 0; pass < 2; pass++) {
            std::vector<std::pair<int, std::string>> order;
            for (auto &w : pass ? unknown : wrong) order.push_back({w.second, w.first});
            std::sort(order.rbegin(), order.rend());
            for (auto &o : order) fprintf(f, "%s %d %s   %s\n", pass ? "unknown" : "differs", o.first, o.second.c_str(), pass ? "" : example[o.second].c_str());
        }
        fclose(f);
    }
};
