// See ds_map.h.
#include "ds_map.h"
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <vector>
#include "../platform/ds_heap.h"
#include "../platform/platform.h"
#include "../platform/state.h"

extern "C" {
extern uint8_t hw_main_arena[];
extern uint32_t hw_overlay_loaded[];                    // sys_overlay.cpp
// ds_table.S, written by build.py out of ds_symbols.txt
struct DsEntry {
    uint32_t address;                                   // bits 28 to 31: DsKind
    const uint8_t *here;
};
struct DsModule {
    uint32_t first, data, end;                          // data: behind the program code
    int32_t overlay;                                    // -1 = always loaded
    uint32_t entry, count;                              // its entries, in the order of their addresses
};
extern const DsModule ds_modules[];
extern const uint32_t ds_module_count;
extern const DsEntry ds_entries[];
extern const uint32_t ds_entry_count;
extern const char ds_names[];                           // one after the other, each ends with 0
// The same out of ds_layouts.txt: classes that are longer here, and which piece lies where
struct DsLayout {
    const uint8_t *vtable;
    uint32_t size, here_size, piece, count;
};
struct DsPiece {
    uint32_t at, here, length;
};
struct DsShaped {
    uint32_t entry, layout;                             // variables of these classes
};
extern const DsLayout ds_layouts[];
extern const uint32_t ds_layout_count;
extern const DsPiece ds_pieces[];
extern const DsShaped ds_shaped[];
extern const uint32_t ds_shaped_count;
int ds_heap_wanted;
}

// Everything that belongs to the game is read like this, so that it can be the game of an older step (ds_begin)
template <typename T> static T seen(const T &variable) { return *(const T *) state_at(&variable); }
static uint32_t word_at(uint32_t here) { return *(const uint32_t *) state_at((const void *) (uintptr_t) here); }

enum DsKind { VARIABLE = 0, FUNCTION = 1, SHORT_FUNCTION = 2, UNKNOWN = 3 };
enum : uint32_t { ADDRESS = 0x0fffffff, ARENA = 0x021901e0, ARENA_END = 0x023e0000, HEAP_MORE = 0x20000, SHARED = 0x027ff000 };
static DsKind kind_of(const DsEntry &e) { return (DsKind) (e.address >> 28); }

struct Known {
    uint32_t here, entry, size;                         // size: bytes both sides have
};
static std::vector<Known> by_place;                     // in the order of their places in this process
static std::vector<uint32_t> sizes;                     // of each entry
static std::vector<std::pair<uint32_t, const DsLayout *>> classes;  // by the number an object begins with
static const DsLayout *layout_of_object(uint32_t vtable) {
    auto c = std::lower_bound(classes.begin(), classes.end(), std::make_pair(vtable, (const DsLayout *) nullptr));
    return c != classes.end() && c->first == vtable ? c->second : nullptr;
}
static const DsLayout *layout_of_entry(uint32_t entry) {
    for (uint32_t i = 0; i < ds_shaped_count; i++)
        if (ds_shaped[i].entry == entry) return &ds_layouts[ds_shaped[i].layout];
    return nullptr;
}
// From the DS place in such an object to the one here, and back. room: how far it goes on like this
static bool piece_at(const DsLayout *l, uint32_t at, uint32_t *here, uint32_t *room) {
    for (uint32_t i = 0; i < l->count; i++) {
        const DsPiece &p = ds_pieces[l->piece + i];
        if (at >= p.at && at < p.at + p.length) return *here = p.here + (at - p.at), *room = p.at + p.length - at, true;
    }
    return false;
}
static bool piece_back(const DsLayout *l, uint32_t here, uint32_t *at) {
    for (uint32_t i = 0; i < l->count; i++) {
        const DsPiece &p = ds_pieces[l->piece + i];
        if (here >= p.here && here < p.here + p.length) return *at = p.at + (here - p.here), true;
    }
    return here == l->here_size ? *at = l->size, true : false;
}

static void prepare(void) {
    if (!by_place.empty()) return;
    sizes.assign(ds_entry_count, 0);
    std::vector<uint32_t> ends;                         // places where something else begins for sure
    for (int i = 0; i < hw_group_count; i++) {
        const OverlayGroup &g = hw_groups[i];
        for (const unsigned char *p : {g.data_begin, g.data_end, g.bss_begin, g.bss_end}) ends.push_back((uint32_t) (uintptr_t) p);
    }
    for (uint32_t i = 0; i < ds_entry_count; i++)
        if (ds_entries[i].here) by_place.push_back({(uint32_t) (uintptr_t) ds_entries[i].here, i, 0});
    std::sort(by_place.begin(), by_place.end(), [](const Known &a, const Known &b) { return a.here < b.here; });
    std::sort(ends.begin(), ends.end());
    for (uint32_t m = 0; m < ds_module_count; m++)
        for (uint32_t i = 0; i < ds_modules[m].count; i++) {
            const uint32_t at = ds_modules[m].entry + i;
            const uint32_t next = i + 1 < ds_modules[m].count ? ds_entries[at + 1].address & ADDRESS : ds_modules[m].end;
            sizes[at] = next - (ds_entries[at].address & ADDRESS);
        }
    for (size_t i = 0; i < by_place.size(); i++) {
        Known &k = by_place[i];
        uint32_t room = i + 1 < by_place.size() ? by_place[i + 1].here - k.here : 4;
        auto end = std::upper_bound(ends.begin(), ends.end(), k.here);
        if (end != ends.end()) room = std::min(room, *end - k.here);
        k.size = sizes[k.entry] = std::min(sizes[k.entry], room);
    }
    for (uint32_t i = 0; i < ds_shaped_count; i++) {
        const DsLayout &l = ds_layouts[ds_shaped[i].layout];
        sizes[ds_shaped[i].entry] = l.size;
        for (Known &k : by_place)
            if (k.entry == ds_shaped[i].entry) k.size = l.here_size;
    }
    for (uint32_t i = 0; i < ds_layout_count; i++)
        if (ds_layouts[i].vtable) classes.push_back({(uint32_t) (uintptr_t) ds_layouts[i].vtable + 8, &ds_layouts[i]});
    std::sort(classes.begin(), classes.end());
}

extern "C" uint32_t ds_size_of(uint32_t vtable) {
    prepare();
    const DsLayout *l = layout_of_object(vtable);
    return l ? l->size : 0;
}

// ---------------------------------------------------------------- the heap of the objects
struct DsBlock {
    uint32_t address, size;                             // on the DS
    const uint8_t *here;
    uint32_t here_size;
};
struct HeapBlock {
    DsBlock block;
    const DsLayout *layout;                             // NULL = the same as on the DS
};
static std::vector<HeapBlock> blocks;                   // in the order of their DS addresses
static std::vector<std::pair<uint32_t, uint32_t>> blocks_here;  // place here, number in blocks
static bool blocks_known, heap_runs;
static uint32_t heap_first, heap_size;                  // on the DS
static void take_blocks(void) {
    if (blocks_known) return;
    blocks_known = true;
    blocks.clear(), blocks_here.clear();
    heap_runs = seen(ds_heap_running) != 0;
    if (!heap_runs) return;
    heap_first = seen(ds_heap_first), heap_size = seen(ds_heap_size);
    // The list of the used blocks: head at 0x2c, next at 12, size at 4, and the real object's place as the first word in it
    const uint32_t start = seen(ds_heap_start);
    for (uint32_t b = word_at(start + 0x2c); b && blocks.size() < 4000; b = word_at(b + 12)) {
        const uint32_t object = word_at(b + 16);
        const DsBlock d = {heap_first + (b + 16 - start), word_at(b + 4), (const uint8_t *) (uintptr_t) object, word_at(object - 12)};
        const DsLayout *l = d.size >= 4 ? layout_of_object(word_at(object)) : nullptr;
        if (l && (l->size > d.size || l->here_size > d.here_size)) l = nullptr;
        blocks.push_back({d, l});
    }
    std::sort(blocks.begin(), blocks.end(), [](const HeapBlock &a, const HeapBlock &b) { return a.block.address < b.block.address; });
    for (size_t i = 0; i < blocks.size(); i++) blocks_here.push_back({(uint32_t) (uintptr_t) blocks[i].block.here, (uint32_t) i});
    std::sort(blocks_here.begin(), blocks_here.end());
}

int ds_heap_followed(void) { return take_blocks(), heap_runs; }

int ds_begin(uint32_t step) {
    blocks_known = false;
    return state_look(step);
}
void ds_end(void) {
    blocks_known = false;
    state_look_end();
}

static bool in_heap(uint32_t address) { return take_blocks(), heap_runs && address - heap_first < heap_size; }
static uint32_t heap_here(void) { return (uint32_t) (uintptr_t) hw_main_arena + (heap_first - ARENA); }

static const uint8_t *find_in_heap(uint32_t address, uint32_t *room) {
    auto b = std::upper_bound(blocks.begin(), blocks.end(), address, [](uint32_t a, const HeapBlock &x) { return a < x.block.address; });
    if (b == blocks.begin()) return nullptr;
    --b;
    const uint32_t at = address - b->block.address;
    if (at >= b->block.size) return nullptr;
    uint32_t here = at;
    *room = b->block.size - at;
    if (b->layout && !piece_at(b->layout, at, &here, room)) return nullptr;
    if (here >= b->block.here_size) return nullptr;
    *room = std::min(*room, b->block.here_size - here);
    return b->block.here + here;
}
static uint32_t address_in_heap(uint32_t here) {
    auto b = std::upper_bound(blocks_here.begin(), blocks_here.end(), std::make_pair(here, ~0u));
    if (b == blocks_here.begin()) return 0;
    const HeapBlock &h = blocks[(--b)->second];
    uint32_t at = here - b->first;
    if (at > h.block.here_size) return 0;
    if (h.layout && !piece_back(h.layout, at, &at)) return 0;
    return h.block.address + at;
}

// The module that lies at an address now: of the overlays the one that was loaded last. On the DS, too, an overlay stays in
// memory after its end until another one is loaded over it.
static const DsModule *module_at(uint32_t address) {
    const DsModule *best = nullptr;
    uint32_t newest = 0;
    for (uint32_t m = 0; m < ds_module_count; m++) {
        const DsModule &d = ds_modules[m];
        if (address < d.first || address >= d.end) continue;
        if (d.overlay < 0) return &d;
        const uint32_t loaded = seen(hw_overlay_loaded[d.overlay]);
        if (loaded > newest) newest = loaded, best = &d;
    }
    return best;
}

static const DsEntry *entry_at(uint32_t address, const DsModule **module) {
    const DsModule *m = module_at(address);
    if (module) *module = m;
    if (!m || !m->count) return nullptr;
    const DsEntry *first = ds_entries + m->entry, *last = first + m->count;
    const DsEntry *e = std::upper_bound(first, last, address, [](uint32_t a, const DsEntry &x) { return a < (x.address & ADDRESS); });
    return e == first ? nullptr : e - 1;
}

const uint8_t *ds_find(uint32_t address, uint32_t *room) {
    prepare();
    if (address >= 0x023ff000 && address < 0x02400000) address += SHARED - 0x023ff000;   // the same memory once more
    if (address >= SHARED && address < SHARED + sizeof hw_shared) {
        *room = SHARED + sizeof hw_shared - address;
        return hw_shared + (address - SHARED);
    }
    if (in_heap(address)) return find_in_heap(address, room);
    if (address >= ARENA && address < ARENA_END) {        // the heap of the files: the same blocks, behind the longer heap of the objects
        const bool behind = heap_runs && address >= heap_first + heap_size;
        *room = (behind || !heap_runs ? ARENA_END : heap_first) - address;
        return hw_main_arena + (address - ARENA) + (behind ? HEAP_MORE : 0);
    }
    const DsEntry *e = entry_at(address, nullptr);
    if (!e || !e->here || kind_of(*e) != VARIABLE) return nullptr;
    const uint32_t at = address - (e->address & ADDRESS), size = sizes[e - ds_entries];
    if (at >= size) return nullptr;
    *room = size - at;
    uint32_t here = at;
    if (const DsLayout *l = layout_of_entry(e - ds_entries))
        if (!piece_at(l, at, &here, room)) return nullptr;
    return e->here + here;
}

// ---------------------------------------------------------------- program code and constants without a name
// They come out of the player's own file, unpacked as the DS does it. Conditions meet them by accident, too: a pointer that is 0
// makes the DS read the first bytes of the program.
extern "C" void MIi_UncompressBackward(uint8_t *end);
static uint32_t rom_word(uint32_t at) {
    uint32_t v = 0;
    if (at <= hw_rom_size - 4) memcpy(&v, hw_rom + at, 4);
    return v;
}
struct Image {
    uint32_t first = 0;
    std::vector<uint8_t> bytes;
    bool looked = false;
};
static Image overlay_images[131], main_image;
static std::vector<Image> always_images;                // the parts that main copies to their places at the start

static void unpack(Image &i, uint32_t first, uint32_t from, uint32_t size, uint32_t room, uint32_t packed_end) {
    if (size > hw_rom_size || from > hw_rom_size - size || size > room || room > 0x200000 || packed_end > room) return;
    i.first = first;
    i.bytes.assign(room, 0);
    memcpy(i.bytes.data(), hw_rom + from, size);
    if (packed_end) MIi_UncompressBackward(i.bytes.data() + packed_end);
}
static const Image *image_of(const DsModule &m) {
    if (m.overlay >= 0) {
        Image &i = overlay_images[m.overlay];
        if (!i.looked) {
            i.looked = true;
            const uint32_t entry = rom_word(0x50) + (uint32_t) m.overlay * 32, file = rom_word(0x48) + rom_word(entry + 24) * 8, packed = rom_word(entry + 28);
            if (rom_word(entry + 4) == m.first) unpack(i, m.first, rom_word(file), rom_word(file + 4) - rom_word(file), rom_word(entry + 8), packed >> 24 & 1 ? packed & 0xffffff : 0);
        }
        return &i;
    }
    if (!main_image.looked) {
        main_image.looked = true;
        const uint32_t from = rom_word(0x20), base = rom_word(0x28), size = rom_word(0x2c);
        uint32_t values = 0xb48;                        // module parameters, see load_program_data in sys_boot.cpp
        for (uint32_t i = 0x1c; i < 0x4000; i += 4)
            if (rom_word(from + i) == 0xdec00621 && rom_word(from + i + 4) == 0x2106c0de) values = i - 0x1c;
        const uint32_t end = rom_word(from + values + 0x14);
        unpack(main_image, base, from, size, 0x100000, end ? end - base : 0);
        if (!main_image.bytes.empty()) {
            const uint8_t *image = main_image.bytes.data();
            uint32_t v[3];
            memcpy(v, image + values, 12);              // the list of the parts and its end, and where their bytes begin
            for (uint32_t at = v[0] - base, data = v[2] - base; at + 12 <= v[1] - base && at + 12 <= 0x100000; at += 12) {
                uint32_t part[3];
                memcpy(part, image + at, 12);
                if (part[1] > 0x100000 || data + part[1] > 0x100000) break;
                always_images.push_back({part[0], std::vector<uint8_t>(image + data, image + data + part[1]), true});
                data += part[1];
            }
        }
    }
    if (m.first == main_image.first) return &main_image;
    for (const Image &i : always_images)
        if (i.first == m.first) return &i;
    return nullptr;
}
static bool program_byte(uint32_t address, uint8_t *out) {
    const DsModule *m = address < ARENA ? module_at(address) : nullptr;
    const Image *i = m ? image_of(*m) : nullptr;
    if (!i || address - i->first >= i->bytes.size()) return false;
    *out = i->bytes[address - i->first];
    return true;
}

uint32_t ds_address_of(uint32_t here) {
    prepare();
    if (here < 0x10000) return 0;
    take_blocks();
    if (heap_runs && here - heap_here() < heap_size + HEAP_MORE) return address_in_heap(here);
    // Not for video memory: far more numbers only look like a place there than there are pointers to it
    if (here - (uint32_t) (uintptr_t) hw_main_arena < 0x2afe20 || here - (uint32_t) (uintptr_t) hw_shared < sizeof hw_shared) return state_ds_address(here);
    auto k = std::upper_bound(by_place.begin(), by_place.end(), here, [](uint32_t a, const Known &x) { return a < x.here; });
    if (k == by_place.begin()) return 0;
    --k;
    const DsEntry &e = ds_entries[k->entry];
    const uint32_t at = here - k->here;
    if (kind_of(e) == VARIABLE)
        if (const DsLayout *l = layout_of_entry(k->entry)) {
            uint32_t there;
            return piece_back(l, at, &there) ? (e.address & ADDRESS) + there : 0;
        }
    if (kind_of(e) == VARIABLE) return at <= k->size ? (e.address & ADDRESS) + at : 0;
    if (here == 0x10001000) return 0;                      // the size 1.0, 1.0 in many lists, and not a function that is stored anywhere
    return at == 0 ? (e.address & ADDRESS) | (kind_of(e) == SHORT_FUNCTION) : 0;
}

uint32_t ds_read(uint32_t address, uint8_t *out, uint32_t size) {
    uint32_t done = 0;
    while (done < size) {
        const uint32_t word = (address + done) & ~3u, from = (address + done) & 3;
        uint32_t room = 0;
        uint8_t bytes[4];
        const uint8_t *p = ds_find(word, &room);
        if (p && room >= 4 && ((uintptr_t) p & 3) == 0) {
            uint32_t value;
            value = word_at((uint32_t) (uintptr_t) p);
            // A pointer: the number the DS has there. Files are mostly pictures and sounds, they only point into each other
            const bool file = word >= ARENA && word < ARENA_END && !in_heap(word);
            if (!file || value - (uint32_t) (uintptr_t) hw_main_arena < 0x2afe20)
                if (const uint32_t there = ds_address_of(value)) value = there;
            memcpy(bytes, &value, 4);
            for (uint32_t i = from; i < 4 && done < size; i++) out[done++] = bytes[i];
            continue;
        }
        p = ds_find(address + done, &room);
        if (p) out[done++] = *(const uint8_t *) state_at(p);
        else if (program_byte(address + done, out + done)) done++;
        else return done;
    }
    return done;
}

// Whether something translatable can be there at any time of the game, not only now
static bool can_be_known(uint32_t address) {
    if ((address >= ARENA && address < ARENA_END) || (address >= 0x023ff000 && address < 0x02400000)) return true;
    for (uint32_t m = 0; m < ds_module_count; m++) {
        const DsModule &d = ds_modules[m];
        if (address < d.first || address >= d.end) continue;
        const DsEntry *first = ds_entries + d.entry, *last = first + d.count;
        const DsEntry *e = std::upper_bound(first, last, address, [](uint32_t a, const DsEntry &x) { return a < (x.address & ADDRESS); });
        if (e != first && (--e)->here && kind_of(*e) == VARIABLE && address - (e->address & ADDRESS) < sizes[e - ds_entries]) return true;
        const Image *i = image_of(d);
        if (i && address - i->first < i->bytes.size()) return true;
    }
    return false;
}

uint32_t ds_read_ra(uint32_t address, uint8_t *out, uint32_t size) {
    prepare();
    uint32_t at = 0;
    if (address < 0x00400000) at = 0x02000000 + address;
    else if (address >= 0x01000000 && address < 0x01004000) at = 0x027e0000 + (address - 0x01000000);
    else return 0;
    uint32_t done = ds_read(at, out, size);
    // An object that is gone or an overlay that is not loaded: 0, so that conditions on it are not thrown away for good
    while (done < size && can_be_known(at + done)) {
        out[done++] = 0;
        done += ds_read(at + done, out + done, size - done);
    }
    return done;
}

int ds_is_code(uint32_t address) {
    if (address >= ARENA) return 0;
    const DsModule *m = module_at(address);
    return !m || address < m->data;
}

uint32_t ds_loaded_at(uint32_t address) {
    const DsModule *m = address < ARENA ? module_at(address) : nullptr;
    return m && m->overlay >= 0 ? seen(hw_overlay_loaded[m->overlay]) : 0;
}

const char *ds_name_of(uint32_t address, char *out, int size) {
    prepare();
    const DsModule *m = nullptr;
    const DsEntry *e = entry_at(address, &m);
    if (!e) return snprintf(out, size, "%08x", address), out;
    static std::vector<const char *> names;
    if (names.empty())
        for (const char *p = ds_names; names.size() < ds_entry_count; p += strlen(p) + 1) names.push_back(p);
    if (kind_of(*e) == UNKNOWN) return snprintf(out, size, "unnamed %08x+%x (%s%d)", e->address & ADDRESS, address - (e->address & ADDRESS), m->overlay < 0 ? "always " : "ov", m->overlay), out;
    snprintf(out, size, "%s+%x (%s%d)", names[e - ds_entries], address - (e->address & ADDRESS), m->overlay < 0 ? "always " : "ov", m->overlay);
    return out;
}
