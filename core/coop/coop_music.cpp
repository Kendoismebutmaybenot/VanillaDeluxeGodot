// The music of a level with several players. The original plays star and mega music for its one player, and enemies hop to the
// beat of whatever is heard. In co-op everybody hears the star of anybody, as with one screen for all, and with a camera each
// nothing hops while the players hear different parts of a level: the beat is a part of the game and has to be the same on every PC.
#include "coop.h"
#include "visit.h"
#include "types.h"
#include "autoload_3/sound_request_state_and_build_time_text.h"
#include "main/display_and_geometry_init.h"
#include "main/save_blocks.h"
#include "main/set_next_and_loaded_object_id.h"
#include "main/slot_players.h"
#include "main/sound_requests.h"
#include "ov010/slot_player.h"

s32 GetSlotSeqId(s32 slot);

static s32 sPart[COOP_MAX_PLAYERS];  // the level music of each player's part, -1 = none yet
static s32 sApart;                   // 1 = the players do not hear the same thing from the same step on

void coop_music_reset(void) {
    for (s32 i = 0; i < COOP_MAX_PLAYERS; i++) sPart[i] = -1;
    sApart = 0;
}

static SlotPlayer *wants(s32 slot) {  // his star or mega music goes on
    SlotPlayer *p = GetObjectBySlot(slot);
    return p != NULL && (p->mActionFlags & PLAYER_FLAG_SOUND_REQUESTED) != 0 && p->mKind != SLOT_PLAYER_KIND_DEATH ? p : NULL;
}

int coop_music_of(int slot) { return coop_campaign() || slot == gCurrentSlot; }

int coop_music_stopped(void) {
    if (!coop_campaign()) return gIsSoundRequestSkippedForSlot[gCurrentSlot] != 0;
    BOOL any = FALSE;
    for (s32 i = 0; i < coop_players; i++) {
        SlotPlayer *p = GetObjectBySlot(i);
        if (p == NULL || !visit_here(i) || visit_rival(i)) continue;
        any = TRUE;
        if (gIsSoundRequestSkippedForSlot[i] == 0 || p->mKind != SLOT_PLAYER_KIND_DEATH) return 0;
    }
    return any;
}

// What happens to all at once needs one banner: the first of them brings it, on every PC.
int coop_music_first(int slot) {
    if (!coop_campaign()) return slot == gCurrentSlot;
    for (s32 i = 0; i < coop_players; i++)
        if (i != slot && GetObjectBySlot(i) != NULL && GetObjectBySlot(i)->mActionFunc == GetObjectBySlot(slot)->mActionFunc) return 0;
    return 1;
}

void coop_music_together(void) { sApart = 0; }

// All start the music of the level at the same step. Who has heard it already goes on where he is.
void coop_music_level(void) {
    if (!coop_campaign()) return;
    BOOL anew = TRUE;
    for (s32 i = 0; i < coop_players; i++) {
        if (GetObjectBySlot(i) == NULL) continue;
        const s32 part = GetSlotSeqId(i);
        for (s32 k = 0; k < coop_players; k++) anew &= sPart[k] != part;
        SlotPlayer *p = GetObjectBySlot(i);
        if (GetInvincibleTimer(i) > 60) p->RequestSoundForCurrentSlot(2);
        else if (GetColorTimer(i) != 0) p->RequestSoundForCurrentSlot(3);
    }
    if (anew) sApart = 0;
}

void coop_music_step(void) {
    if (!coop_campaign() || gCurrentKind != 3) return;
    if (gLastSoundRequest == 2 || gLastSoundRequest == 3) {
        SlotPlayer *other = NULL;
        BOOL goes = FALSE;
        for (s32 i = 0; i < coop_players; i++) {
            SlotPlayer *p = wants(i);
            if (p == NULL) continue;
            other = p;
            goes |= p->mSoundRequest == gLastSoundRequest;
        }
        if (!goes && (gSoundRequest == -2 || gSoundRequest == -1)) {
            if (other != NULL) SetSoundRequest(other->mSoundRequest);
            else RequestSoundEndIfLastRequest(gLastSoundRequest);
        }
    }
    BOOL same = TRUE;
    s32 first = -1;
    for (s32 i = 0; i < coop_players; i++) {
        if (GetObjectBySlot(i) == NULL) continue;
        sPart[i] = GetSlotSeqId(i);
        if (first < 0) first = sPart[i];
        same &= sPart[i] == first;
    }
    if (!same && gLastSoundRequest == -1 && gSeqResumeTimer == 0) sApart = 1;
}

void coop_music_beat(void) {
    if (sApart && coop_own_cameras())
        for (s32 i = 0; i < 4; i++) gSeqVariables[i] = 0;
}
