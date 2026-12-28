// The scene at Peach's castle in a wide picture, sys_wide_title.cpp
#pragma once
#include "types.h"
class Process;

struct TitleRunner {
    u32 id;
    s32 x, turn, stopped, way;  // way: -1 to the left, 1 to the right, 0 = has not moved yet
    s32 off, offTurn;           // Bowser Jr.: how much farther he is drawn. Peach, whom he carries, needs the same
};
enum { TITLE_RUNNERS = 3 };     // the first character, Luigi, Bowser Jr.
extern "C" void title_go_on(Process *owner, TitleRunner *runner);  // hook: the wide pass, before it draws this one. runner: not the game's memory, it stays
