// The list of open games with the real address book: one program offers a game, another one looks for it. Both must be started with the
// same word, which makes a list of their own that no player ever sees. Nothing is played.
//
//   open_tool host WORD SECONDS [--code CODE]        offers a game, answers every letter
//   open_tool seek WORD SECONDS [--code CODE]        looks for it, writes a letter, waits for the answer
#include <stdio.h>
#include <stdlib.h>
#include "../openlist.h"

using namespace net;

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 4 || strlen(argv[2]) < 6) return printf("open_tool host|seek WORD SECONDS [--code CODE]\n"), 2;
    const bool host = !strcmp(argv[1], "host");
    const std::string space = std::string("vd-test-") + argv[2], code = argc > 5 ? argv[5] : "";
    UdpMail mail;
    if (!mail.udp.open(0, true)) return 1;
    Book book(mail);
    static const struct { const char *name; uint16_t port; } first[] = {{"router.bittorrent.com", 6881}, {"dht.transmissionbt.com", 6881}, {"router.utorrent.com", 6881}, {"dht.libtorrent.org", 25401}};
    for (auto &f : first) { Address a; if (Address::find(f.name, f.port, false, &a)) book.know(a); }
    OpenList list(book);
    list.begin(space);
    OpenGame g;
    g.free = 3, g.guests = true;
    if (host) {
        list.host(), list.set(g), list.listed(code.empty());
        if (!code.empty()) list.under_code(code);
    } else if (code.empty()) list.look(true);
    else list.find_code(code);
    const Micros begin = now_us(), end = begin + (Micros) (atof(argv[3]) * 1e6);
    auto t = [&] { return (double) (now_us() - begin) / 1e6; };
    bool there = false, found = false, done = false;
    int answers = 0;
    while (now_us() < end && !(done && !host)) {
        const Micros now = now_us();
        book.tick(now), list.tick(now);
        if (host && !there && (list.on_list() || list.code_known())) there = true, printf("%.1f offered\n", t());
        OpenList::Ask a;
        while (host && list.ask(&a)) printf("%.1f letter from \"%s\", card %s\n", t(), a.letter.name.c_str(), a.letter.card.c_str()), list.answer(a, Verdict::Come, "VDhostcard0000000"), answers++;
        uint8_t key[32], shared[32];
        if (!host && !found && (code.empty() ? !list.games(now).empty() : list.code_game(key))) {
            if (code.empty()) memcpy(key, list.games(now)[0].key, 32);
            found = true;
            printf("%.1f found, %d games\n", t(), code.empty() ? (int) list.games(now).size() : 1);
            Letter l;
            l.name = "Tester", l.card = "VDseekcard0000000";
            list.write(key, l, shared);
        }
        OpenList::Answer b;
        if (!host && list.answered(&b)) done = true, printf("%.1f answer %d, card %s\n", t(), (int) b.verdict, b.card.c_str());
        static Micros said = begin;
        if (getenv("OPEN_LOG") && now - said > 5000000) said = now, printf("%.1f %d sent %s\n", t(), book.sent(), book.report().c_str());
        mail.udp.wait(2);
    }
    if (host) {
        list.goodbye();
        for (const Micros stop = now_us() + 1500000; now_us() < stop;) book.tick(now_us()), mail.udp.wait(2);
    }
    printf("%.1f end, %d questions sent, %d answers%s\n", t(), book.sent(), book.answers(), book.blocked(now_us()) ? ", BLOCKED" : "");
    return host ? answers == 0 : !done;
}
