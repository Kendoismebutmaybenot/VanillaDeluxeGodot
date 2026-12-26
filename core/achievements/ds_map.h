// Reads the memory of the running game by the addresses it has on the DS.
//
// Achievements of RetroAchievements are conditions over the main memory of the DS. Here every variable lies elsewhere, so
// an address has to be translated, and a pointer that is read has to come out as the number the DS would hold.
//
//   always loaded parts, overlays   ds_symbols.txt: name and DS address of each variable. build.py makes a table of it
//   objects of the levels           their heap is followed block by block, see sys_ds_heap.cpp
//   shared memory, fast memory      whole blocks
//   program code, constants         out of the player's own file
//
// Call everything here from the thread that runs the game, between two steps, and between ds_begin() and ds_end().
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The memory of which step, see state_look() in core/platform/state.h: 0 = ok. ds_end() afterwards. hw_frame = as it is now.
int ds_begin(uint32_t step);
void ds_end(void);
// Reads bytes from a DS address (0x02000000 .., 0x027e0000 ..). Returns how many are known from the first one on.
uint32_t ds_read(uint32_t address, uint8_t *out, uint32_t size);
// The same for the numbers RetroAchievements uses: 0 .. 0x3fffff main memory, 0x1000000 .. 0x1003fff fast memory. What is not
// there now, but at other times of the game, reads as 0. What can never be translated is missing: rcheevos then takes the
// achievements that need it out of the game and says so, they cannot be earned by mistake.
uint32_t ds_read_ra(uint32_t address, uint8_t *out, uint32_t size);
// 1 = the heap of the objects was followed since the start of the game. Without that nothing on it has a DS address.
int ds_heap_followed(void);
// The place of a DS address in this process (see state_at for an older step), NULL when it is not known. room: bytes that lie together from there on.
const uint8_t *ds_find(uint32_t address, uint32_t *room);
// The DS address of a place in this process, 0 when there is none.
uint32_t ds_address_of(uint32_t here);
// For reports: whether program code or nothing at all is there now, not data
int ds_is_code(uint32_t address);
uint32_t ds_loaded_at(uint32_t address);  // a number that changes when another overlay is loaded there
// Which entry of the table an address belongs to now: 0 = none, 1 = found, 2 = there is something without a name
int ds_entry_of(uint32_t address, uint32_t *entry, uint32_t *offset, int *overlay);
// For reports of the test programs (tests/ds_names.cpp): the variable and the module a DS address belongs to now.
const char *ds_name_of(uint32_t address, char *out, int size);

#ifdef __cplusplus
}
#endif
