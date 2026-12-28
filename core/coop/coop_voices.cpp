// The voices of both brothers. The original loads those of the one who plays, and its sound memory has no room for more in many
// levels: the other one was silent in co-op. Here all four sets lie in a memory of their own and stay there from the first level on.
#include "coop.h"
#include "types.h"
#include "sound_archive_load.h"
#include "sound_archive_item_loading.h"

enum { MARIO = 47, LUIGI = 48, MARIO_COMMON = 51, LUIGI_COMMON = 52 };  // groups of the sound archive

static u32 sRoom[0x38000 / 4];
static NNSSndHeap *sVoices;

void coop_voices_reset(void) { sVoices = NULL; }

int coop_voices(void) {
    if (!coop_campaign()) return 0;
    if (sVoices == NULL) sVoices = NNS_SndHeapCreate(sRoom, sizeof sRoom);
    if (sVoices == NULL) return 0;
    static const s32 kSets[] = {MARIO_COMMON, LUIGI_COMMON, MARIO, LUIGI};
    BOOL all = TRUE;
    for (s32 set : kSets) all &= NNS_SndArcLoadGroup(set, sVoices) != 0;  // what is there already is only connected again
    return all;
}
