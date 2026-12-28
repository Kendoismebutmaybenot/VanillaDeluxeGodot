// RetroAchievements in the original game, casual mode only. Runs inside the game's process on the game's own thread.
//
// The library rcheevos (third_party) decides everything: which achievements there are comes from the server, when one is
// earned follows from the conditions and from the memory of the game, read by its DS addresses (ds_map.h).
// This file only connects it: requests go to the display as messages, its answers come back with ra_command().
//
// Rules of retroachievements.org for ports like this one (docs.retroachievements.org, "Recomps & Decomps"):
// casual mode only, the sets of the original game as they are, an own user agent, only the token is kept, the hash of the
// player's own file. Ours on top: never online, never with several players, never in the Deluxe mode with its new power-ups.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    RA_ON = 1,          // data: address of the server, empty = the real one. Before the game starts: it takes effect with the next start
    RA_OFF,
    RA_LOGIN_PASSWORD,  // data: name, line break, password. The password is overwritten afterwards
    RA_LOGIN_TOKEN,     // data: name, line break, token
    RA_LOGOUT,
    RA_ANSWER,          // number of the request, HTTP status (0 = no connection), data: what the server sent
    RA_LIST,            // asks for the list of achievements
};
int ra_command(int what, int number, int status, uint8_t *data, uint32_t size);  // 0 = ok

void ra_game_starts(int allowed);    // the game starts from the beginning. allowed = 0: with several players, Deluxe, online
void ra_state_loaded(void);          // the game was put to another moment: nothing that was counted until now goes on
void ra_step(uint32_t step);         // this step really happened (AheadConfig.final). Exactly once, in their order
void ra_idle(void);                  // while no step runs, a few times per second
void ra_close(void);

// The next message for the display, a text in JSON, or NULL. It stays right until the next call of anything here.
//   {"do":"request","id":1,"url":"..","post":"..","type":".."}   send it, answer with RA_ANSWER. Has the token in it: never write it down
//   {"do":"hello","agent":"rcheevos/12.5"}                       for the user agent
//   {"do":"user","name":"..","token":"..","points":0}            signed in. Keep name and token
//   {"do":"refused","text":"..","wrong":true}                    not signed in. wrong = name, password or token are not right
//   {"do":"game","title":"..","count":0,"done":0,"points":0,"all":0,"broken":0}   broken: cannot work in this port
//   {"do":"no_game","text":"unknown"}                            or "version", "file", "offline": then sign in again a little later
//   {"do":"unlocked","id":0,"title":"..","text":"..","points":0}
//   {"do":"late"}                                                the game ran already when RA_ON came: nothing counts before the next start
//   {"do":"finished"}  {"do":"offline"}  {"do":"online"}  {"do":"error","text":".."}
//   {"do":"list","items":[[id,"title","text",points,state,"progress"],..]}   state: 0 open, 1 earned, 2 cannot work here
const char *ra_message(void);

// For tests
int ra_steps(void);                  // steps that were looked at
int ra_hash(const uint8_t *rom, uint32_t size, char out[33]);  // the number RetroAchievements knows a DS file by

#ifdef __cplusplus
}
#endif
