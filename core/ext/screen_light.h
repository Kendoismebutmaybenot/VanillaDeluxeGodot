// Is the screen at this place of the desktop in HDR mode (Windows 10 and newer)?
#pragma once
enum { SCREEN_UNKNOWN, SCREEN_SDR, SCREEN_HDR };
// peak: the brightest light it says it can make, in nits
int screen_light(int x, int y, float *peak);
