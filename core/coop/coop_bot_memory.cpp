// For tests only: how much of the game's memory is free, and a player who is held still for ever.
#include "types.h"
#include "ov010/slot_player.h"
#include "main/slot_players.h"
#include "main/set_next_and_loaded_object_id.h"
#include "main/display_and_geometry_init.h"
#include "main/file_slot.h"
#include "heap_block_free_and_resize.h"
#include "heap_expanded_allocator.h"

// Free bytes of the game's two heaps, and their largest free pieces: main, main piece, objects, objects piece
extern "C" void coop_bot_memory_free(u32 out[4]) {
    Heap *const heaps[2] = {gMainHeap, gProcessHeap};
    for (s32 i = 0; i < 2; i++) {
        out[i * 2] = out[i * 2 + 1] = 0;
        if (heaps[i] == NULL || heaps[i]->mHandle == NULL) continue;
        NNSiFndExpHeapHead *body = EXP_HEAP_BODY((NNSiFndHeapHead *) heaps[i]->mHandle);
        for (NNSiFndExpHeapMBlockHead *b = body->mMbFreeList.mHead; b != NULL; b = b->mMBHeadNext) {
            out[i * 2] += b->mBlockSize;
            if (b->mBlockSize > out[i * 2 + 1]) out[i * 2 + 1] = b->mBlockSize;
        }
    }
}

extern "C" int coop_bot_hold(int slot) {  // like an enemy that swallows him and then goes away
    SlotPlayer *p = gCurrentKind == 3 ? GetObjectBySlot(slot) : NULL;
    return p != NULL && p->TryEnterInertAction(1);
}

// The balls that fly now, 5 numbers each: kind, whose, speed x, speed y, x. Returns how many.
#include "ov010/projectile.h"
extern "C" int coop_bot_balls(int32_t *out) {
    int n = 0;
    for (int i = 0; gCurrentKind == 3 && gProjectilePool != NULL && i < 16; i++) {
        const Projectile &b = gProjectilePool->mProjectiles[i];
        if (b.mPresent == 0) continue;
        int32_t *o = out + 5 * n++;
        o[0] = b.mKind, o[1] = BALL_SLOT(b.mKind), o[2] = b.mVelocity.x, o[3] = b.mVelocity.y, o[4] = b.mPos.x;
    }
    return n;
}
