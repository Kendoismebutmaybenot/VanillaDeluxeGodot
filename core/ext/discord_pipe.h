// The way to the Discord program on this PC: a named pipe with small JSON messages (https://discord.com/developers/docs/topics/rpc).
// Only bytes go through here. What is said is decided in scripts/ui/discord_status.gd.
#pragma once
#include <stdint.h>

bool discord_open(int first);                          // false: Discord does not run. first: 0, only tests look elsewhere
int discord_read(uint8_t *out, int room);              // 0 = nothing now, -1 = it is gone
bool discord_write(const uint8_t *data, int size);
void discord_close(void);
bool discord_register(const char *id, int length);     // "Join" in Discord may start this program: a link kind of the user's own account
