// See european.h. The format of the conditions: rcheevos/src/rcheevos/condition.c, operand.c, memref.c.
#include "european.h"
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>

namespace {

// Parts of the memory that lie in one piece in both versions, first European address, one after the last, distance.
struct Part { uint32_t first, end, less; };
const Part kParts[] = {
    {0x098050, 0x098110, 0x12640},   // current level, world, character, input
    {0x099cb0, 0x09b4ac, 0x12664},   // buttons, everything in the save
    {0x09dbc0, 0x09dc30, 0x1289c},   // power-up, lives, coins, score, the pointer to the player
    {0x0dc374, 0x0dc46c, 0x120a0},   // red coins, blocks that were struck
    {0x0dc94c, 0x0dc96c, 0x120b4},   // may the level be left, time
    {0x138378, 0x138379, 0x0eef8},   // fireballs on the screen
};
// What lies behind a pointer. An object of the European version is smaller: its positions have no pointer to their type.
struct Field { uint32_t first, end; int32_t more; };
const Field kPlayer[] = {{0x5c, 0x64, 4}, {0x718, 0x768, 0x54}, {0, 0, 0}};
const Field kLevel[] = {{0x1534, 0x1538, 0x204}, {0, 0, 0}};   // 0 is being loaded, 1 runs, 2 paused, 3 finished
struct Pointer { uint32_t european, usa; const Field *fields; };
const Pointer kPointers[] = {{0x09dbf8, 0x08b35c, kPlayer}, {0x139474, 0x12a680, kLevel}};

const char kNothing[] = "0xH0ffffff0=1";       // no such address on the DS

bool translate(uint32_t address, uint32_t size, uint32_t *usa) {
    for (const Pointer &p : kPointers)
        if (address == p.european && size <= 4) return *usa = p.usa, true;
    for (const Part &p : kParts)
        if (address >= p.first && address + size <= p.end) return *usa = address - p.less, true;
    return false;
}

struct Reader {
    const char *at;
    std::string out;
    std::vector<std::string> *missing;
    bool good = true;                    // the form is understood
    bool known = true;                   // and everything in it has a place here
    // What the condition before gave as the start of the address
    enum { NOTHING, POINTER, INDEX, UNKNOWN } base = NOTHING;
    const Pointer *pointer = nullptr;

    void take(int n) { out.append(at, n), at += n; }
    void lost(const char *format, uint32_t a, uint32_t b) {
        known = false;
        char t[40];
        snprintf(t, sizeof t, format, a, b);
        if (missing && std::find(missing->begin(), missing->end(), t) == missing->end()) missing->push_back(t);
    }

    // The memory operand after d, p, b, ~: "0xH0098054", "fF0098054"
    void memory(uint32_t *plain, uint32_t *bytes) {
        uint32_t size = 1;
        if (at[0] == '0' && (at[1] == 'x' || at[1] == 'X')) {
            take(2);
            switch (toupper((unsigned char) *at)) {
                case ' ': case 'I': size = 2, take(1); break;
                case 'X': case 'G': size = 4, take(1); break;
                case 'W': case 'J': size = 3, take(1); break;
                case 'H': case 'M': case 'N': case 'O': case 'P': case 'Q': case 'R': case 'S': case 'T': case 'L': case 'U': case 'K': take(1); break;
                default: size = 2;           // no letter: 16 bits
            }
        } else if (toupper((unsigned char) at[0]) == 'F' && isalpha((unsigned char) at[1])) size = 4, take(2);
        else return void(good = false);
        if (!isxdigit((unsigned char) *at)) return void(good = false);
        char *end;
        const uint32_t address = strtoul(at, &end, 16);
        at = end;
        *plain = address, *bytes = size;
        uint32_t usa = 0x0ffffff0;
        if (base == POINTER) {
            const Field *f = pointer->fields;
            while (f->end && !(address >= f->first && address + size <= f->end)) f++;
            if (f->end) usa = address + f->more;
            else lost("%x+%x", pointer->european, address);
        } else if (base == UNKNOWN) lost("?+%x", address, 0);
        else if (!translate(address, size, &usa)) lost("%x", address, 0);
        char t[16];
        snprintf(t, sizeof t, "%06x", usa);
        out += t;
    }

    // plain: the address when it is one, 0 = a number
    void operand(uint32_t *plain, uint32_t *bytes) {
        *plain = 0, *bytes = 0;
        const char c = *at;
        if (c == 'h' || c == 'H') {
            take(1);
            if (!isxdigit((unsigned char) *at)) return void(good = false);
            while (isxdigit((unsigned char) *at)) take(1);
            return;
        }
        if (c == '{') {                          // a remembered value: {recall}
            while (*at && *at != '}') take(1);
            if (!*at) return void(good = false);
            return take(1);
        }
        if (((c == 'f' || c == 'F') && !isalpha((unsigned char) at[1])) || c == 'v' || c == 'V' || c == '+' || c == '-' || (isdigit((unsigned char) c) && !(c == '0' && (at[1] == 'x' || at[1] == 'X')))) {
            if (isalpha((unsigned char) c)) take(1);
            if (*at == '+' || *at == '-') take(1);
            if (!isdigit((unsigned char) *at)) return void(good = false);
            while (isdigit((unsigned char) *at)) take(1);
            if (*at == '.' && (c == 'f' || c == 'F')) {
                take(1);
                while (isdigit((unsigned char) *at)) take(1);
            }
            return;
        }
        if (c == '@') return void(good = false);     // a program
        while (*at == '~' || ((*at == 'd' || *at == 'D' || *at == 'p' || *at == 'P' || *at == 'b' || *at == 'B') && (at[1] == '0' || at[1] == '~' || at[1] == 'f' || at[1] == 'F'))) take(1);
        memory(plain, bytes);
    }

    void condition() {
        char kind = 0;
        if (*at && at[1] == ':') kind = (char) toupper((unsigned char) *at), take(2);
        uint32_t first, firstSize, second = 0, secondSize = 0;
        operand(&first, &firstSize);
        if (!good) return;
        char oper = 0;
        if (strchr("=!<>*/&^%+-", *at) && *at) {
            oper = *at;
            take(1);
            if (*at == '=') take(1);
            operand(&second, &secondSize);
            if (!good) return;
        }
        if (*at == '.' || *at == '(') {
            const char last = *at == '.' ? '.' : ')';
            take(1);
            while (isdigit((unsigned char) *at)) take(1);
            if (*at != last) return void(good = false);
            take(1);
        }
        const bool through = base != NOTHING;
        if (kind != 'I') return void(base = NOTHING);
        // The next condition counts its addresses from this value
        base = UNKNOWN;
        if (through || second) return;
        for (const Pointer &p : kPointers)
            if (first == p.european && firstSize >= 3 && (oper == 0 || oper == '&')) base = POINTER, pointer = &p;
        if (base == UNKNOWN && first && firstSize <= 2) base = INDEX;   // a small number: the place in a list whose address comes next
    }

    // Conditions, groups, values, leaderboards
    void all() {
        while (good) {
            condition();
            if (!good || !*at || *at == ')') return;
            if (*at == '_') { take(1); continue; }
            base = NOTHING;
            if (*at == '$') { take(1); continue; }
            if (*at == 'S' || *at == 's') {
                take(1);
                while (*at == 'S' || *at == 's') take(1);
                if (!*at) return;
                continue;
            }
            good = false;
        }
    }
};

bool one(std::string &text, std::vector<std::string> *missing) {
    Reader r;
    r.at = text.c_str(), r.missing = missing;
    while (*r.at == 'S' || *r.at == 's') r.take(1);              // no main group
    if (*r.at) r.all();
    if (r.good && *r.at) r.good = false;
    if (!r.good && missing && std::find(missing->begin(), missing->end(), "form") == missing->end()) missing->push_back("form");
    if (!r.good || !r.known) return false;
    text.swap(r.out);
    return true;
}

bool board(std::string &text, std::vector<std::string> *missing) {     // "STA:...::CAN:...::SUB:...::VAL:..."
    std::string out;
    for (size_t at = 0; at <= text.size();) {
        size_t end = text.find("::", at);
        if (end == std::string::npos) end = text.size();
        std::string part = text.substr(at, end - at);
        const size_t name = part.find(':');
        if (name != 3) return false;
        std::string rest = part.substr(4);
        if (!one(rest, missing)) return false;
        out += (out.empty() ? "" : "::") + part.substr(0, 4) + rest;
        at = end + 2;
    }
    text.swap(out);
    return true;
}

// The script of the line "playing now": @Name(condition) in it. All or nothing.
bool script(std::string &text, std::vector<std::string> *missing) {
    std::string out;
    size_t at = 0;
    while (true) {
        size_t open = text.find('@', at);
        const size_t line = text.find('\n', at);
        if (open == std::string::npos) return out += text.substr(at), text.swap(out), true;
        (void) line;
        const size_t round = text.find_first_of("(\r\n", open);
        if (round == std::string::npos || text[round] != '(') {
            out += text.substr(at, open + 1 - at), at = open + 1;
            continue;
        }
        const size_t end = text.find_first_of(")\r\n", round);
        if (end == std::string::npos || text[end] != ')') return false;
        std::string inner = text.substr(round + 1, end - round - 1);
        if (!one(inner, missing)) return false;
        out += text.substr(at, round + 1 - at) + inner + ")";
        at = end + 1;
    }
}

// Conditions of a line of the script: "?0xH0098054=1?World ..."
bool script_lines(std::string &text, std::vector<std::string> *missing) {
    std::string out;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        end = end == std::string::npos ? text.size() : end + 1;
        std::string line = text.substr(at, end - at);
        if (!line.empty() && line[0] == '?') {
            const size_t second = line.find('?', 1);
            if (second == std::string::npos) return false;
            std::string inner = line.substr(1, second - 1);
            if (!one(inner, missing)) return false;
            line = "?" + inner + line.substr(second);
        }
        out += line, at = end;
    }
    text.swap(out);
    return script(text, missing);
}

// ---------------------------------------------------------------- the answer of the site
// at: behind the opening quote. The plain text, and where the closing quote is
std::string plain(const std::string &s, size_t at, size_t *end) {
    std::string out;
    while (at < s.size() && s[at] != '"') {
        if (s[at] != '\\') { out += s[at++]; continue; }
        const char c = at + 1 < s.size() ? s[at + 1] : 0;
        at += 2;
        switch (c) {
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': out += "\\u" + s.substr(at, 4), at += 4; break;      // stays as it is, see quoted
            default: out += c;
        }
    }
    *end = at;
    return out;
}
std::string quoted(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        const char c = s[i];
        if (c == '\\' && i + 5 < s.size() && s[i + 1] == 'u') out += c;
        else if (c == '"' || c == '\\') out += '\\', out += c;
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out += c;
    }
    return out;
}

}  // namespace

bool european_condition(std::string &text, EuropeanReport *report) {
    const bool ok = text.compare(0, 4, "STA:") == 0 ? board(text, report ? &report->missing : nullptr) : one(text, report ? &report->missing : nullptr);
    if (report) report->conditions++, report->left_out += !ok;
    if (!ok) text = text.compare(0, 4, "STA:") == 0 ? std::string("STA:") + kNothing + "::CAN:0=1::SUB:0=1::VAL:0" : kNothing;
    return ok;
}

bool european_answer(std::string &body, EuropeanReport *report) {
    if (body.find("\"MemAddr\"") == std::string::npos && body.find("\"RichPresencePatch\"") == std::string::npos) return false;
    std::string out;
    size_t from = 0;
    for (size_t at = 0; at < body.size();) {
        if (body[at] != '"') { at++; continue; }
        size_t end;
        const std::string name = plain(body, at + 1, &end);
        size_t next = end + 1;
        while (next < body.size() && isspace((unsigned char) body[next])) next++;
        const bool wanted = name == "MemAddr" || name == "Mem" || name == "RichPresencePatch";
        if (next >= body.size() || body[next] != ':' || !wanted) { at = end + 1; continue; }
        next++;
        while (next < body.size() && isspace((unsigned char) body[next])) next++;
        if (next >= body.size() || body[next] != '"') { at = next; continue; }
        std::string value = plain(body, next + 1, &end);
        if (name == "RichPresencePatch") {
            if (!script_lines(value, nullptr)) value.clear();     // the site then shows the name of the game alone
        } else european_condition(value, report);
        out += body.substr(from, next + 1 - from) + quoted(value);
        from = at = end;
        at++;
    }
    out += body.substr(from);
    body.swap(out);
    return true;
}
