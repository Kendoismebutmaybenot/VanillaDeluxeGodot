// Where the objects of the game would lie on the DS.
//
// Many objects are longer here (room for more players), so the heap of the objects gives out other places than on the DS. This
// file repeats every request of the game on a second heap with the sizes of the original, by the game's own functions. The
// blocks of that heap tell the DS addresses. Only their heads are written, and in each one the place of the real object.
// For core/achievements/ds_map.cpp. Nothing in the game reads it, and nothing happens while ds_heap_wanted is 0.
#include "platform.h"
#include "ds_heap.h"
#include "types.h"
#include "heap_block_free_and_resize.h"
#include "heap_expanded_allocator.h"

extern "C" {

int ds_heap_running;
uint32_t ds_heap_first;                 // DS address of the first byte of the heap's memory, 0x30 behind gProcessHeap
uint32_t ds_heap_size;

enum { ROOM = 0x3b080, MORE = 0x20000 };  // MORE: how much longer the heap is here, see CreateProcessHeap
alignas(32) static u8 sMemory[ROOM + 32];
uint32_t ds_heap_start;                 // the place of ds_heap_first in sMemory
#define sStart ((u8 *) ds_heap_start)
static u32 sPending;                    // the newest object: its class is known only after its constructor
static BOOL sFull;

typedef NNSiFndExpHeapMBlockHead Block;
struct Note {                           // at the start of every block
    void *mObject;
};
static NNSFndHeapHandle heap(void) { return (NNSFndHeapHandle) sStart; }

void ds_heap_begin(void) {
    ds_heap_running = 0;
    sPending = 0;
    if (!ds_heap_wanted || gProcessHeap == NULL || gProcessHeap->mExtent - MORE > ROOM) return;
    ds_heap_first = state_ds_address((u32) gProcessHeap->mHandle);
    ds_heap_size = gProcessHeap->mExtent - MORE;
    ds_heap_start = (u32) sMemory + (ds_heap_first & 31);  // the same distance from the next number that 32 divides
    NNSFndHeapHandle h = heap();
    h->mHeapStart = (u8 *) (EXP_HEAP_BODY(h) + 1);
    h->mHeapEnd = sStart + ds_heap_size;
    h->mAttribute = 0;                  // the blocks are not cleared, nobody uses them
    NNSiFndExpHeapHead *body = EXP_HEAP_BODY(h);
    body->mGroupID = body->mFeature = 0;
    NNSiMemRegion all = {h->mHeapStart, h->mHeapEnd};
    body->mMbFreeList.mHead = body->mMbFreeList.mTail = InitMBlock(&all, 0x4652);
    body->mMbUsedList.mHead = body->mMbUsedList.mTail = NULL;
    ds_heap_running = 1;
}

static Block *block_of(const void *object) {
    for (Block *b = EXP_HEAP_BODY(heap())->mMbUsedList.mTail; b != NULL; b = b->mMBHeadPrev)
        if (((Note *) (b + 1))->mObject == object) return b;
    return NULL;
}

// The newest object is complete now (called before the next request and at the end of each step). If its class has another size on the DS, it gets its block again with that size.
void ds_heap_settle(void) {
    if (!ds_heap_running || sPending == 0) return;
    void *const object = (void *) sPending;
    sPending = 0;
    const u32 size = ds_size_of(*(const u32 *) object);
    Block *b = block_of(object);
    if (size == 0 || b == NULL || size == b->mBlockSize) return;
    NNS_FndFreeToExpHeap(heap(), b + 1);
    if (void *p = NNS_FndAllocFromExpHeapEx(heap(), size, -4)) ((Note *) p)->mObject = object;
}

// Before the real heap gives out a block: whether everything that is left is asked for.
void ds_heap_before(uint32_t size, int alignment) {
    if (!ds_heap_running) return;
    ds_heap_settle();
    sFull = size == NNS_FndGetAllocatableSizeForExpHeapEx(gProcessHeap->mHandle, alignment);
}
void ds_heap_after(void *object, uint32_t size, int alignment) {
    if (!ds_heap_running || object == NULL) return;
    if (sFull) size = NNS_FndGetAllocatableSizeForExpHeapEx(heap(), alignment);
    // The game rounds the same way, see AllocExpHeapBlock
    void *p = NNS_FndAllocFromExpHeapEx(heap(), size, ComputeRoundedAlignment(alignment, 4));
    if (p == NULL) return;              // the DS had no memory left for it
    ((Note *) p)->mObject = object;
    if (alignment == -4) sPending = (u32) object;
}
void ds_heap_free(void *object) {
    if (!ds_heap_running) return;
    if (sPending == (u32) object) sPending = 0;
    ds_heap_settle();
    Block *b = block_of(object);
    if (b == NULL) return;
    NNS_FndFreeToExpHeap(heap(), b + 1);
}
void ds_heap_resize(void *object, uint32_t size) {
    if (!ds_heap_running) return;
    ds_heap_settle();
    Block *b = block_of(object);
    if (b == NULL) return;
    NNS_FndResizeForMBlockExpHeap(heap(), b + 1, size);
}

}  // extern "C"
