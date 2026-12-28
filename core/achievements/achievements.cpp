// See achievements.h.
#include "achievements.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <chrono>
#include <deque>
#include <map>
#include <string>
#include "../platform/ds_heap.h"
#include "../platform/platform.h"
#include "ds_map.h"
#include "european.h"
#include "rc_client.h"
#include "rc_consoles.h"
#include "rc_hash.h"

extern "C" int cheats_on;             // core/deluxe/deluxe_cheats.cpp: nothing is earned with them
extern "C" int rom_has_extras(void);  // sys_romdata.cpp: the file is another version of the game

static rc_client_t *client;
static std::deque<std::string> messages;
static bool allowed, was_allowed, told_late, signed_in, loading;
static int steps;
struct Waiting {
    rc_client_server_callback_t callback;
    void *data;
};
static std::map<int, Waiting> waiting;
static int last_request;
static std::string last_message;

// ---------------------------------------------------------------- messages
static std::string quoted(const char *text) {
    std::string out = "\"";
    for (const char *p = text ? text : ""; *p; p++) {
        const unsigned char c = (unsigned char) *p;
        if (c == '"' || c == '\\') out += '\\', out += *p;
        else if (c < 32) {
            char t[8];
            snprintf(t, sizeof t, "\\u%04x", c);
            out += t;
        } else out += *p;
    }
    return out + "\"";
}
static std::string number(long long n) { return std::to_string(n); }
static void say(std::string text) { messages.push_back("{\"do\":" + text + "}"); }

const char *ra_message(void) {
    if (messages.empty()) return nullptr;
    last_message.swap(messages.front());
    messages.pop_front();
    return last_message.c_str();
}

// ---------------------------------------------------------------- what the library asks for
static uint32_t RC_CCONV read_memory(uint32_t address, uint8_t *buffer, uint32_t size, rc_client_t *) {
    return ds_read_ra(address, buffer, size);
}

static void RC_CCONV server_call(const rc_api_request_t *request, rc_client_server_callback_t callback, void *data, rc_client_t *) {
    waiting[++last_request] = {callback, data};
    say("\"request\",\"id\":" + number(last_request) + ",\"url\":" + quoted(request->url) + ",\"post\":" + quoted(request->post_data) + ",\"type\":" + quoted(request->content_type));
}

static void RC_CCONV on_event(const rc_client_event_t *e, rc_client_t *) {
    switch (e->type) {
        case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED:
            say("\"unlocked\",\"id\":" + number(e->achievement->id) + ",\"title\":" + quoted(e->achievement->title) + ",\"text\":" + quoted(e->achievement->description) +
                ",\"points\":" + number(e->achievement->points));
            break;
        case RC_CLIENT_EVENT_GAME_COMPLETED: say("\"finished\""); break;
        case RC_CLIENT_EVENT_DISCONNECTED: say("\"offline\""); break;
        case RC_CLIENT_EVENT_RECONNECTED: say("\"online\""); break;
        case RC_CLIENT_EVENT_SERVER_ERROR: say("\"error\",\"text\":" + quoted(e->server_error ? e->server_error->error_message : "")); break;
        default: break;
    }
}

// ---------------------------------------------------------------- the player's own file
struct Reader {
    const uint8_t *data;
    int64_t size, at;
};
static const uint8_t *hash_data;
static int64_t hash_size;
static void *RC_CCONV file_open(const char *) { return new Reader{hash_data, hash_size, 0}; }
static void RC_CCONV file_seek(void *f, int64_t offset, int origin) {
    Reader *r = (Reader *) f;
    r->at = offset + (origin == SEEK_CUR ? r->at : origin == SEEK_END ? r->size : 0);
}
static int64_t RC_CCONV file_tell(void *f) { return ((Reader *) f)->at; }
static size_t RC_CCONV file_read(void *f, void *to, size_t size) {
    Reader *r = (Reader *) f;
    if (r->at < 0 || r->at >= r->size) return 0;
    if ((int64_t) size > r->size - r->at) size = (size_t) (r->size - r->at);
    memcpy(to, r->data + r->at, size);
    r->at += (int64_t) size;
    return size;
}
static void RC_CCONV file_close(void *f) { delete (Reader *) f; }

int ra_hash(const uint8_t *rom, uint32_t size, char out[33]) {
    hash_data = rom, hash_size = size;
    rc_hash_iterator_t i;
    rc_hash_initialize_iterator(&i, "game.nds", nullptr, 0);
    i.callbacks.filereader = {file_open, file_seek, file_tell, file_read, file_close};
    const int ok = rc_hash_generate(out, RC_CONSOLE_NINTENDO_DS, &i);
    rc_hash_destroy_iterator(&i);
    return ok ? 0 : 1;
}

// ---------------------------------------------------------------- signing in and the game
static void tell_game(void) {
    const rc_client_game_t *g = rc_client_get_game_info(client);
    rc_client_user_game_summary_t s = {};
    rc_client_get_user_game_summary(client, &s);
    say("\"game\",\"title\":" + quoted(g ? g->title : "") + ",\"count\":" + number(s.num_core_achievements) + ",\"done\":" + number(s.num_unlocked_achievements) + ",\"points\":" + number(s.points_unlocked) +
        ",\"all\":" + number(s.points_core) + ",\"broken\":" + number(s.num_unsupported_achievements));
}
// A file the site knows but does not accept has a number of its own, with one made-up achievement that says so
static const uint32_t REFUSED_FROM = 1000000000;
static void RC_CCONV on_game(int result, const char *error, rc_client_t *, void *) {
    loading = false;
    if (result == RC_OK) {
        const rc_client_game_t *g = rc_client_get_game_info(client);
        if (!g || g->id < REFUSED_FROM) return tell_game();
        rc_client_unload_game(client);
        return say("\"no_game\",\"text\":\"refused\"");
    }
    if (result != RC_ABORTED) say("\"no_game\",\"text\":" + std::string(result == RC_NO_GAME_LOADED ? "\"unknown\"" : "\"offline\""));   // offline: no answer, or one that makes no sense
}
// The set of the site is made for the European version. This is what the site calls that file, and the one this port needs. The team of
// RetroAchievements allowed Vanilla Deluxe to ask for the European set, see docs/ACHIEVEMENTS.md. The conditions are translated.
static const char EUROPE[] = "157223a8b0b6df3c0d0ca85980d3a443", USA[] = "46e614880c985b2bd662965cd7464c9e";
static const int EUROPEAN_SET = 11729;
static bool is_european(const std::string &body) {
    for (const char *name : {"\"GameId\":", "\"GameID\":", "\"ID\":"}) {
        const size_t at = body.find(name);
        if (at != std::string::npos && atoi(body.c_str() + at + strlen(name)) == EUROPEAN_SET) return true;
    }
    return false;
}

static void load_game(void) {
    if (!client || !signed_in || loading || rc_client_is_game_loaded(client) || !hw_rom) return;
    char hash[33];
    if (rom_has_extras()) return say("\"no_game\",\"text\":\"version\"");  // its own number is another one, and its memory, too
    if (ra_hash(hw_rom, hw_rom_size, hash) != 0) return say("\"no_game\",\"text\":\"file\"");
    if (!strcmp(hash, USA)) strcpy(hash, EUROPE);
    loading = true;
    rc_client_begin_load_game(client, hash, on_game, nullptr);
}
static void RC_CCONV on_login(int result, const char *error, rc_client_t *, void *) {
    const rc_client_user_t *u = result == RC_OK ? rc_client_get_user_info(client) : nullptr;
    if (!u) {
        if (result != RC_ABORTED)
            say("\"refused\",\"wrong\":" + std::string(result == RC_INVALID_CREDENTIALS || result == RC_EXPIRED_TOKEN || result == RC_ACCESS_DENIED ? "true" : "false") + ",\"text\":" + quoted(error));
        return;
    }
    signed_in = true;
    say("\"user\",\"name\":" + quoted(u->username) + ",\"show\":" + quoted(u->display_name) + ",\"token\":" + quoted(u->token) + ",\"points\":" + number(u->score_softcore));
    load_game();
}

static void list(void) {
    std::string out;
    rc_client_achievement_list_t *l = client ? rc_client_create_achievement_list(client, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE) : nullptr;
    for (uint32_t b = 0; l && b < l->num_buckets; b++)
        for (uint32_t i = 0; i < l->buckets[b].num_achievements; i++) {
            const rc_client_achievement_t *a = l->buckets[b].achievements[i];
            const int state = a->unlocked & RC_CLIENT_ACHIEVEMENT_UNLOCKED_SOFTCORE ? 1 : a->state == RC_CLIENT_ACHIEVEMENT_STATE_DISABLED ? 2 : 0;
            out += (out.empty() ? "[" : ",[") + number(a->id) + "," + quoted(a->title) + "," + quoted(a->description) + "," + number(a->points) + "," + number(state) + "," + quoted(a->measured_progress) + "]";
        }
    if (l) rc_client_destroy_achievement_list(l);
    say("\"list\",\"items\":[" + out + "]");
}

// ---------------------------------------------------------------- commands
static void forget(void *p, size_t size) {               // a password. volatile: really done, although nobody reads it again
    for (volatile char *c = (volatile char *) p; size--; c++) *c = 0;
}

void ra_close(void) {
    if (client) rc_client_destroy(client);
    client = nullptr;
    signed_in = loading = told_late = false;
    ds_heap_wanted = 0;
    waiting.clear();
    messages.clear();
}

static bool turn_on(const char *host) {
    ra_close();
    client = rc_client_create(read_memory, server_call);
    if (!client) return false;
    rc_client_set_hardcore_enabled(client, 0);           // casual mode, for good: nothing here ever calls it with 1
    rc_client_set_event_handler(client, on_event);
    if (*host) rc_client_set_host(client, host);
    ds_heap_wanted = 1;
    char agent[64] = "";
    rc_client_get_user_agent_clause(client, agent, sizeof agent);
    say("\"hello\",\"agent\":" + quoted(agent));
    return true;
}

int ra_command(int what, int id, int status, uint8_t *data, uint32_t size) {
    std::string text((const char *) data, what == RA_ANSWER ? 0 : size);
    if (what == RA_ON) return turn_on(text.c_str()) ? 0 : 1;
    if (what == RA_OFF) return ra_close(), 0;
    if (!client) return 1;
    const size_t line = text.find('\n');
    const std::string name = text.substr(0, line);
    std::string secret = line == std::string::npos ? "" : text.substr(line + 1);
    switch (what) {
        case RA_LOGIN_PASSWORD:
        case RA_LOGIN_TOKEN:
            signed_in = false;
            if (what == RA_LOGIN_PASSWORD) rc_client_begin_login_with_password(client, name.c_str(), secret.c_str(), on_login, nullptr);
            else rc_client_begin_login_with_token(client, name.c_str(), secret.c_str(), on_login, nullptr);
            forget(data, size), forget(&text[0], text.size()), forget(&secret[0], secret.size());
            return 0;
        case RA_LOGOUT:
            rc_client_logout(client);
            signed_in = loading = false;
            return 0;
        case RA_ANSWER: {
            auto w = waiting.find(id);
            if (w == waiting.end()) return 0;            // of a client that is gone
            const Waiting now = w->second;
            waiting.erase(w);
            std::string body((const char *) data, size);
            EuropeanReport report;
            if (is_european(body) && european_answer(body, &report) && report.conditions > 0) {
                std::string list;
                for (const std::string &m : report.missing) list += (list.empty() ? "" : " ") + m;
                say("\"translated\",\"count\":" + number(report.conditions) + ",\"out\":" + number(report.left_out) + ",\"missing\":" + quoted(list.c_str()));
            }
            rc_api_server_response_t r = {};
            r.body = body.c_str();
            r.body_length = body.size();
            r.http_status_code = status > 0 ? status : RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
            now.callback(&r, now.data);
            return 0;
        }
        case RA_LIST: return list(), 0;
    }
    return 1;
}

// ---------------------------------------------------------------- the game goes on
void ra_game_starts(int yes) {
    allowed = yes != 0;
    was_allowed = false;
    load_game();
}

void ra_state_loaded(void) { was_allowed = false; }

void ra_step(uint32_t step) {
    if (!client || !rc_client_is_game_loaded(client)) return ra_idle();
    const bool here = ds_begin(step) == 0, followed = here && ds_heap_followed();
    if (!followed || !allowed || cheats_on) {
        ds_end();
        if (here && allowed && !cheats_on && !told_late && step > 60) told_late = true, say("\"late\"");
        was_allowed = false;
        return ra_idle();
    }
    if (!was_allowed) rc_client_reset(client);           // another game than before: nothing that was counted goes on
    was_allowed = true;
    steps++;
    rc_client_do_frame(client);
    ds_end();
}

void ra_idle(void) {
    if (!client) return;
    static std::chrono::steady_clock::time_point last;   // it wants to be called a few times per second, not in every step
    const auto now = std::chrono::steady_clock::now();
    if (now - last < std::chrono::milliseconds(250)) return;
    last = now;
    rc_client_idle(client);
}

int ra_steps(void) { return steps; }
