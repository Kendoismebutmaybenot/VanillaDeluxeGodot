// Save states: the whole running game as bytes (core/platform/state.h), for one player or several with one picture on this PC.
//
// What travels is a small head and the bytes of state_export(). Whether they may be read at all is decided by the display: a state
// holds addresses and stacks, so one from somebody else could make this program do anything. See scripts/core/save_states.gd.
//
// The save chip does not go back: it holds all three files, and an old state would take away what was saved in them since. The game
// writes to it again only when the player saves.
#include <stdlib.h>
#include <string.h>
#include "../../coop/coop.h"
#include "../../coop/group.h"
#include "../../deluxe/deluxe.h"
#include "../../net/net_api.h"
#include "../../achievements/achievements.h"
#include "../../platform/ahead.h"
#include "../../platform/platform.h"
#include "../../platform/state.h"
#include "../link_os.h"
#include "host.h"

namespace {
struct Head {
    uint32_t magic, players, deluxe, rom;
};
const uint32_t MAGIC = 0x32534456;   // "VDS2"
const uint32_t WRITING = 30;         // steps after the last write to the save chip: more of it may follow

// Which game file it is: title, code and the checksums that stand in its head.
uint32_t rom_number() {
    uint32_t h = 2166136261u;
    for (int i = 0; i < 0x160; i++) h = (h ^ hw_rom[i]) * 16777619u;
    return h;
}

uint32_t last_writes, last_step;
}  // namespace

// Once per finished step: when did the game write to the save chip?
extern "C" void host_state_step(uint32_t step) {
    if ((uint32_t) hw_save_writes != last_writes) last_writes = (uint32_t) hw_save_writes, last_step = step;
}

static Head head_now() { return {MAGIC, coop_campaign() ? (uint32_t) coop_players : 1u, deluxe_on ? 1u : 0u, rom_number()}; }

// 0 = done, or STATE_* of link.h
extern "C" int host_state(int what) {
    if (!state_is_open() || !host_ahead_running() || group_running() || net_playing() || visit_on) return LINK_STATE_NOT_HERE;
    static uint8_t *room;
    static size_t most;
    const Head here = head_now();
    if (what == LINK_STATE_SAVE) {
        const uint32_t step = ahead_settle();
        host_state_step(step);
        if (last_writes && step - last_step < WRITING) return LINK_STATE_BUSY;
        const size_t need = state_export(nullptr, 0);
        if (need > most) {
            free(room);
            room = (uint8_t *) malloc(need);
            most = room ? need : 0;
        }
        const size_t size = room ? state_export(room, most) : 0;
        if (!size || size + sizeof here > LINK_STATE_DATA) return LINK_STATE_TOO_LARGE;
        memcpy(host_link->state_data, &here, sizeof here);
        memcpy(host_link->state_data + sizeof here, room, size);
        host_link->state_size = (uint32_t) (size + sizeof here);
        return 0;
    }
    const uint32_t size = host_link->state_size;
    Head from;
    if (size <= sizeof from || size > LINK_STATE_DATA) return LINK_STATE_DAMAGED;
    memcpy(&from, host_link->state_data, sizeof from);
    if (from.magic != MAGIC) return LINK_STATE_DAMAGED;
    if (from.rom != here.rom) return LINK_STATE_OTHER_ROM;
    if (from.players != here.players || from.deluxe != here.deluxe) return LINK_STATE_OTHER_GAME;
    ahead_settle();
    static uint8_t chip[sizeof hw_save];
    memcpy(chip, hw_save, sizeof chip);
    const int writes = hw_save_writes;
    const int error = state_import(host_link->state_data + sizeof from, size - sizeof from);
    if (error) return error == 1 ? LINK_STATE_DAMAGED : error == 2 ? LINK_STATE_OTHER_VERSION : LINK_STATE_NO_PLACE;
    memcpy(hw_save, chip, sizeof chip);
    hw_save_writes = writes;
    last_writes = (uint32_t) writes, last_step = hw_frame - WRITING;
    ahead_restart(link_now());
    // The pictures of the moment that is gone: the display counts steps, and theirs have other numbers
    for (LinkFrame &f : host_link->frame) f.number = 0;
    ra_state_loaded();
    return 0;
}
