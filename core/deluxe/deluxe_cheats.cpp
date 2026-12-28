// Cheats, see deluxe.h. With none of them on nothing here does anything: the game is the original, step for step.
#include "deluxe.h"
#include "coop.h"
#include "ov010/slot_player.h"
#include "main/slot_players.h"
#include "main/remembered_game_state.h"
#include "main/display_and_geometry_init.h"
#include "main/common.h"

extern "C" int cheats_on;  // platform/host_sound.cpp: a choice of this PC, not part of the game's saves

enum { SLOTS = 4, EARLY_STEPS = 6 };  // a tenth of a second
static s8 sEarly[SLOTS];              // steps for which a press of jump in the air is still remembered
static s8 sStood[SLOTS];              // he stood on the ground when the step began

// Never against somebody else: only alone and in the campaign together
int cheat(int what) { return cheats_on & what && !visit_on && (gLinkSessionKind == 0 || coop_campaign()); }

// Mario stands on the ground: was jump pressed a moment too early, and is it still held?
int cheat_early_jump(int slot) {
    if (!cheat(CHEAT_EARLY_JUMP) || slot < 0 || slot >= SLOTS || !sEarly[slot]) return 0;
    sEarly[slot] = 0;
    return 1;
}

// After a player's step
void cheats_step(void *player) {
    SlotPlayer *p = (SlotPlayer *) player;
    const int slot = p->mOwnerSlot;
    if (slot < 0 || slot >= SLOTS) return;
    const int stood = sStood[slot];
    sStood[slot] = (p->mContactFlags & SLOT_PLAYER_CONTACT_NEGATIVE_Y_BLOCKED) != 0;
    if (!cheat(CHEAT_EARLY_JUMP) || (p->mContactFlags & SLOT_PLAYER_CONTACT_CENTER_UNDER_SURFACE) != 0) {  // under water jump is a stroke
        sEarly[slot] = 0;
    } else if (!stood && p->IsJumpKeyPressed()) {
        sEarly[slot] = EARLY_STEPS;
    } else if (sEarly[slot] && (--sEarly[slot] == 0 || !p->IsJumpKeyDown())) {
        sEarly[slot] = 0;
    }
}
