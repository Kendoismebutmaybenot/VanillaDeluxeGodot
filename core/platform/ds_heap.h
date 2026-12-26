// The heap of the objects as it would be on the DS, see sys_ds_heap.cpp.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

extern int ds_heap_wanted;     // 1 = follow the heap, from the next start of the game on. In ds_map.cpp, it is not part of a saved game
extern int ds_heap_running;
extern uint32_t ds_heap_first, ds_heap_size, ds_heap_start;

// Called by the game's heap functions, only for the heap of the objects
void ds_heap_begin(void);
void ds_heap_before(uint32_t size, int alignment);
void ds_heap_after(void *object, uint32_t size, int alignment);
void ds_heap_free(void *object);
void ds_heap_resize(void *object, uint32_t size);
void ds_heap_settle(void);

uint32_t ds_size_of(uint32_t vtable);  // core/achievements/ds_map.cpp: DS size of a class that has another one here, else 0

#ifdef __cplusplus
}
#endif
