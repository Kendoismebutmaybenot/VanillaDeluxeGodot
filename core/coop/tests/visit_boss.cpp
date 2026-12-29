// For --fight of visit_test.cpp: Bowser Jr. as the game knows him
#include "ov028/koopa_jr.h"
extern "C" int boss_jr(void *address, int put_x, int *x) {     // his hits (0x30 each). put_x: to this place, while he stands
    KoopaJr *jr = (KoopaJr *) address;
    if (put_x != 0 && jr->mVelocity.x == 0 && jr->mVelocity.y == 0) jr->mPos.x = put_x;
    *x = jr->mPos.x;
    return jr->mDamage;
}
