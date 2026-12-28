# RetroAchievements

Casual mode only, for one player in the original game. Nothing is earned with friends, online, in the Deluxe mode or with cheats.
rcheevos with `rc_client` runs inside the game program (`core/achievements/`). The program of the menus only carries its requests.

## Which game the site sees

The achievements of [New Super Mario Bros.](https://retroachievements.org/game/11729) are made for the European game. This port is made from the USA version, and the site marks that file as not compatible: the same variables lie at other addresses.

The RetroAchievements team allowed Vanilla Deluxe to ask for the set with the number (hash) of the European game, 27 December 2026: [docs issue 477](https://github.com/RetroAchievements/docs/issues/477). In return the conditions have to mean the same here. This page says how that is done.

- The conditions come fresh from the site at every start of a game. Nothing of them is stored. `achievements.json` only keeps the name, the token and what the list in the menu shows.
- `european.cpp` translates every address in them when they arrive. `ds_map.cpp` then finds the variable in this program.
- A condition with anything unknown in it is left out as a whole. The list in the menu shows it as not possible here. It can never be earned by mistake.
- The log says how many were left out and which European addresses are missing, for example `missing: 1bf16d`.

## The translation

Made from the public memory notes of the set and the names in the USA decompilation.

| European address | USA | What is there |
|---|---|---|
| `098050` to `09810f` | `-12640` | world, level, character, screen |
| `099cb0` to `09b4ab` | `-12664` | buttons, the save: finished levels, star coins |
| `09dbc0` to `09dc2f` | `-1289c` | power-up, kept item, star, lives, coins, score |
| `0dc374` to `0dc46b` | `-120a0` | red coins, blocks that are struck several times |
| `0dc94c` to `0dc96b` | `-120b4` | may the level be left, time |
| `138378` | `129480` | fireballs on the screen |
| `09dbf8`, pointer to the player | `08b35c` | `+5c` to `+63`: 4 more. `+718` to `+767`: 54 more |
| `139474`, pointer to the state of the level | `12a680` | `+1534`: `+1738` |

An object is smaller in the European version: its positions have no pointer to their type. That is why the distance inside of objects grows, 4 bytes for each such position.

Not translated: the health of the bosses, the minigames, the timer of the red coins and the flag pole. They lie in objects and in parts of the game that are loaded only when needed, and there is no proof for their place yet.

## Tests

- `core/achievements/tests/european_test.cpp`: the form of the conditions, without the game.
- `ra_ahead_test.exe ROM KEYS STEPS`: a recorded game. Each achievement is there twice, with the USA address and with the European one. Both have to be earned in the same step, also while the game runs ahead.
- `scripts/core/tests/cheevo_tests.tscn` with `fake_server.py`: signing in, no connection, the menu. No test ever talks to the real site.

## Open since 1.0.92

`Cheevos.open` is true for players; the tests set it to false. When 1.0.92 was made, no achievement had been earned on the real site yet: the translation was proven with recorded games and a stand-in server only. The first reports of players decide what has to be corrected. The log in a report (F1) has the line `missing:` with the addresses that nobody has translated.

After a save state was loaded, everything an achievement has counted so far starts again from zero.
