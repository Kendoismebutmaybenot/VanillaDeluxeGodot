// The player's own Toads, read once from the file that VD_TOADS names (written by scripts/core/hd/wii/own_toads.gd, where its form is
// described). Outside of the game's memory on purpose: that is the same on all PCs that play together, and these are not.
#pragma once
#include <stdint.h>
#include "hw.h"

enum { TOAD_BIG_BODY, TOAD_SMALL_BODY, TOAD_BIG_HEAD, TOAD_SMALL_HEAD, TOAD_PROPELLER_BODY, TOAD_PROPELLER_HEAD, TOAD_ACORN_BODY, TOAD_ACORN_HEAD, TOAD_SHAPES };
enum { TOAD_PICTURES = 21, TOAD_EYES = 20, TOAD_OUTFITS = 5 };

typedef struct ToadShape {
    const uint32_t *words;
    uint32_t count;
    const int32_t *joint;  // 16 times x y z / 4096: the place on the joint before
} ToadShape;

typedef struct HostToads {
    ToadShape shape[TOAD_SHAPES];
    HwPicture picture[TOAD_PICTURES];
    float shift[16][3];    // for coop_toad.cpp: how far each joint sits from that of the brothers, in its own directions
} HostToads;

#ifdef __cplusplus
extern "C"
#endif
HostToads *host_toads(void);  // NULL = the player has none
